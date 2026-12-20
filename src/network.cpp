#include "sockets.hpp"
#ifdef _WIN32
#include <iphlpapi.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#endif

#include <jansson.h>
#include "crypto.hpp"
#include "discovery.hpp"
#include "engine.hpp"
#include "signal_batch.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

namespace {

constexpr char discoveryGroup[] = "239.255.77.77";
constexpr uint16_t discoveryPort = 53549;
constexpr uint8_t discoveryMagic[4] = {'S', 'C', 'L', 'D'};
constexpr uint8_t discoveryVersion = 0x03;
constexpr size_t beaconSize = 4 + 1 + 1 + 2 + 16 + 8 + crypto::keySize; // 64 bytes

// Keep SCL2 framing. Distinct application messages prevent old clients
// from subscribing to variable-width records even on direct TCP connections.
constexpr uint8_t msgHello = 0x11;
constexpr uint8_t msgDirectory = 0x02;
constexpr uint8_t msgSubscribe = 0x03;
constexpr uint8_t msgSignal = 0x14;
constexpr uint8_t msgHeartbeat = 0x05;

constexpr size_t maxInboundTotal = 16;
constexpr size_t maxInboundPerLanIp = 4;
constexpr size_t maxInboundPerLoopback = 8;
constexpr size_t maxOutboundPeers = 8;
constexpr size_t maxFailureTrackedIps = 64;
constexpr int maxFailuresBeforePenalty = 5;
constexpr uint32_t maxTriggerDeltaPerPacket = 16;
using signalBatch::recordHeader;

#ifdef _WIN32
struct WsaGuard {
    bool ok = false;
    WsaGuard() {
        WSADATA data{};
        ok = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }
    ~WsaGuard() {
        if (ok)
            WSACleanup();
    }
};
#endif

struct SocketHandle {
    SOCKET s = INVALID_SOCKET;
    SocketHandle() = default;
    explicit SocketHandle(SOCKET sock) : s(sock) {
#ifndef _WIN32
        if (s >= FD_SETSIZE) close();
#endif
    }
    ~SocketHandle() { close(); }
    SocketHandle(const SocketHandle&) = delete;
    SocketHandle& operator=(const SocketHandle&) = delete;
    SocketHandle(SocketHandle&& other) noexcept : s(other.s) { other.s = INVALID_SOCKET; }
    SocketHandle& operator=(SocketHandle&& other) noexcept {
        if (this != &other) {
            close();
            s = other.s;
            other.s = INVALID_SOCKET;
        }
        return *this;
    }
    void close() {
        if (s != INVALID_SOCKET) {
            closesocket(s);
            s = INVALID_SOCKET;
        }
    }
    bool valid() const { return s != INVALID_SOCKET; }
    SOCKET release() {
        SOCKET tmp = s;
        s = INVALID_SOCKET;
        return tmp;
    }
};

std::string ipv4ToString(uint32_t hostOrder) {
    in_addr addr{};
    addr.s_addr = htonl(hostOrder);
    char buf[INET_ADDRSTRLEN]{};
    if (!inet_ntop(AF_INET, &addr, buf, sizeof(buf)))
        return {};
    return buf;
}

#ifdef _WIN32
std::string wideToUtf8(const wchar_t* src) {
    if (!src || !*src)
        return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, src, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1)
        return {};
    std::string out(size_t(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, src, -1, out.data(), needed, nullptr, nullptr);
    return sanitizeName(out, 48);
}
#endif

void writeBe16(uint8_t* out, uint16_t v) {
    out[0] = uint8_t((v >> 8) & 0xff);
    out[1] = uint8_t(v & 0xff);
}
uint16_t readBe16(const uint8_t* in) {
    return uint16_t((uint16_t(in[0]) << 8) | in[1]);
}
void writeBe32(uint8_t* out, uint32_t v) {
    out[0] = uint8_t((v >> 24) & 0xff);
    out[1] = uint8_t((v >> 16) & 0xff);
    out[2] = uint8_t((v >> 8) & 0xff);
    out[3] = uint8_t(v & 0xff);
}
uint32_t readBe32(const uint8_t* in) {
    return (uint32_t(in[0]) << 24) | (uint32_t(in[1]) << 16) | (uint32_t(in[2]) << 8) | uint32_t(in[3]);
}

bool hexIdToBytes(const std::string& hex, uint8_t out[16]) {
    if (!validId(hex))
        return false;
    auto nibble = [](char c) -> uint8_t { return c <= '9' ? uint8_t(c - '0') : uint8_t(c - 'a' + 10); };
    for (int i = 0; i < 16; ++i)
        out[i] = uint8_t((nibble(hex[2 * i]) << 4) | nibble(hex[2 * i + 1]));
    return true;
}

std::string bytesToHexId(const uint8_t in[16]) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(32);
    for (int i = 0; i < 16; ++i) {
        out += hex[in[i] >> 4];
        out += hex[in[i] & 0xf];
    }
    return out;
}

bool isAllowedPeerIp(uint32_t peerIp, uint32_t bindIp, uint32_t subnetMask, const PeerFilter& filter) {
    if (bindIp == 0x7f000001u) {
        if (peerIp != 0x7f000001u)
            return false;
    } else {
        if (!isPrivateOrLoopbackIpv4(peerIp) || !sameSubnetIpv4(peerIp, bindIp, subnetMask))
            return false;
    }
    return filter.allows(ipv4ToString(peerIp));
}

