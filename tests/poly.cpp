#include "../src/signal_batch.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <limits>
using namespace std::chrono_literals;

template<class Predicate>
void expect(const char* label, Predicate ready) {
    auto deadline = std::chrono::steady_clock::now() + 6s;
    while (!ready()) {
        if (std::chrono::steady_clock::now() > deadline) {
            std::cerr << label << " failed" << std::endl;
            std::exit(1);
        }
        std::this_thread::sleep_for(2ms);
    }
    std::cout << label << " OK" << std::endl;
}

static void testBatchBounds() {
    assert(!signalBatch::valid({}) && !signalBatch::valid({0, 0}));
    std::vector<uint8_t> batch(2 + 2 * signalBatch::recordHeader + 16 * 4);
    batch[1] = 2;
    batch[20] = 16;
    assert(signalBatch::valid(batch)); // One full cable, then an unplugged one.
    for (auto index : {batch.size()-3, batch.size()-2, batch.size()-1}) {
        batch[index] = 255;
        assert(!signalBatch::valid(batch));
        batch[index] = 0;
    }
    batch[20] = 17;
    assert(!signalBatch::valid(batch));
    batch[20] = 16;
    batch.push_back(1);
    assert(!signalBatch::valid(batch));
    batch.resize(batch.size()-2);
    assert(!signalBatch::valid(batch));
}

int main() {
    testBatchBounds();
    Engine a, b;
    auto key = crypto::generateRoomKey();
    assert(a.setSessionKey(key) && b.setSessionKey(key));
    std::vector<std::shared_ptr<Bank>> tx;
    std::vector<Bank*> rx;
    for (size_t n = 0; n < Engine::maxSendsPerArtist; ++n) {
        auto bank = a.addSend();
        tx.push_back(bank);
        rx.push_back(b.source(a.artistId, bank->id));
        assert(rx.back());
        for (int i = 0; i < lanes; ++i) {
            bank->configure(i, "Modulation", CV);
            auto& s = bank->signal[i];
            s.width = maxVoices;
            for (int v = 0; v < maxVoices; ++v)
                s.volts[v] = float(int(n)*128 + i*16 + v - 2048) / 256.f;
        }
    }
    assert(a.start() && b.start());
    expect("32 banks, 128 independent bipolar CV values each", [&] {
        for (size_t n = 0; n < rx.size(); ++n)
            for (int i = 0; i < lanes; ++i) {
                SignalFrame frame;
                if (!rx[n]->signal[i].read(frame) || frame.width != maxVoices)
                    return false;
                for (int v = 0; v < maxVoices; ++v)
                    if (frame.volts[v] != tx[n]->signal[i].volts[v])
                        return false;
            }
        return true;
    });
    auto& send = *tx.front();
    auto& in = *rx.front();
    auto& cv = send.signal[0];
    auto& trig = send.signal[1];
    auto& gate = send.signal[2];
    auto& pitch = send.signal[3];
    send.configure(1, "Drums", Trigger);
    send.configure(2, "Keys", Gate);
    send.configure(3, "Chord", Pitch);
    pitch.volts[15] = 0.375f;
    cv.volts[14] = std::numeric_limits<float>::infinity();
    cv.volts[15] = 99;
    expect("Mixed types, voice 16 pitch and per-voice clamp", [&] {
        return in.mode[1] == Trigger && in.mode[2] == Gate && in.mode[3] == Pitch &&
               in.signal[1].width == 16 && in.signal[2].width == 16 &&
               in.signal[3].volts[15] == 0.375f && in.signal[0].volts[14] == 0 &&
               in.signal[0].volts[15] == 12;
    });
    trig.beginWrite();
    gate.beginWrite();
    for (int v = 0; v < maxVoices; ++v) {
        trig.events[v] += v + 1;
        gate.events[v] += 2 + (v % 2);
    }
    gate.endWrite(maxVoices);
    trig.endWrite(maxVoices);
    expect("16 simultaneous independent trigger bursts and gate edges", [&] {
        for (int v = 0; v < maxVoices; ++v)
            if (in.signal[1].events[v] != unsigned(v+1) ||
                in.signal[2].events[v] != unsigned(2 + v%2) || in.signal[2].volts[v] != 10.f*(v%2))
                return false;
        return true;
    });
    for (int n : {4, 1, 0, 3, 16}) {
        cv.beginWrite();
        for (int v = 0; v < n; ++v)
            cv.volts[v] = -v / 2.f;
        cv.endWrite(n);
        expect("Dynamic voice count and cleared tail", [&] {
            auto& out = in.signal[0];
            if (out.width != n) return false;
            for (int v = 0; v < maxVoices; ++v)
                if (out.volts[v] != (v < n ? -v/2.f : 0.f)) return false;
            return true;
        });
    }
    for (int n : {1, 0, 16}) {
        trig.beginWrite();
        trig.endWrite(n);
        gate.beginWrite();
        gate.clearFrom(n, Gate);
        gate.endWrite(n);
        expect("Event channel resize", [&] {
            return in.signal[1].width == n && in.signal[2].width == n && in.signal[2].volts[15] == 0;
        });
    }
    ++gate.events[15];
    expect("Gate after regrowth", [&] { return in.signal[2].volts[15] == 10; });
    b.stop();
    assert(!in.online && !in.signal[2].width && !in.signal[2].volts[15]);
    trig.events[15] += 12;
    assert(b.start());
    expect("Reconnect restores held gates and CV", [&] {
        return in.online && in.signal[2].volts[15] == 10 && in.signal[0].volts[15] == -7.5f;
    });
    ++trig.events[15];
    expect("No offline trigger replay", [&] { return in.signal[1].events[15] == 17; });
    b.revokeArtist(a.artistId);
    expect("Revoke clears all voices", [&] { return !in.online && !in.signal[2].width; });
    b.stop();
    a.stop();
}
