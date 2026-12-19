#include "../src/engine.hpp"
#include <cassert>
#include <cstdio>

int main() {
    {
        Engine membership;
        for (int i = 0; i < 65; ++i) {
            auto id = newId();
            if (!membership.authorizePeer(id, "Guest")) return 21;
            if (i < 63) membership.revokeArtist(id);
        }
        for (auto& peer : membership.approvedPeers()) {
            membership.revokeArtist(peer.first);
            if (membership.isArtistAllowed(peer.first)) return 22;
        }
        membership.setSessionLocked(false);
        if (!membership.sessionLocked || membership.authorizePeer(newId(), "Guest")) return 23;
    }
    PeerFilter local("192.0.2.1, 192.0.2.12");
    assert(local.allows("192.0.2.1") && local.allows("192.0.2.12"));
    assert(!local.allows("192.0.2.11") && !local.allows("192.0.2.1,192.0.2.12"));
    assert(!local.allows("999.0.0.1") && !local.allows("192.0.2.01"));
    assert(!PeerFilter("").allows("192.0.2.1"));
    assert(PeerFilter(nullptr).allows("192.0.2.1"));

    Engine e;
    auto first = e.addSend(), second = e.addSend();
    auto old = first->id;
    e.restoreSendId(first, second->id);
    e.restoreSendId(first, "bad");
    assert(old == first->id && e.sends.size() == 2);
    // Exercise registry changes while the DSP side writes the same lane.
    auto* channel = &first->channels[0];
    std::thread writer([&] {
        for (int i = 0; i < 100000; ++i)
            first->signal[0].volts[0] = float(i);
    });
    for (int i = 0; i < 1000; ++i) {
        char id[33];
        std::snprintf(id, sizeof(id), "%032x", i);
        e.restoreSendId(first, id);
        assert(e.sends.at(id).get() == channel->bank && e.sends.size() == 2);
    }
    writer.join();
    assert(!e.sends.count(old) && first->signal[0].volts[0] == 99999);
    assert(!e.source("bad", first->id));

    // Per-artist discovery cap prevents one peer from exhausting the whole discovery registry.
    auto* pinned = e.source(e.artistId, second->id);
    assert(pinned);
    for (size_t i = 1; i < Engine::maxSendsPerArtist; ++i) {
        char id[33];
        std::snprintf(id, sizeof(id), "%032x", unsigned(i));
        assert(e.source(e.artistId, id));
    }
    assert(!e.source(e.artistId, old, false)); // Hits per-artist cap.

    // Across multiple artists, global discoveryLimit (512) and saved sourceLimit (1024) are enforced.
    size_t idx = Engine::maxSendsPerArtist;
    while (e.sources.size() < Engine::discoveryLimit) {
        char artist[33], sendId[33];
        std::snprintf(artist, sizeof(artist), "%032x", unsigned(1000 + idx / Engine::maxSendsPerArtist));
        std::snprintf(sendId, sizeof(sendId), "%032x", unsigned(idx));
        assert(e.source(artist, sendId, false));
        ++idx;
    }
    {
        char artist[33], sendId[33];
        std::snprintf(artist, sizeof(artist), "%032x", 99999u);
        std::snprintf(sendId, sizeof(sendId), "%032x", 99999u);
        assert(!e.source(artist, sendId, false));
        assert(e.source(artist, sendId, true));
    }
    while (e.sources.size() < Engine::sourceLimit) {
        char id[33];
        std::snprintf(id, sizeof(id), "%032x", unsigned(50000 + idx++));
        assert(e.source(e.artistId, id, true));
    }
    assert(!e.source(e.artistId, old, true));
    assert(e.source(e.artistId, second->id) == pinned);
    assert(e.sources.size() == Engine::sourceLimit);
    puts("Stable sender, duplicate IDs, peer filter, per-artist and source limits passed");
}