void configureSocket(SOCKET s) {
    int yes = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&yes), sizeof(yes));
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
}

bool connectWithTimeout(SOCKET s, const std::string& ip, uint16_t port, int timeoutMs) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1)
        return false;
    configureSocket(s);
    int r = connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    if (r == 0)
        return true;
    int err = WSAGetLastError();
    if (err != WSAEWOULDBLOCK && err != WSAEINPROGRESS)
        return false;
    fd_set wfds, efds;
    FD_ZERO(&wfds);
    FD_ZERO(&efds);
    FD_SET(s, &wfds);
    FD_SET(s, &efds);
    timeval tv{};
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;
    r = select(int(s) + 1, nullptr, &wfds, &efds, &tv);
    if (r <= 0 || FD_ISSET(s, &efds) || !FD_ISSET(s, &wfds))
        return false;
    int soErr = 0;
    SocketLength soLen = sizeof(soErr);
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&soErr), &soLen) != 0 || soErr != 0)
        return false;
    return true;
}

// HMAC-authenticated, interface-scoped multicast discovery (SCLD v3).
struct BeaconDiscovery {
    SocketHandle sock;
    uint32_t bindIp = 0x7f000001u;
    uint32_t subnetMask = 0xff000000u;
    uint16_t tcpPort = 0;
    uint8_t instanceId[16]{};
    crypto::SecretBytes<crypto::keySize> psk;
    sockaddr_in groupAddr{};

    BeaconDiscovery(uint32_t bindHostIp, uint32_t mask, uint16_t port, const uint8_t roomPsk[crypto::keySize])
        : bindIp(bindHostIp), subnetMask(mask), tcpPort(port) {
        memcpy(psk.data(), roomPsk, crypto::keySize);
        if (!crypto::randomBytes(instanceId, sizeof(instanceId)))
            return;

        groupAddr.sin_family = AF_INET;
        groupAddr.sin_port = htons(discoveryPort);
        inet_pton(AF_INET, discoveryGroup, &groupAddr.sin_addr);

        SocketHandle s(socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP));
        if (!s.valid())
            return;
        int yes = 1;
#ifdef __APPLE__
        setsockopt(s.s, SOL_SOCKET, SO_REUSEPORT, &yes, sizeof(yes));
#endif
        setsockopt(s.s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof(yes));

        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_port = htons(discoveryPort);
#ifdef _WIN32
        local.sin_addr.s_addr = htonl(bindIp);
#elif defined(__APPLE__)
        // Darwin delivers multicast to a wildcard listener scoped to one interface.
        ifaddrs* interfaces = nullptr;
        if (getifaddrs(&interfaces)) return;
        unsigned index = 0;
        for (auto* it = interfaces; it; it = it->ifa_next) {
            if (it->ifa_addr && it->ifa_addr->sa_family == AF_INET &&
                reinterpret_cast<sockaddr_in*>(it->ifa_addr)->sin_addr.s_addr == htonl(bindIp)) {
                index = if_nametoindex(it->ifa_name);
                break;
            }
        }
        freeifaddrs(interfaces);
        if (!index || setsockopt(s.s, IPPROTO_IP, IP_BOUND_IF, &index, sizeof(index))) return;
        local.sin_addr.s_addr = htonl(INADDR_ANY);
#else
        // POSIX filters incoming datagrams by destination. Join the group on
        // the chosen interface below and send on that same interface.
        local.sin_addr = groupAddr.sin_addr;
#ifdef IP_MULTICAST_ALL
        int allInterfaces = 0;
        if (setsockopt(s.s, IPPROTO_IP, IP_MULTICAST_ALL, &allInterfaces, sizeof(allInterfaces))) return;
#endif
#endif
        if (bind(s.s, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0)
            return;

        ip_mreq mreq{};
        mreq.imr_multiaddr = groupAddr.sin_addr;
        mreq.imr_interface.s_addr = htonl(bindIp);
        if (setsockopt(s.s, IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq),
                       sizeof(mreq)) != 0)
            return;

