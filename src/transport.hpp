#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>

// The worker publishes one position. All DSP edges derive from the same sample.
struct Transport {
    static constexpr int64_t unit = 1000000, stopped = -1, waiting = -2;
    static constexpr int bar = 4, phrase = 16;
    std::atomic<int64_t> position{stopped};
    std::atomic<int> quantum{bar}, tempoRequest{0};
    std::atomic<float> bpm{120};
    std::atomic<bool> toggle{false}, resetRequest{false};
    std::atomic<unsigned> stoppedResets{0};
    void clear() {
        position = stopped;
        toggle = false;
        resetRequest = false;
        tempoRequest = 0;
    }
};

struct Edges {
    int64_t previous = Transport::stopped, lastPos = Transport::stopped;
    unsigned resets = 0;
    bool clock = false, bar = false, phrase = false, reset = false, run = false;
    float phase = 0;
    void update(int64_t pos, unsigned serial) {
        run = pos >= 0;
        int64_t beat = run ? pos / Transport::unit : -1;
        // A reset during beat zero wraps its phase without changing its number.
        bool wrapped = beat == 0 && previous == 0 && lastPos - pos > Transport::unit / 2;
        clock = run && (previous < 0 || beat != previous || wrapped);
        lastPos = pos;
        bar = clock && beat % Transport::bar == 0;
        phrase = clock && beat % Transport::phrase == 0;
        reset = (clock && (beat == 0 || previous < 0)) || serial != resets;
        phase = run ? float(pos % Transport::unit) * 10.f / Transport::unit : 0;
        previous = beat;
        resets = serial;
    }
};
