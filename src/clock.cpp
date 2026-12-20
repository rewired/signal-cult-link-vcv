#ifdef _WIN32
#include <winsock2.h>
#include <windows.h>
#ifdef __MINGW32__
// Older MinGW headers omit this Windows 10 API.
extern "C" HRESULT WINAPI SetThreadDescription(HANDLE, PCWSTR);
#endif
#endif
#include <ableton/Link.hpp>
#include "engine.hpp"
using namespace std::chrono_literals;

void Engine::clockLoop() {
    ableton::Link link(120.);
    link.enableArrangementSync(true);
    bool linkOn = abletonLinkEnabled.load();
    link.enable(linkOn);
    bool following = false, resetting = false;
    int64_t entry = -1, heldBeat = 0;
    auto stopStamp = link.captureAppSessionState().timeForIsPlaying();
    int subscribed = 0;
    auto announceAt = std::chrono::microseconds::max();
#ifdef _WIN32
    // A normal Windows Sleep(1) may wait an entire scheduler tick.
    constexpr DWORD highResolution = 0x2;
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, highResolution, TIMER_ALL_ACCESS);
    LARGE_INTEGER delay{};
    delay.QuadPart = -10000; // relative 1 ms in 100 ns units
#endif
    while (active) {
        bool wantLink = abletonLinkEnabled.load();
        if (wantLink != linkOn) {
            linkOn = wantLink;
            link.enable(linkOn);
            if (!linkOn)
                peers = 0;
        }
        auto state = link.captureAppSessionState();
        auto now = link.clock().micros();
        // The timeline drives every DSP edge. Never follow an out-of-range clock.
        double incoming = state.tempo();
        if (!std::isfinite(incoming) || incoming < 20. || incoming > 300.) {
            link.enable(false);
            abletonLinkEnabled = linkOn = false;
            peers = 0;
            state = link.captureAppSessionState();
            state.setTempo(std::isfinite(incoming) ? std::clamp(incoming, 20., 300.) : 120., now);
            state.setIsPlaying(false, now);
            link.commitAppSessionState(state);
            clear();
            following = resetting = false;
            entry = -1;
            continue;
        }
        int q = quantum.load();
        int count = linkOn ? int(link.numPeers()) : 0;
        bool joined = peers.exchange(count) < count;
        // A newly discovered Link peer may have missed the initial play command.
        if (linkOn && (joined || subscribers > subscribed))
            announceAt = now + 350ms;
        subscribed = subscribers;
        bool announce = linkOn && now >= announceAt && state.isPlaying() && count;
        if (now >= announceAt)
            announceAt = std::chrono::microseconds::max();
        if (announce) {
            // Link folds the arrangement origin into its local timeline on a session change.
            // Recreate the arrangement at the same beat so play carries an absolute position.
            state.setArrangementBeatAtTime(state.beatAtTime(now, bar), now);
            state.setIsPlaying(true, now);
        }
        int tempo = tempoRequest.exchange(0);
        if (tempo >= 20 && tempo <= 300)
            state.setTempo(tempo, now);
        bool change = toggle.exchange(false);
        bool reset = resetRequest.exchange(false);
        if (change) {
            if (state.isPlaying())
                state.setIsPlaying(false, now);
            else {
                // Link normally starts immediately when alone. Keep the selected grid
                // even before another participant arrives.
                auto launch = now;
                if (count == 0) {
                    double next = std::ceil(state.beatAtTime(now, q) / q) * q;
                    launch = state.timeAtBeat(next, q);
                }
                state.setIsPlayingAndRequestBeatAtTime(true, launch, 0., q);
            }
        } else if (reset) {
            if (!state.isPlaying()) {
                state.setIsPlaying(false, now);
                state.setArrangementBeatAtTime(0., now);
            } else if (state.beatAtTime(now, bar) >= 0) {
                // Leave at least 50 ms for delivery before the chosen downbeat.
                auto target = std::ceil(state.beatAtTime(now + 50ms, bar));
                state.setArrangementBeatAtTime(0., state.timeAtBeat(target, bar));
            }
        }
        if (change || reset || tempo || announce)
            link.commitAppSessionState(state);
        double observedTempo = state.tempo();
        bpm = float(std::isfinite(observedTempo) ? std::clamp(observedTempo, 20.0, 300.0) : 120.0);
        if (!state.isPlaying()) {
            if (position == stopped && state.timeForIsPlaying() != stopStamp)
                ++stoppedResets;
            stopStamp = state.timeForIsPlaying();
            position = stopped;
            following = false;
            resetting = false;
            entry = -1;
        } else {
            auto pos = int64_t(std::llround(state.beatAtTime(now, bar) * unit));
            if (!following) {
                // A late join waits locally without changing the existing arrangement.
                if (entry < 0)
                    entry = pos <= unit / 16 ? 0 : ((pos + q * unit - 1) / (q * unit)) * q * unit;
                if (pos < 0)
                    entry = 0;
                following = pos >= entry;
                position = following ? pos : waiting;
            } else if (pos < 0) {
                // Link applies the new origin immediately. Keep the old grid until zero.
                if (!resetting)
                    heldBeat = (position.load() - pos + unit / 2) / unit;
                resetting = true;
                position = std::max<int64_t>(0, heldBeat * unit + pos);
            } else {
                resetting = false;
                position = pos;
            }
        }
#ifdef _WIN32
        if (timer && SetWaitableTimer(timer, &delay, 0, nullptr, nullptr, FALSE))
            WaitForSingleObject(timer, 10);
        else
#endif
            std::this_thread::sleep_for(1ms);
    }
#ifdef _WIN32
    if (timer)
        CloseHandle(timer);
#endif
}