        in_addr outIf{};
        outIf.s_addr = htonl(bindIp);
#ifdef _WIN32
        DWORD ttl = 1, loop = 1;
#else
        unsigned char ttl = 1, loop = 1;
#endif
        if (setsockopt(s.s, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&outIf), sizeof(outIf)) ||
            setsockopt(s.s, IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<const char*>(&ttl), sizeof(ttl)) ||
            setsockopt(s.s, IPPROTO_IP, IP_MULTICAST_LOOP, reinterpret_cast<const char*>(&loop), sizeof(loop)))
            return;

        u_long nonBlocking = 1;
        ioctlsocket(s.s, FIONBIO, &nonBlocking);
        sock = std::move(s);
    }

    bool computeBeaconMac(const uint8_t body[28], uint8_t out[crypto::keySize]) const {
        uint8_t msg[9 + 28];
        memcpy(msg, "SCL2-DISC", 9);
        memcpy(msg + 9, body, 28);
        bool ok = crypto::hmacSha256(psk.data(), psk.size(), msg, sizeof(msg), out);
        crypto::secureZero(msg, sizeof(msg));
        return ok;
    }

    void announce() {
        if (!sock.valid() || tcpPort == 0)
            return;
        uint8_t pkt[beaconSize]{};
        memcpy(pkt, discoveryMagic, 4);
        pkt[4] = discoveryVersion;
        pkt[5] = 0;
        writeBe16(pkt + 6, tcpPort);
        memcpy(pkt + 8, instanceId, 16);
        if (!crypto::randomBytes(pkt + 24, 8))
            return;
        if (!computeBeaconMac(pkt + 4, pkt + 32))
            return;
        sendto(sock.s, reinterpret_cast<const char*>(pkt), int(sizeof(pkt)), 0,
               reinterpret_cast<const sockaddr*>(&groupAddr), sizeof(groupAddr));
    }

    std::vector<std::string> poll(bool sendBeacon, const PeerFilter& filter) {
        if (sendBeacon)
            announce();
        std::vector<std::string> found;
        if (!sock.valid())
            return found;
        std::set<std::string> seen;
        for (int tries = 0; tries < 64; ++tries) {
            uint8_t buf[128]{};
            sockaddr_in from{};
            SocketLength fromLen = sizeof(from);
            int n = recvfrom(sock.s, reinterpret_cast<char*>(buf), int(sizeof(buf)), 0,
                             reinterpret_cast<sockaddr*>(&from), &fromLen);
            if (n <= 0)
                break;
            if (n != int(beaconSize) || from.sin_family != AF_INET)
                continue;
            if (memcmp(buf, discoveryMagic, 4) != 0 || buf[4] != discoveryVersion)
                continue;
            if (memcmp(buf + 8, instanceId, 16) == 0)
                continue;
            uint16_t port = readBe16(buf + 6);
            if (port == 0)
                continue;
            uint32_t fromIp = ntohl(from.sin_addr.s_addr);
            if (!isAllowedPeerIp(fromIp, bindIp, subnetMask, filter))
                continue;
            uint8_t expected[crypto::keySize]{};
            if (!computeBeaconMac(buf + 4, expected) ||
                !crypto::constantTimeEqual(buf + 32, expected, crypto::keySize))
                continue;
            std::string ep = ipv4ToString(fromIp) + ":" + std::to_string(port);
            if (seen.insert(ep).second) {
                found.push_back(ep);
                if (found.size() >= 16)
                    break;
            }
        }
        return found;
    }
};

struct AdmissionGuard {
    struct FailRecord {
        int count = 0;
        std::chrono::steady_clock::time_point windowStart;
        std::chrono::steady_clock::time_point blockedUntil;
    };
    std::mutex mutex;
    size_t totalActive = 0;
    std::map<uint32_t, size_t> perIpActive;
    std::map<uint32_t, FailRecord> failures;

    bool tryAdmit(uint32_t ip) {
        std::lock_guard lock(mutex);
        auto now = std::chrono::steady_clock::now();
        auto fit = failures.find(ip);
        if (fit != failures.end() && now < fit->second.blockedUntil)
            return false;
        if (totalActive >= maxInboundTotal)
            return false;
        size_t cap = (ip == 0x7f000001u) ? maxInboundPerLoopback : maxInboundPerLanIp;
        if (perIpActive[ip] >= cap)
            return false;
        ++totalActive;
        ++perIpActive[ip];
        return true;
    }

    void release(uint32_t ip) {
        std::lock_guard lock(mutex);
        if (totalActive > 0)
            --totalActive;
        auto it = perIpActive.find(ip);
        if (it != perIpActive.end()) {
            if (it->second <= 1)
                perIpActive.erase(it);
            else
                --it->second;
        }
    }

    void recordFailure(uint32_t ip) {
        std::lock_guard lock(mutex);
        auto now = std::chrono::steady_clock::now();
        auto it = failures.find(ip);
        if (it == failures.end()) {
            if (failures.size() >= maxFailureTrackedIps) {
                // Evict oldest window.
                auto oldest = failures.begin();
                for (auto cur = failures.begin(); cur != failures.end(); ++cur)
                    if (cur->second.windowStart < oldest->second.windowStart)
                        oldest = cur;
                failures.erase(oldest);
            }
            failures[ip] = {1, now, {}};
            return;
        }
        if (now - it->second.windowStart > 10s) {
            it->second.count = 1;
            it->second.windowStart = now;
            it->second.blockedUntil = {};
            return;
        }
        if (++it->second.count >= maxFailuresBeforePenalty)
            it->second.blockedUntil = now + 10s;
    }
};

struct Counter {
    std::atomic<int>& count;
    bool ready = false;
    void update(bool value) {
        if (value != ready) {
            count += value ? 1 : -1;
            ready = value;
        }
    }
    ~Counter() { update(false); }
};

std::string buildHelloJson(Engine& e) {
    std::lock_guard lock(e.guard);
    auto* doc = json_pack("{s:s,s:s}", "artistId", e.artistId.c_str(), "artist", e.artist.c_str());
    char* raw = json_dumps(doc, JSON_COMPACT);
    std::string out = raw ? raw : "{}";
    free(raw);
    json_decref(doc);
    return out;
}

