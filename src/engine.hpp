#pragma once
#include "crypto.hpp"
#include "discovery.hpp"
#include "transport.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

inline std::string newId() {
    return crypto::randomHexId();
}

inline bool validId(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

constexpr float maxVoltage = 12.f;

inline float clampVoltage(float v) {
    if (!std::isfinite(v))
        return 0.f;
    return std::clamp(v, -maxVoltage, maxVoltage);
}

// Validates UTF-8, strips ASCII/C1 control characters and Unicode BiDi overrides,
// and truncates safely at a UTF-8 codepoint boundary within maxBytes.
inline std::string sanitizeName(const std::string& raw, size_t maxBytes = 48) {
    std::string out;
    out.reserve(std::min(raw.size(), maxBytes));
    size_t i = 0;
    const size_t n = raw.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(raw[i]);
        uint32_t cp = 0;
        size_t len = 0;
        if (c < 0x80) {
            cp = c;
            len = 1;
        } else if ((c & 0xe0) == 0xc0 && i + 1 < n && (static_cast<unsigned char>(raw[i + 1]) & 0xc0) == 0x80) {
            cp = ((c & 0x1fu) << 6) | (static_cast<unsigned char>(raw[i + 1]) & 0x3fu);
            len = (cp >= 0x80) ? 2 : 0;
        } else if ((c & 0xf0) == 0xe0 && i + 2 < n &&
                   (static_cast<unsigned char>(raw[i + 1]) & 0xc0) == 0x80 &&
                   (static_cast<unsigned char>(raw[i + 2]) & 0xc0) == 0x80) {
            cp = ((c & 0x0fu) << 12) | ((static_cast<unsigned char>(raw[i + 1]) & 0x3fu) << 6) |
                 (static_cast<unsigned char>(raw[i + 2]) & 0x3fu);
            len = (cp >= 0x800 && !(cp >= 0xd800 && cp <= 0xdfff)) ? 3 : 0;
        } else if ((c & 0xf8) == 0xf0 && i + 3 < n &&
                   (static_cast<unsigned char>(raw[i + 1]) & 0xc0) == 0x80 &&
                   (static_cast<unsigned char>(raw[i + 2]) & 0xc0) == 0x80 &&
                   (static_cast<unsigned char>(raw[i + 3]) & 0xc0) == 0x80) {
            cp = ((c & 0x07u) << 18) | ((static_cast<unsigned char>(raw[i + 1]) & 0x3fu) << 12) |
                 ((static_cast<unsigned char>(raw[i + 2]) & 0x3fu) << 6) |
                 (static_cast<unsigned char>(raw[i + 3]) & 0x3fu);
            len = (cp >= 0x10000 && cp <= 0x10ffff) ? 4 : 0;
        }
        if (len == 0) {
            ++i;
            continue;
        }
        bool forbidden = (cp < 0x20 || cp == 0x7f || (cp >= 0x80 && cp <= 0x9f) ||
                          (cp >= 0x202a && cp <= 0x202e) || (cp >= 0x2066 && cp <= 0x2069) ||
                          cp == 0x200e || cp == 0x200f);
        if (!forbidden) {
            if (out.size() + len > maxBytes)
                break;
            out.append(raw, i, len);
        }
        i += len;
    }
    return out;
}

constexpr int lanes = 8;
constexpr int maxVoices = 16;
enum Signal { CV, Trigger, Gate, Pitch };
inline constexpr const char* types[] = {"CV", "TRIG", "GATE", "V/OCT"};
// Single writer per jack (SEND audio thread or subscriber). Readers can skip
// a concurrent update without waiting or allocating on the Rack audio thread.
struct SignalFrame {
    int width = 0;
    float volts[maxVoices]{};
    unsigned events[maxVoices]{};
};

struct PolySignal {
    std::atomic<int> width{1};
    std::atomic<float> volts[maxVoices]{};
    std::atomic<unsigned> events[maxVoices]{};
    // Baseline for a newly active TRIG voice, including hits in its first packet.
    std::atomic<unsigned> triggerStart[maxVoices]{};
    std::atomic<unsigned> serial{0};

