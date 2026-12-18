#include <httplib.h>
#include <jansson.h>
#include "discovery.hpp"
#include "engine.hpp"
#include <cmath>

using namespace std::chrono_literals;
namespace ws = httplib::ws;
namespace {
constexpr char tags[] = "fIif";
std::string path(const std::string& id, int i) {
    return "/" + id + "/" + std::to_string(i + 1);
}

std::string directory(Engine& e) {
    std::lock_guard lock(e.guard);
    auto* nodes = json_object();
    json_object_set_new(nodes, "rev",
                        json_pack("{s:s,s:i,s:s,s:[i]}", "FULL_PATH", "/rev", "ACCESS", 1, "TYPE", "i",
                                  "VALUE", int(e.revision)));
    for (auto& [id, bank] : e.sends) {
        std::lock_guard bankLock(bank->guard);
        auto* slots = json_object();
        for (int i = 0; i < lanes; i++) {
            int type = bank->mode[i];
            char tag[] = {tags[type], 0};
            auto* node =
                json_pack("{s:s,s:i,s:s,s:s,s:s}", "FULL_PATH", path(id, i).c_str(), "ACCESS", 1, "TYPE", tag,
                          "DESCRIPTION", bank->labels[i].c_str(), "SC_SIGNAL", types[type]);
            json_object_set_new(slots, std::to_string(i + 1).c_str(), node);
        }
        json_object_set_new(nodes, id.c_str(),
                            json_pack("{s:s,s:s,s:o}", "FULL_PATH", ("/" + id).c_str(), "DESCRIPTION",
                                      bank->name.c_str(), "CONTENTS", slots));
    }
    auto* doc = json_pack("{s:s,s:s,s:s,s:o}", "FULL_PATH", "/", "DESCRIPTION", e.artist.c_str(),
                          "SC_ARTIST_ID", e.artistId.c_str(), "CONTENTS", nodes);
    char* raw = json_dumps(doc, JSON_COMPACT);
    std::string result = raw ? raw : "{}";
    free(raw);
    json_decref(doc);
    return result;
}

std::string encode(std::string packet, char tag, uint32_t bits) {
    packet.resize((packet.size() + 4) & ~size_t(3), 0);
    packet += ',';
    packet += tag;
    packet.append(2, 0);
    if (tag != 'I') {
        bits = htonl(bits);
        packet.append(reinterpret_cast<char*>(&bits), 4);
    }
    return packet;
}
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
struct Stream {
    std::shared_ptr<Bank> bank;
    int index;
    unsigned cursor;
};
void publish(Engine& e, ws::WebSocket& socket) {
    socket.set_read_timeout(0, 1000);
    std::map<std::string, Stream> streams;
    Counter subscriber{e.subscribers};
    auto next = std::chrono::steady_clock::now();
    unsigned revision = 0;
    auto send = [&](const std::string& address, char tag, uint32_t value) {
        auto packet = encode(address, tag, value);
        return socket.send(packet.data(), packet.size());
    };
    while (e.active) {
        std::string msg;
        auto kind = socket.read(msg);
        if (kind == ws::Fail)
            break;
        if (kind == ws::Text) {
            auto* doc = json_loadb(msg.data(), msg.size(), 0, nullptr);
            const char *cmd = nullptr, *address = nullptr;
            if (json_unpack(doc, "{s:s,s:s}", "COMMAND", &cmd, "DATA", &address) == 0) {
                bool on = !strcmp(cmd, "LISTEN");
                std::string key = address;
                if (on || !strcmp(cmd, "IGNORE")) {
                    if (key == "/rev")
                        subscriber.update(on);
                    else if (!on)
                        streams.erase(key);
                    else if (key.size() == 35 && key[0] == '/' && key[33] == '/' && key[34] >= '1' &&
                             key[34] <= '8') {
                        std::lock_guard lock(e.guard);
                        auto it = e.sends.find(key.substr(1, 32));
                        int i = key[34] - '1';
                        if (it != e.sends.end())
                            streams.try_emplace(key, Stream{it->second, i, it->second->events[i].load()});
                    }
                    next = std::chrono::steady_clock::now();
                }
            }
            json_decref(doc);
        }
        if (revision != e.revision) {
            std::lock_guard lock(e.guard);
            revision = e.revision;
            for (auto it = streams.begin(); it != streams.end();) {
                auto src = e.sends.find(it->first.substr(1, 32));
                if (src == e.sends.end())
                    it = streams.erase(it);
                else {
                    if (src->second != it->second.bank) {
                        it->second.bank = src->second;
                        it->second.cursor = src->second->events[it->second.index];
                    }
                    ++it;
                }
            }
        }
        auto now = std::chrono::steady_clock::now();
        bool tick = now >= next;
        for (auto& [address, stream] : streams) {
            auto& bank = *stream.bank;
            int i = stream.index;
            int type = bank.mode[i];
            if (type == Trigger || type == Gate) {
                bool changed = stream.cursor != bank.events[i];
                if (changed)
                    ++stream.cursor;
                if (type == Trigger && changed && !send(address, 'I', 0))
                    return;
                if (type == Gate && (changed || tick) && !send(address, 'i', stream.cursor % 2))
                    return;
            } else if (tick) {
                stream.cursor = bank.events[i];
                float v = bank.volts[i];
                uint32_t bits;
                memcpy(&bits, &v, 4);
                if (!send(address, 'f', bits))
                    return;
            }
        }
        if (tick) {
            if (subscriber.ready && !send("/rev", 'i', revision))
                return;
            next = now + 8ms;
        }
    }
}
struct Remote {
    Engine& engine;
    std::string artist;
    std::map<std::string, Bank*> banks;
    int revision = 0;
    explicit Remote(Engine& owner) : engine(owner) {}
    ~Remote() {
        for (auto& [id, b] : banks)
            b->disconnect();
        std::lock_guard lock(engine.guard);
        if (!artist.empty())
            engine.claimed.erase(artist);
    }
    bool refresh(json_t* doc, ws::WebSocketClient& client) {
        const char *identity = nullptr, *who = nullptr;
        json_t* nodes = nullptr;
        if (json_unpack(doc, "{s:s,s:s,s:o}", "SC_ARTIST_ID", &identity, "DESCRIPTION", &who, "CONTENTS",
                        &nodes) ||
            !validId(identity) || strlen(who) > 48 || !json_is_object(nodes) || json_object_size(nodes) > 65)
            return false;
        if (json_unpack(json_object_get(nodes, "rev"), "{s:[i]}", "VALUE", &revision))
            return false;
        if (artist.empty()) {
            std::lock_guard lock(engine.guard);
            if (identity == engine.artistId || !engine.claimed.insert(identity).second)
                return false;
            artist = identity;
        } else if (artist != identity)
            return false;
        for (auto it = banks.begin(); it != banks.end();) {
            if (json_object_get(nodes, it->first.c_str())) {
                ++it;
                continue;
            }
            it->second->disconnect();
            it = banks.erase(it);
        }
        const char* key;
        json_t* node;
        json_object_foreach(nodes, key, node) {
            if (!strcmp(key, "rev"))
                continue;
            const char* name = nullptr;
            json_t* slots = nullptr;
            if (!validId(key) || json_unpack(node, "{s:s,s:o}", "DESCRIPTION", &name, "CONTENTS", &slots) ||
                strlen(name) > 48)
                return false;
            auto* source = engine.source(artist, key);
            if (!source)
                continue;
            auto& bank = *source;
            bank.rename(name, who);
            banks.emplace(key, &bank);
            for (int i = 0; i < lanes; i++) {
                const char *label = nullptr, *type = nullptr, *tag = nullptr;
                auto* item = json_object_get(slots, std::to_string(i + 1).c_str());
                if (json_unpack(item, "{s:s,s:s,s:s}", "DESCRIPTION", &label, "SC_SIGNAL", &type, "TYPE",
                                &tag))
                    return false;
                int n = 0;
                while (n <= Pitch && strcmp(types[n], type))
                    ++n;
                if (n > Pitch || strlen(label) > 48 || strlen(tag) != 1 || *tag != tags[n])
                    return false;
                bank.configure(i, label, n);
                if (!client.send("{\"COMMAND\":\"LISTEN\",\"DATA\":\"" + path(key, i) + "\"}"))
                    return false;
            }
        }
        return true;
    }
    void receive(const std::string& packet) {
        if (packet.size() < 40 || packet[34] < '1' || packet[34] > '8')
            return;
        auto found = banks.find(packet.substr(1, 32));
        if (found == banks.end())
            return;
        auto& bank = *found->second;
        int i = packet[34] - '1';
        int type = bank.mode[i];
        uint32_t bits = 0;
        if (packet.size() == 44)
            memcpy(&bits, packet.data() + 40, 4);
        bits = ntohl(bits);
        if (packet != encode(path(found->first, i), tags[type], bits))
            return;
        if (type == Trigger)
            ++bank.events[i];
        else if (type == Gate) {
            bool high = bits != 0;
            if ((bank.events[i] % 2) != high)
                ++bank.events[i];
            bank.volts[i] = high ? 10.f : 0.f;
        } else {
            float value;
            memcpy(&value, &bits, 4);
            if (std::isfinite(value))
                bank.volts[i] = value;
        }
    }
};

void subscribe(Engine& e, const std::string& endpoint) {
    httplib::Client http("http://" + endpoint);
    http.set_payload_max_length(256 * 1024);
    http.set_connection_timeout(0, 300000);
    http.set_read_timeout(0, 300000);
    ws::WebSocketClient client("ws://" + endpoint + "/");
    client.set_connection_timeout(0, 300000);
    client.set_read_timeout(0, 50000);
    client.set_websocket_max_message_length(4096);
    client.set_tcp_nodelay(true);
    Remote remote(e);
    Counter connected{e.connected};
    auto refresh = [&] {
        auto result = http.Get("/");
        if (!result || result->status != 200)
            return false;
        auto* root = json_loadb(result->body.data(), result->body.size(), JSON_REJECT_DUPLICATES, nullptr);
        if (!root)
            return false;
        bool ok = remote.refresh(root, client);
        json_decref(root);
        return ok;
    };
    if (!client.connect() || !refresh() || !client.send(R"({"COMMAND":"LISTEN","DATA":"/rev"})"))
        return;
    auto last = std::chrono::steady_clock::now();
    while (e.active && std::chrono::steady_clock::now() - last < 1s) {
        std::string packet;
        auto kind = client.read(packet);
        if (kind == ws::Fail)
            break;
        if (kind != ws::Binary)
            continue;
        if (packet == encode("/rev", 'i', remote.revision)) {
            for (auto& [id, b] : remote.banks)
                b->online = true;
            connected.update(true);
            last = std::chrono::steady_clock::now();
        } else if (packet.starts_with("/rev")) {
            if (!refresh())
                break;
        } else
            remote.receive(packet);
    }
}
struct PeerWorker {
    std::atomic<bool> done{false};
    std::thread thread;
    ~PeerWorker() {
        if (thread.joinable())
            thread.join();
    }
};
} // namespace
void Engine::networkLoop() {
    const PeerFilter filter(std::getenv("SIGNAL_CULT_LINK_PEERS"));
    httplib::Server server;
    server.set_payload_max_length(4096);
    server.set_read_timeout(1, 0);
    server.set_write_timeout(0, 200000);
    server.set_tcp_nodelay(true);
    server.set_websocket_max_message_length(4096);
    server.new_task_queue = [] { return new httplib::ThreadPool(12); };
    server.WebSocket("/", [this, &filter](const httplib::Request& req, ws::WebSocket& socket) {
        if (filter.allows(req.remote_addr))
            publish(*this, socket);
    });
    server.Get("/", [this, &filter](const httplib::Request& req, httplib::Response& res) {
        if (!filter.allows(req.remote_addr)) {
            res.status = 403;
            return;
        }
        if (req.has_param("HOST_INFO")) {
            res.set_content(R"({"NAME":"Signal Cult Link","EXTENSIONS":{"LISTEN":true},"WS_PORT":)" +
                                std::to_string(req.local_port) + "}",
                            "application/json");
        } else
            res.set_content(directory(*this), "application/json");
    });
    int port = server.bind_to_any_port("0.0.0.0");
    if (port <= 0)
        return;
    std::thread worker([&] { server.listen_after_bind(); });
    server.wait_until_ready();
    Discovery discovery(port, newId());
    std::map<std::string, PeerWorker> workers;
    int ticks = 0;
    while (active) {
        for (auto it = workers.begin(); it != workers.end();) {
            if (it->second.done)
                it = workers.erase(it);
            else
                ++it;
        }
        discovery.poll((ticks++ % 40) == 0);
        if (!discovery.remote.empty()) {
            auto address = discovery.remote;
            if (filter.allows(address.substr(0, address.find(':'))) && !workers.count(address) &&
                workers.size() < 8) {
                auto& peer = workers[address];
                peer.thread = std::thread([this, address, &peer] {
                    subscribe(*this, address);
                    peer.done = true;
                });
            }
            discovery.remote.clear();
        }
        std::this_thread::sleep_for(5ms);
    }
    server.stop();
    worker.join();
}