std::string buildDirectoryJson(Engine& e, unsigned& outRev) {
    std::lock_guard lock(e.guard);
    outRev = e.revision.load();
    auto* sendsObj = json_object();
    size_t count = 0;
    for (auto& [id, bank] : e.sends) {
        if (++count > Engine::maxSendsPerArtist)
            break;
        std::lock_guard bankLock(bank->guard);
        auto* chArr = json_array();
        for (int i = 0; i < lanes; ++i) {
            int type = std::clamp(bank->mode[i].load(), int(CV), int(Pitch));
            json_array_append_new(
                chArr, json_pack("{s:s,s:i}", "name", bank->labels[i].c_str(), "type", type));
        }
        json_object_set_new(sendsObj, id.c_str(),
                            json_pack("{s:s,s:o}", "name", bank->name.c_str(), "channels", chArr));
    }
    auto* doc = json_pack("{s:s,s:s,s:i,s:o}", "artistId", e.artistId.c_str(), "artist", e.artist.c_str(),
                          "rev", int(outRev), "sends", sendsObj);
    char* raw = json_dumps(doc, JSON_COMPACT);
    std::string out = raw ? raw : "{}";
    free(raw);
    json_decref(doc);
    return out;
}

struct StreamState {
    std::shared_ptr<Bank> bank;
    uint8_t sendIdRaw[16]{};
    int index = 0;
    int width = -1;
    int type = -1;
    std::array<unsigned, maxVoices> cursor{};
};