    void beginWrite() {
        serial.store(serial.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
    }
    void endWrite(int n) {
        width.store(n, std::memory_order_relaxed);
        serial.store(serial.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    }
    bool read(SignalFrame& frame) const {
        unsigned before = serial.load(std::memory_order_acquire);
        if (before & 1)
            return false;
        frame.width = width.load(std::memory_order_relaxed);
        for (int v = 0; v < frame.width; ++v) {
            frame.volts[v] = volts[v].load(std::memory_order_relaxed);
            frame.events[v] = events[v].load(std::memory_order_relaxed);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        return before == serial.load(std::memory_order_relaxed);
    }
    void clearFrom(int first, int type) {
        for (int v = first; v < width.load(std::memory_order_relaxed); ++v) {
            volts[v].store(0.f, std::memory_order_relaxed);
            if (type == Gate && (events[v].load(std::memory_order_relaxed) & 1))
                ++events[v];
        }
    }
};

struct Bank;
struct Channel {
    Bank* bank;
    int index;
};
struct Bank {
    Channel channels[lanes];
    std::atomic<bool> online{false};
    std::string artistId, id, artist, name;
    std::atomic<unsigned>* changes = nullptr;
    void rename(std::string title, std::string who = "") {
        std::string cleanTitle = sanitizeName(title);
        std::string cleanWho = sanitizeName(who);
        std::lock_guard lock(guard);
        if (!cleanTitle.empty())
            name = cleanTitle;
        if (!cleanWho.empty())
            artist = cleanWho;
        if (changes)
            ++*changes;
    }
    std::string title() {
        std::lock_guard lock(guard);
        return name;
    }
    std::string author() {
        std::lock_guard lock(guard);
        return artist;
    }
    void disconnect() {
        online = false;
        for (int i = 0; i < lanes; i++) {
            signal[i].beginWrite();
            signal[i].clearFrom(0, mode[i]);
            signal[i].endWrite(0);
        }
    }
    PolySignal signal[lanes];
    std::atomic<int> mode[lanes]{};
    std::mutex guard;
    std::array<std::string, lanes> labels;

    Bank() {
        for (int i = 0; i < lanes; i++) {
            channels[i] = {this, i};
            labels[i] = "Channel " + std::to_string(i + 1);
            mode[i] = i % 4;
        }
    }
    void configure(int i, std::string name, int type) {
        if (i < 0 || i >= lanes || type < CV || type > Pitch)
            return;
        std::string clean = sanitizeName(name);
        if (clean.empty())
            return;
        std::lock_guard lock(guard);
        if (labels[i] == clean && mode[i] == type)
            return;
        labels[i] = clean;
        mode[i] = type;
        if (changes)
            ++*changes;
    }
    std::string label(int i) {
        std::lock_guard lock(guard);
        return labels[i];
    }
};

// Exact IPv4 allowlist. Never loaded from patch data.
struct PeerFilter {
    bool enabled = false;
    std::set<uint32_t> allowed;
    explicit PeerFilter(const char* list) {
        if (!list)
            return;
        enabled = true;
        std::string s(list);
        size_t start = 0;
        while (start <= s.size()) {
            size_t comma = s.find(',', start);
            std::string token = s.substr(start, comma == std::string::npos ? s.size() - start : comma - start);
            size_t a = token.find_first_not_of(" \t\r\n");
            size_t b = token.find_last_not_of(" \t\r\n");
            if (a != std::string::npos) {
                uint32_t ip = 0;
                if (parseIpv4(token.substr(a, b - a + 1), ip))
                    allowed.insert(ip);
            }
            if (comma == std::string::npos)
                break;
            start = comma + 1;
        }
    }
    bool allows(const std::string& ipText) const {
        uint32_t ip = 0;
        if (!parseIpv4(ipText, ip))
            return false;
        if (!enabled)
            return true;
        return allowed.count(ip) != 0;
    }
};

struct Engine : Transport {
    using Sends = std::map<std::string, std::shared_ptr<Bank>>;
    std::mutex guard;
    std::string artistId = newId(), artist = "Artist " + artistId.substr(0, 4);
    std::atomic<unsigned> revision{1};
    Sends sends;
    std::set<std::string> claimed;
    // Entries stay at stable addresses while routes are read by Rack DSP.
    std::map<std::string, Bank> sources;
    std::atomic<int> connected{0};

    // Security & network policy (local only — NEVER serialized into Rack patches).
    std::string sessionKey;
    crypto::SecretBytes<crypto::keySize> roomPsk;
    bool hasRoomPsk = false;
    std::string bindAddress = "127.0.0.1";
    std::atomic<bool> abletonLinkEnabled{false};
    std::atomic<bool> sessionLocked{false};
    std::atomic<unsigned> securityEpoch{0};
    std::map<std::string, std::string> approvedArtists;
    std::set<std::string> revokedArtists;
    static constexpr size_t maxApprovedArtists = 32;
    static constexpr size_t maxSendsPerArtist = 32;

    bool setSessionKey(const std::string& key) {
        if (!crypto::validRoomKey(key))
            return false;
        crypto::SecretBytes<crypto::keySize> derived;
        if (!crypto::deriveRoomPsk(key, derived.data()))
            return false;
        std::lock_guard lock(guard);
        if (!sessionKey.empty())
            crypto::secureZero(sessionKey.data(), sessionKey.size());
        sessionKey = key;
        roomPsk = derived;
        hasRoomPsk = true;
        return true;
    }
    void clearSessionKey() {
        std::lock_guard lock(guard);
        if (!sessionKey.empty())
            crypto::secureZero(sessionKey.data(), sessionKey.size());
        sessionKey.clear();
        roomPsk.clear();
        hasRoomPsk = false;
    }
    bool hasSessionKey() {
        std::lock_guard lock(guard);
        return hasRoomPsk;
    }
    std::string sessionKeyCopy() {
        std::lock_guard lock(guard);
        return sessionKey;
    }
    std::string maskedSessionKey() {
        std::lock_guard lock(guard);
        return crypto::maskRoomKey(sessionKey);
    }
    bool copyRoomPsk(uint8_t out[crypto::keySize]) {
        std::lock_guard lock(guard);
        if (!hasRoomPsk)
            return false;
        std::copy(roomPsk.data(), roomPsk.data() + crypto::keySize, out);
        return true;
    }

    bool setBindAddress(const std::string& addr) {
        uint32_t ip = 0;
        if (!parseIpv4(addr, ip) || !isPrivateOrLoopbackIpv4(ip))
            return false;
        std::lock_guard lock(guard);
        bindAddress = addr;
        return true;
    }
    std::string currentBindAddress() {
        std::lock_guard lock(guard);
        return bindAddress;
    }
    bool isLoopback() {
        std::lock_guard lock(guard);
        return bindAddress == "127.0.0.1";
    }

    void setSessionLocked(bool locked) {
        std::lock_guard lock(guard);
        sessionLocked = locked || revokedArtists.size() >= 64;
        ++securityEpoch;
    }

    // Authorizes an already-cryptographically-authenticated peer artistId.
    // While locked, only previously approved artists may connect or reconnect.
    bool authorizePeer(const std::string& peerArtistId, const std::string& peerName) {
        if (!validId(peerArtistId))
            return false;
        std::string clean = sanitizeName(peerName);
        if (clean.empty())
            clean = "Artist " + peerArtistId.substr(0, 4);
        std::lock_guard lock(guard);
        if (peerArtistId == artistId || revokedArtists.count(peerArtistId))
            return false;
        auto it = approvedArtists.find(peerArtistId);
        if (sessionLocked.load()) {
            if (it == approvedArtists.end())
                return false;
            it->second = clean;
            return true;
        }
        if (it == approvedArtists.end() && approvedArtists.size() >= maxApprovedArtists)
            return false;
        approvedArtists[peerArtistId] = clean;
        return true;
    }

    bool isArtistAllowed(const std::string& peerArtistId) {
        std::lock_guard lock(guard);
        if (revokedArtists.count(peerArtistId))
            return false;
        if (!sessionLocked.load())
            return true;
        return approvedArtists.count(peerArtistId) != 0;
    }

    void revokeArtist(const std::string& peerArtistId) {
        {
            std::lock_guard lock(guard);
            if (!approvedArtists.erase(peerArtistId))
                return;
            if (validId(peerArtistId) && revokedArtists.size() < 64)
                revokedArtists.insert(peerArtistId);
            if (revokedArtists.size() >= 64)
                sessionLocked = true;
        }
        ++securityEpoch;
    }

    void clearApprovedArtists() {
        {
            std::lock_guard lock(guard);
            approvedArtists.clear();
            revokedArtists.clear();
        }
        ++securityEpoch;
    }

    std::vector<std::pair<std::string, std::string>> approvedPeers() {
        std::lock_guard lock(guard);
        return {approvedArtists.begin(), approvedArtists.end()};
    }

    std::shared_ptr<Bank> addSend(std::string id = "") {
        std::lock_guard lock(guard);
        auto b = std::make_shared<Bank>();
        if (!validId(id) || sends.count(id))
            id = newId();
        b->id = id;
        b->name = "Send " + id.substr(0, 4);
        b->changes = &revision;
        sends[id] = b;
        ++revision;
        return b;
    }
    // Never exchange a bank while process() or an editor holds it. Only its
    // registry key changes. Network directory readers take the same lock.
    void restoreSendId(const std::shared_ptr<Bank>& bank, const std::string& id) {
        std::lock_guard lock(guard);
        if (!validId(id) || sends.count(id))
            return;
        auto found = sends.find(bank->id);
        if (found == sends.end() || found->second != bank)
            return;
        sends.emplace(id, bank);
        sends.erase(found);
        bank->id = id;
        ++revision;
    }
    std::string sendId(const Bank& bank) {
        std::lock_guard lock(guard);
        return bank.id;
    }
    void removeSend(const std::string& id) {
        std::lock_guard lock(guard);
        sends.erase(id);
        ++revision;
    }
    // Never evict a Channel* used by DSP. Reserve additional slots for saved
    // offline routes so network churn cannot exhaust the whole registry.
    static constexpr size_t discoveryLimit = 512, sourceLimit = 1024;
    Bank* source(const std::string& who, const std::string& id, bool saved = false) {
        if (!validId(who) || !validId(id))
            return nullptr;
        std::lock_guard lock(guard);
        const auto key = who + "/" + id;
        auto found = sources.find(key);
        if (found != sources.end())
            return &found->second;
        if (sources.size() >= (saved ? sourceLimit : discoveryLimit))
            return nullptr;
        if (!saved) {
            size_t artistCount = 0;
            for (const auto& entry : sources)
                if (entry.second.artistId == who)
                    ++artistCount;
            if (artistCount >= maxSendsPerArtist)
                return nullptr;
        }
        auto& bank = sources[key];
        for (auto& jack : bank.signal)
            jack.width = 0;
        bank.artistId = who;
        bank.id = id;
        return &bank;
    }
    std::vector<Bank*> available() {
        std::lock_guard lock(guard);
        std::vector<Bank*> result;
        for (auto& item : sources)
            if (item.second.online)
                result.push_back(&item.second);
        return result;
    }
    void identify(std::string id, std::string name) {
        std::string clean = sanitizeName(name);
        std::lock_guard lock(guard);
        if (validId(id) && !active)
            artistId = id;
        if (!clean.empty())
            artist = clean;
        ++revision;
    }
    std::string artistName() {
        std::lock_guard lock(guard);
        return artist;
    }
    std::atomic<bool> active{false};
    std::atomic<int> peers{0}, subscribers{0};
    std::atomic<int> listeningPort{0};

    std::thread clockThread, networkThread;
    void clockLoop();
    void networkLoop();
    bool start() {
        {
            std::lock_guard lock(guard);
            if (!hasRoomPsk)
                return false; // Fail closed without a valid session key.
        }
        if (active.load())
            return true;
        // A failed bind leaves finished, but still joinable, worker threads.
        if (clockThread.joinable() || networkThread.joinable())
            stop();
        active = true;
        clockThread = std::thread([this] { clockLoop(); });
        networkThread = std::thread([this] { networkLoop(); });
        return true;
    }
    void stop() {
        active = false;
        if (clockThread.joinable())
            clockThread.join();
        if (networkThread.joinable())
            networkThread.join();
        peers = 0;
        connected = 0;
        subscribers = 0;
        listeningPort = 0;
        clear();
    }
    ~Engine() {
        stop();
        clearSessionKey();
    }
};
