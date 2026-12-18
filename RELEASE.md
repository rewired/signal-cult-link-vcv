Signal Cult Link lets performers share transport and control signals across VCV Rack instances on a trusted local network. This first public preview is for Windows x64, tested with Rack Free 2.6.6.

- **session** shares tempo, start, stop and reset via Ableton Link. Join on a beat, bar or 16-beat phrase.
- **send** publishes eight CV, pitch, gate or trigger channels per bank. Add more banks for each artist as needed.
- **receive** routes individual channels or a whole bank. Saved routes survive disconnects and reconnect by identity.

### Install and explore

Close Rack and put **SignalCultLink-2.0.0.0-win-x64.vcvplugin** in `%LOCALAPPDATA%\Rack2\plugins-win-x64`. Restart Rack. The leading 2 in the package version identifies Rack 2. The project version is **0.0.0**.

[Open the interactive manual](https://rewired.github.io/signal-cult-link-vcv/) or jump to [session](https://rewired.github.io/signal-cult-link-vcv/#session), [send](https://rewired.github.io/signal-cult-link-vcv/#send) or [receive](https://rewired.github.io/signal-cult-link-vcv/#receive).

The plugin includes the offline English manual. You can also download **Signal-Cult-Link.html** separately and open it in your browser. Compare Connected and Disconnected in both themes in the overview and all three module chapters.

### Before a live session

Use a trusted, isolated LAN. The network service has no authentication or encryption. Networking starts off. Enable LAN on one session module per Rack instance. Check LINK and RX before playing.

Tests cover multiple processes and three local participants on one computer. Two physical computers, eight simultaneous peers and end-to-end latency remain untested. Control signals are not sample-accurate. Audio and video streaming are outside this preview.

If upgrading from the early numeric routing prototype, update all participants, reassign receive sources and save your patches.

**SignalCultLink-0.0.0-source.zip** includes the pinned submodules. **SHA256SUMS.txt** covers the plugin, standalone manual and complete source archive.