void publishPeer(Engine& e, SocketHandle sock, const uint8_t roomPsk[crypto::keySize], uint32_t peerIp,
                 AdmissionGuard& admission) {
    configureSocket(sock.s);
    crypto::SecureChannel channel;
    if (!channel.handshakeAsServer(uintptr_t(sock.s), roomPsk, 1500)) {
        admission.recordFailure(peerIp);
        return;
    }

    // Step 1: Receive peer MSG_HELLO and check Lock Session / Revocation before sending our directory.
    uint8_t msgType = 0;
    std::vector<uint8_t> payload;
    if (channel.recvFrame(msgType, payload, 1500) != crypto::RecvStatus::Ok || msgType != msgHello ||
        payload.size() > 512)
        return;

    auto* helloDoc =
        json_loadb(reinterpret_cast<const char*>(payload.data()), payload.size(), JSON_REJECT_DUPLICATES, nullptr);
    const char *peerArtistIdRaw = nullptr, *peerArtistNameRaw = nullptr;
    bool validHello = helloDoc &&
                      json_unpack(helloDoc, "{s:s,s:s}", "artistId", &peerArtistIdRaw, "artist",
                                  &peerArtistNameRaw) == 0 &&
                      validId(peerArtistIdRaw);
    std::string peerArtistId = validHello ? peerArtistIdRaw : "";
    std::string peerArtistName = validHello ? sanitizeName(peerArtistNameRaw) : "";
    json_decref(helloDoc);
    unsigned seenEpoch = e.securityEpoch.load();
    if (!validHello || !e.authorizePeer(peerArtistId, peerArtistName))
        return;

    unsigned revision = 0;
    std::string dirJson = buildDirectoryJson(e, revision);
    if (!channel.sendFrame(msgDirectory, reinterpret_cast<const uint8_t*>(dirJson.data()), dirJson.size()))
        return;

    Counter subscriber{e.subscribers};
    std::map<std::string, StreamState> streams;
    auto nextTick = std::chrono::steady_clock::now();
    auto nextHb = std::chrono::steady_clock::now() + 200ms;
    auto lastRx = std::chrono::steady_clock::now();

    auto rebuildStreams = [&](bool subscribeAll, const std::set<std::string>& keys) {
        std::lock_guard lock(e.guard);
        std::map<std::string, StreamState> updated;
        size_t published = 0;
        for (auto& [id, bank] : e.sends) {
            if (++published > Engine::maxSendsPerArtist)
                break;
            uint8_t raw[16]{};
            if (!hexIdToBytes(id, raw))
                continue;
            for (int i = 0; i < lanes; ++i) {
                std::string k = id + "/" + std::to_string(i + 1);
                if (!subscribeAll && !keys.count(k))
                    continue;
                auto prev = streams.find(k);
                StreamState st;
                st.bank = bank;
                memcpy(st.sendIdRaw, raw, 16);
                st.index = i;
                if (prev != streams.end() && prev->second.bank == bank) {
                    st = prev->second;
                    st.width = -1; // Refresh width after a directory change, even for idle triggers.
                } else {
                    // Start at the current counters. A new subscriber never receives old hits.
                    st.type = bank->mode[i];
                    for (int v = 0; v < maxVoices; ++v)
                        st.cursor[v] = bank->signal[i].events[v];
                }
                updated.emplace(k, std::move(st));
            }
        }
        streams = std::move(updated);
    };

    bool subscribedAll = false;
    std::set<std::string> requestedKeys;

    while (e.active) {
        unsigned curEpoch = e.securityEpoch.load();
        if (curEpoch != seenEpoch) {
            seenEpoch = curEpoch;
            if (!e.isArtistAllowed(peerArtistId))
                return;
        }

        auto st = channel.recvFrame(msgType, payload, 2);
        if (st == crypto::RecvStatus::Closed)
            return;
        if (st == crypto::RecvStatus::Ok) {
            lastRx = std::chrono::steady_clock::now();
            if (msgType == msgSubscribe && payload.size() <= 16384) {
                auto* doc = json_loadb(reinterpret_cast<const char*>(payload.data()), payload.size(),
                                       JSON_REJECT_DUPLICATES, nullptr);
                if (doc) {
                    int allFlag = 0;
                    if (json_unpack(doc, "{s:b}", "all", &allFlag) == 0 && allFlag) {
                        subscribedAll = true;
                        requestedKeys.clear();
                        rebuildStreams(true, requestedKeys);
                        subscriber.update(true);
                    } else {
                        json_t* list = nullptr;
                        if (json_unpack(doc, "{s:o}", "listen", &list) == 0 && json_is_array(list)) {
                            subscribedAll = false;
                            requestedKeys.clear();
                            size_t n = std::min<size_t>(json_array_size(list), 256);
                            for (size_t idx = 0; idx < n; ++idx) {
                                const char* s = json_string_value(json_array_get(list, idx));
                                if (s && strlen(s) == 34 && s[32] == '/' && s[33] >= '1' && s[33] <= '8')
                                    requestedKeys.insert(s);
                            }
                            rebuildStreams(false, requestedKeys);
                            subscriber.update(true);
                        }
                    }
                    json_decref(doc);
                }
                nextTick = std::chrono::steady_clock::now();
            }
        }

        auto now = std::chrono::steady_clock::now();
        if (now - lastRx > 2000ms)
            return;

        if (revision != e.revision.load()) {
            dirJson = buildDirectoryJson(e, revision);
            if (!channel.sendFrame(msgDirectory, reinterpret_cast<const uint8_t*>(dirJson.data()),
                                   dirJson.size()))
                return;
            if (subscriber.ready)
                rebuildStreams(subscribedAll, requestedKeys);
        }

        bool tick = now >= nextTick;
        if (subscriber.ready && !streams.empty()) {
            std::vector<uint8_t> batch;
            uint16_t recCount = 0;
            for (auto& [key, stream] : streams) {
                auto& bank = *stream.bank;
                int i = stream.index;
                int type = bank.mode[i];
                auto& jack = bank.signal[i];
                if (!tick && (type == CV || type == Pitch) && type == stream.type)
                    continue;
                SignalFrame frame;
                if (!jack.read(frame) && !jack.read(frame))
                    continue;
                bool changed = stream.width != frame.width || type != stream.type;
                if (type != stream.type || frame.width < stream.width) {
                    int first = type != stream.type ? 0 : frame.width;
                    for (int v = first; v < maxVoices; ++v)
                        stream.cursor[v] = jack.events[v];
                }
                std::array<uint32_t, maxVoices> data;
                for (int v = 0; v < frame.width; ++v) {
                    if (type == Trigger || type == Gate) {
                        unsigned cur = frame.events[v];
                        unsigned delta = cur - stream.cursor[v];
                        changed |= delta != 0;
                        if (type == Trigger) {
                            data[v] = std::min(delta, maxTriggerDeltaPerPacket);
                        } else {
                            // Include the final state so held gates survive joining mid-note.
                            data[v] = (std::min(delta, 8u) << 1) | (cur & 1);
                        }
                        stream.cursor[v] = cur;
                    } else {
                        float voltage = clampVoltage(frame.volts[v]);
                        memcpy(&data[v], &voltage, sizeof(voltage));
                    }
                }
                if (!changed && (!tick || type == Trigger))
                    continue;
                stream.width = frame.width;
                stream.type = type;
                if (batch.empty())
                    batch.resize(2);
                size_t off = batch.size();
                batch.resize(off + recordHeader + frame.width * 4);
                auto* rec = batch.data() + off;
                memcpy(rec, stream.sendIdRaw, 16);
                rec[16] = uint8_t(i);
                rec[17] = uint8_t(type);
                rec[18] = uint8_t(frame.width);
                for (int v = 0; v < frame.width; ++v)
                    writeBe32(rec + recordHeader + 4 * v, data[v]);
                ++recCount;
            }

            if (recCount > 0) {
                writeBe16(batch.data(), recCount);
                if (!channel.sendFrame(msgSignal, batch.data(), batch.size()))
                    return;
            }
        }

        if (tick)
            nextTick = now + 8ms;

        if (now >= nextHb) {
            uint8_t hb[4];
            writeBe32(hb, revision);
            if (!channel.sendFrame(msgHeartbeat, hb, sizeof(hb)))
                return;
            nextHb = now + 200ms;
        }
    }
}

struct RemoteState {
    Engine& engine;
    std::string artist;
    std::map<std::string, Bank*> banks;
    int revision = 0;

    explicit RemoteState(Engine& owner) : engine(owner) {}
    ~RemoteState() {
        for (auto& [id, b] : banks)
            b->disconnect();
        std::lock_guard lock(engine.guard);
        if (!artist.empty())
            engine.claimed.erase(artist);
    }

