#include "../src/engine.hpp"
#include <cassert>
#include <cstdio>

int main() {
    PeerFilter local("192.0.2.1,192.0.2.12");
    assert(local.allows("192.0.2.1") && local.allows("192.0.2.12"));
    assert(!local.allows("192.0.2.11") && !local.allows("192.0.2.1,192.0.2.12"));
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
            first->volts[0] = float(i);
    });
    for (int i = 0; i < 1000; ++i) {
        char id[33];
        std::snprintf(id, sizeof(id), "%032x", i);
        e.restoreSendId(first, id);
        assert(e.sends.at(id).get() == channel->bank && e.sends.size() == 2);
    }
    writer.join();
    assert(!e.sends.count(old) && first->volts[0] == 99999);
    assert(!e.source("bad", first->id));
    auto* pinned = e.source(e.artistId, second->id);
    assert(pinned);
    for (size_t i = 1; i < Engine::sourceLimit; ++i) {
        char id[33];
        std::snprintf(id, sizeof(id), "%032x", unsigned(i));
        if (i >= Engine::discoveryLimit)
            assert(!e.source(e.artistId, id));
        assert(e.source(e.artistId, id, i >= Engine::discoveryLimit));
    }
    assert(!e.source(e.artistId, old, true));
    assert(e.source(e.artistId, second->id) == pinned);
    assert(e.sources.size() == Engine::sourceLimit);
    puts("Stable sender, duplicate IDs, peer filter and source limits passed");
}
