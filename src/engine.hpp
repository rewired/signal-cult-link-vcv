#pragma once
#include "transport.hpp"
#include <thread>
#include <cstdlib>
#include <atomic>
#include <array>
#include <mutex>
#include <string>
#include <map>
#include <set>
#include <memory>
#include <random>
#include <vector>

inline std::string newId() {
    std::random_device random;
    std::string id;
    for (int i = 0; i < 4; i++) {
        unsigned value = random();
        for (int j = 0; j < 8; j++, value >>= 4)
            id += "0123456789abcdef"[value & 15];
    }
    return id;
}
inline bool validId(const std::string& id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == std::string::npos;
}

constexpr int lanes = 8;
enum Signal { CV, Trigger, Gate, Pitch };
inline constexpr const char* types[] = {"CV", "TRIG", "GATE", "V/OCT"};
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
        std::lock_guard lock(guard);
        if (!title.empty() && title.size() <= 48)
            name = title;
        if (!who.empty() && who.size() <= 48)
            artist = who;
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
            volts[i] = 0;
            if (mode[i] == Gate && events[i] % 2)
                ++events[i];
        }
    }
    std::atomic<float> volts[lanes]{};
    std::atomic<unsigned> events[lanes]{};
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
        if (i < 0 || i >= lanes || type < CV || type > Pitch || name.size() > 48)
            return;
        std::lock_guard lock(guard);
        if (labels[i] == name && mode[i] == type)
            return;
        labels[i] = name;
        mode[i] = type;
        if (changes)
            ++*changes;
    }
    std::string label(int i) {
        std::lock_guard lock(guard);
        return labels[i];
    }
};
// Exact IPv4 matches only. This local policy never comes from patch data.
struct PeerFilter {
    std::string addresses;
    explicit PeerFilter(const char* list) : addresses(list ? "," + std::string(list) + "," : "") {}
    bool allows(const std::string& ip) const {
        return addresses.empty() ||
               (!ip.empty() && ip.find_first_not_of("0123456789.") == std::string::npos &&
                addresses.find("," + ip + ",") != std::string::npos);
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
        auto& bank = sources[key];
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
        std::lock_guard lock(guard);
        if (validId(id) && !active)
            artistId = id;
        if (!name.empty() && name.size() <= 48)
            artist = name;
        ++revision;
    }
    std::string artistName() {
        std::lock_guard lock(guard);
        return artist;
    }
    std::atomic<bool> active{false};
    std::atomic<int> peers{0}, subscribers{0};

    std::thread clockThread, networkThread;
    void clockLoop();
    void networkLoop();
    void start() {
        if (active.exchange(true))
            return;
        clockThread = std::thread([this] { clockLoop(); });
        networkThread = std::thread([this] { networkLoop(); });
    }
    void stop() {
        active = false;
        if (clockThread.joinable())
            clockThread.join();
        if (networkThread.joinable())
            networkThread.join();
        peers = 0;
        clear();
    }
    ~Engine() { stop(); }
};