    bool applyDirectory(json_t* doc) {
        const char *identity = nullptr, *who = nullptr;
        int rev = 0;
        json_t* sendsObj = nullptr;
        if (json_unpack(doc, "{s:s,s:s,s:i,s:o}", "artistId", &identity, "artist", &who, "rev", &rev,
                        "sends", &sendsObj) != 0 ||
            !validId(identity) || !json_is_object(sendsObj) ||
            json_object_size(sendsObj) > Engine::maxSendsPerArtist)
            return false;

        std::string cleanWho = sanitizeName(who);
        if (cleanWho.empty())
            cleanWho = "Artist " + std::string(identity).substr(0, 4);

        if (artist.empty()) {
            if (!engine.authorizePeer(identity, cleanWho))
                return false;
            std::lock_guard lock(engine.guard);
            if (identity == engine.artistId || !engine.claimed.insert(identity).second)
                return false;
            artist = identity;
        } else if (artist != identity) {
            return false;
        }

        revision = rev;

        for (auto it = banks.begin(); it != banks.end();) {
            if (json_object_get(sendsObj, it->first.c_str())) {
                ++it;
                continue;
            }
            it->second->disconnect();
            it = banks.erase(it);
        }

        const char* sendKey = nullptr;
        json_t* node = nullptr;
        json_object_foreach(sendsObj, sendKey, node) {
            const char* name = nullptr;
            json_t* chArr = nullptr;
            if (!validId(sendKey) ||
                json_unpack(node, "{s:s,s:o}", "name", &name, "channels", &chArr) != 0 ||
                !json_is_array(chArr) || json_array_size(chArr) != lanes)
                return false;
            auto* source = engine.source(artist, sendKey);
            if (!source)
                continue;
            auto& bank = *source;
            bank.rename(name, cleanWho);
            banks.emplace(sendKey, &bank);
            for (int i = 0; i < lanes; ++i) {
                const char* label = nullptr;
                int type = 0;
                if (json_unpack(json_array_get(chArr, i), "{s:s,s:i}", "name", &label, "type", &type) != 0 ||
                    type < CV || type > Pitch)
                    return false;
                if (bank.mode[i] != type) {
                    auto& jack = bank.signal[i];
                    jack.beginWrite();
                    jack.clearFrom(0, bank.mode[i]);
                    jack.endWrite(0);
                }
                bank.configure(i, label, type);
            }
            bank.online = true;
        }
        return true;
    }

    bool applySignalBatch(const std::vector<uint8_t>& payload) {
        if (!signalBatch::valid(payload))
            return false;
        uint16_t count = readBe16(payload.data());
        size_t off = 2;
        for (unsigned idx = 0; idx < count; ++idx) {
            const auto* rec = payload.data() + off;
            int lane = rec[16], type = rec[17], width = rec[18];
            off += recordHeader + 4 * width;
            auto it = banks.find(bytesToHexId(rec));
            if (it == banks.end() || type != it->second->mode[lane])
                continue;
            auto& jack = it->second->signal[lane];
            jack.beginWrite();
            jack.clearFrom(width, type);
            for (int v = 0; v < width; ++v) {
                uint32_t data = readBe32(rec + recordHeader + v * 4);
                if (type == Trigger) {
                    if (v >= jack.width.load(std::memory_order_relaxed))
                        jack.triggerStart[v] = jack.events[v].load();
                    if (data)
                        jack.events[v] += std::min(data, maxTriggerDeltaPerPacket);
                } else if (type == Gate) {
                    unsigned edges = std::min(data >> 1, 8u);
                    unsigned high = data & 1;
                    if (((jack.events[v].load() + edges) & 1) != high)
                        edges = high != (jack.events[v].load() & 1) ? 1 : 0;
                    if (edges)
                        jack.events[v] += edges;
                    jack.volts[v] = high ? 10.f : 0.f;
                } else {
                    float value;
                    memcpy(&value, &data, sizeof(value));
                    jack.volts[v] = clampVoltage(value);
                }
            }
            jack.endWrite(width);
        }
        return true;
    }
};

