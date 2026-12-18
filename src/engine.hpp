#pragma once
#include "transport.hpp"
#include <thread>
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
    void removeSend(const std::string& id) {
        std::lock_guard lock(guard);
        sends.erase(id);
        ++revision;
    }
    Bank& source(const std::string& who, const std::string& id) {
        std::lock_guard lock(guard);
        auto& b = sources[who + "/" + id];
        if (b.id.empty()) {
            b.artistId = who;
            b.id = id;
        }
        return b;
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