void subscribePeer(Engine& e, const std::string& endpoint, const uint8_t roomPsk[crypto::keySize]) {
    size_t colon = endpoint.find(':');
    if (colon == std::string::npos)
        return;
    std::string ip = endpoint.substr(0, colon);
    int portInt = std::atoi(endpoint.substr(colon + 1).c_str());
    if (portInt <= 0 || portInt > 65535)
        return;

    SocketHandle sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    sockaddr_in local{};
    local.sin_family = AF_INET;
    if (!sock.valid() || inet_pton(AF_INET, e.currentBindAddress().c_str(), &local.sin_addr) != 1 ||
        bind(sock.s, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0 ||
        !connectWithTimeout(sock.s, ip, uint16_t(portInt), 500))
        return;

    crypto::SecureChannel channel;
    if (!channel.handshakeAsClient(uintptr_t(sock.s), roomPsk, 1500))
        return;

    std::string hello = buildHelloJson(e);
    if (!channel.sendFrame(msgHello, reinterpret_cast<const uint8_t*>(hello.data()), hello.size()))
        return;

    unsigned seenEpoch = e.securityEpoch.load();
    RemoteState remote(e);
    Counter connected{e.connected};

    // Wait for initial authenticated MSG_DIRECTORY.
    uint8_t msgType = 0;
    std::vector<uint8_t> payload;
    if (channel.recvFrame(msgType, payload, 1500) != crypto::RecvStatus::Ok || msgType != msgDirectory)
        return;
    {
        auto* doc = json_loadb(reinterpret_cast<const char*>(payload.data()), payload.size(),
                               JSON_REJECT_DUPLICATES, nullptr);
        bool ok = doc && remote.applyDirectory(doc);
        json_decref(doc);
        if (!ok)
            return;
    }

    static constexpr char subAll[] = R"({"all":true})";
    if (!channel.sendFrame(msgSubscribe, reinterpret_cast<const uint8_t*>(subAll), sizeof(subAll) - 1))
        return;

    connected.update(true);
    auto lastRx = std::chrono::steady_clock::now();
    auto nextHb = std::chrono::steady_clock::now() + 200ms;

    while (e.active) {
        unsigned curEpoch = e.securityEpoch.load();
        if (curEpoch != seenEpoch) {
            seenEpoch = curEpoch;
            if (!e.isArtistAllowed(remote.artist))
                return;
        }

        auto st = channel.recvFrame(msgType, payload, 20);
        if (st == crypto::RecvStatus::Closed)
            return;
        auto now = std::chrono::steady_clock::now();
        if (st == crypto::RecvStatus::Ok) {
            lastRx = now;
            if (msgType == msgSignal) {
                if (!remote.applySignalBatch(payload))
                    return;
            } else if (msgType == msgDirectory) {
                auto* doc = json_loadb(reinterpret_cast<const char*>(payload.data()), payload.size(),
                                       JSON_REJECT_DUPLICATES, nullptr);
                bool ok = doc && remote.applyDirectory(doc);
                json_decref(doc);
                if (!ok)
                    return;
            }
        }
        if (now - lastRx > 1500ms)
            return;
        if (now >= nextHb) {
            uint8_t hb[4];
            writeBe32(hb, uint32_t(remote.revision));
            if (!channel.sendFrame(msgHeartbeat, hb, sizeof(hb)))
                return;
            nextHb = now + 200ms;
        }
    }
}

struct Worker {
    std::atomic<bool> done{false};
    std::thread thread;
    ~Worker() {
        if (thread.joinable())
            thread.join();
    }
};

} // namespace

std::vector<NetworkInterface> listAllowedInterfaces() {
    std::vector<NetworkInterface> result;
    result.push_back({"127.0.0.1", "255.0.0.0", "Localhost only", true});

#ifdef _WIN32
    ULONG size = 16384;
    std::vector<uint8_t> buf(size);
    ULONG ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                                  GAA_FLAG_SKIP_DNS_SERVER,
                                     nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &size);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                                GAA_FLAG_SKIP_DNS_SERVER,
                                   nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()), &size);
    }
    if (ret != NO_ERROR)
        return result;

    std::set<std::string> seen{"127.0.0.1"};
    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data()); adapter;
         adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK)
            continue;
        std::string friendly = wideToUtf8(adapter->FriendlyName);
        if (friendly.empty())
            friendly = "LAN";
        for (auto* uni = adapter->FirstUnicastAddress; uni; uni = uni->Next) {
            if (!uni->Address.lpSockaddr || uni->Address.lpSockaddr->sa_family != AF_INET)
                continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(uni->Address.lpSockaddr);
            uint32_t ip = ntohl(sin->sin_addr.s_addr);
            if (!isPrivateOrLoopbackIpv4(ip) || isLoopbackIpv4(ip))
                continue;
            std::string addrStr = ipv4ToString(ip);
            if (addrStr.empty() || !seen.insert(addrStr).second)
                continue;
            uint32_t mask = (uni->OnLinkPrefixLength == 0 || uni->OnLinkPrefixLength > 32)
                                ? 0xffffff00u
                                : (~uint32_t(0) << (32 - uni->OnLinkPrefixLength));
            result.push_back({addrStr, ipv4ToString(mask), friendly, false});
        }
    }
#else
    ifaddrs* interfaces = nullptr;
    if (getifaddrs(&interfaces)) return result;
    std::set<std::string> seen;
    for (auto* it = interfaces; it; it = it->ifa_next) {
        if (!it->ifa_addr || !it->ifa_netmask || it->ifa_addr->sa_family != AF_INET ||
            !(it->ifa_flags & IFF_UP) || (it->ifa_flags & IFF_LOOPBACK)) continue;
        auto ip = ntohl(reinterpret_cast<sockaddr_in*>(it->ifa_addr)->sin_addr.s_addr);
        auto mask = ntohl(reinterpret_cast<sockaddr_in*>(it->ifa_netmask)->sin_addr.s_addr);
        auto addr = ipv4ToString(ip);
        if (!mask || !isPrivateOrLoopbackIpv4(ip) || isLoopbackIpv4(ip) || !seen.insert(addr).second) continue;
        result.push_back({addr, ipv4ToString(mask), sanitizeName(it->ifa_name, 48), false});
    }
    freeifaddrs(interfaces);
#endif
    return result;
}

uint32_t subnetMaskForBindAddress(const std::string& bindAddress) {
    if (bindAddress == "127.0.0.1")
        return 0xff000000u;
    for (const auto& iface : listAllowedInterfaces()) {
        if (iface.address == bindAddress) {
            uint32_t mask = 0;
            if (parseIpv4(iface.mask, mask))
                return mask;
        }
    }
    return 0xffffff00u;
}

void Engine::networkLoop() {
#ifdef _WIN32
    WsaGuard wsa;
    if (!wsa.ok) {
        active = false;
        return;
    }
#endif

    crypto::SecretBytes<crypto::keySize> psk;
    if (!copyRoomPsk(psk.data())) {
        active = false;
        return;
    }

    std::string bindAddrStr = currentBindAddress();
    uint32_t bindIp = 0;
    if (!parseIpv4(bindAddrStr, bindIp) || !isPrivateOrLoopbackIpv4(bindIp)) {
        bindAddrStr = "127.0.0.1";
        bindIp = 0x7f000001u;
    }
    const uint32_t subnetMask = subnetMaskForBindAddress(bindAddrStr);
    const PeerFilter filter(std::getenv("SIGNAL_CULT_LINK_PEERS"));

    SocketHandle listenSock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!listenSock.valid()) {
        active = false;
        return;
    }
    sockaddr_in bindSin{};
    bindSin.sin_family = AF_INET;
    bindSin.sin_addr.s_addr = htonl(bindIp);
    bindSin.sin_port = 0; // Ephemeral port on the chosen interface ONLY (never 0.0.0.0).
    if (bind(listenSock.s, reinterpret_cast<sockaddr*>(&bindSin), sizeof(bindSin)) != 0 ||
        listen(listenSock.s, int(maxInboundTotal)) != 0) {
        active = false;
        return;
    }
    sockaddr_in boundSin{};
    SocketLength boundLen = sizeof(boundSin);
    if (getsockname(listenSock.s, reinterpret_cast<sockaddr*>(&boundSin), &boundLen) != 0) {
        active = false;
        return;
    }
    uint16_t port = ntohs(boundSin.sin_port);
    listeningPort = int(port);
    u_long nonBlocking = 1;
    ioctlsocket(listenSock.s, FIONBIO, &nonBlocking);

    AdmissionGuard admission;
    std::list<std::unique_ptr<Worker>> inboundWorkers;
    std::map<std::string, std::unique_ptr<Worker>> outboundWorkers;

    BeaconDiscovery discovery(bindIp, subnetMask, port, psk.data());
    if (!discovery.sock.valid()) {
        listeningPort = 0;
        active = false;
        return;
    }
    int ticks = 0;

    while (active) {
        // Reap finished inbound and outbound workers.
        for (auto it = inboundWorkers.begin(); it != inboundWorkers.end();) {
            if ((*it)->done)
                it = inboundWorkers.erase(it);
            else
                ++it;
        }
        for (auto it = outboundWorkers.begin(); it != outboundWorkers.end();) {
            if (it->second->done)
                it = outboundWorkers.erase(it);
            else
                ++it;
        }

        // Accept pending inbound TCP connections with strict scope + admission limits.
        for (int accepts = 0; accepts < 8; ++accepts) {
            sockaddr_in peerSin{};
            SocketLength peerLen = sizeof(peerSin);
            SOCKET rawClient = accept(listenSock.s, reinterpret_cast<sockaddr*>(&peerSin), &peerLen);
            if (rawClient == INVALID_SOCKET)
                break;
            SocketHandle client(rawClient);
            if (!client.valid() || peerSin.sin_family != AF_INET)
                continue;
            uint32_t peerIp = ntohl(peerSin.sin_addr.s_addr);
            if (!isAllowedPeerIp(peerIp, bindIp, subnetMask, filter) || !admission.tryAdmit(peerIp))
                continue;

            auto w = std::make_unique<Worker>();
            Worker* wPtr = w.get();
            SOCKET raw = client.release();
            w->thread = std::thread([this, raw, &psk, peerIp, &admission, wPtr] {
                publishPeer(*this, SocketHandle(raw), psk.data(), peerIp, admission);
                admission.release(peerIp);
                wPtr->done = true;
            });
            inboundWorkers.push_back(std::move(w));
        }

        // Authenticated multicast discovery (every ~200ms).
        auto discovered = discovery.poll((ticks++ % 40) == 0, filter);
        for (const auto& endpoint : discovered) {
            if (outboundWorkers.count(endpoint) || outboundWorkers.size() >= maxOutboundPeers)
                continue;
            auto w = std::make_unique<Worker>();
            Worker* wPtr = w.get();
            w->thread = std::thread([this, endpoint, &psk, wPtr] {
                subscribePeer(*this, endpoint, psk.data());
                wPtr->done = true;
            });
            outboundWorkers.emplace(endpoint, std::move(w));
        }

        // Short select wait on listening socket so accepts are instant and CPU stays idle.
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(listenSock.s, &rfds);
        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 5000;
        select(int(listenSock.s) + 1, &rfds, nullptr, nullptr, &tv);
    }

    listenSock.close();
    listeningPort = 0;
    inboundWorkers.clear();
    outboundWorkers.clear();
}
