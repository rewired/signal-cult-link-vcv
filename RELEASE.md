### Changes in 0.0.2

Separate banks with the new 2 HP Plate. Right-click to choose an accent or enter a hex color. This divider works without a network session.

Signal Cult Link lets performers share transport and control signals across VCV Rack instances on a trusted local network. This first public preview is for Windows x64, tested with Rack Free 2.6.6.

- **session** shares tempo, start, stop and reset via Ableton Link. Join on a beat, bar or 16-beat phrase.
- **send** publishes eight CV, pitch, gate or trigger channels per bank. Add more banks for each artist as needed.
- **receive** routes individual channels or a whole bank. Saved routes survive disconnects and reconnect by identity.

### Changes in 0.0.1

SEND keeps its bank while restoring saved identities. Existing routes keep stable addresses as new sources arrive. Local registry and network regression tests cover duplicate IDs, source limits and reconnection. There is no patch format change from 0.0.0.

To limit OSCQuery connections, set the Windows environment variable `SIGNAL_CULT_LINK_PEERS` before launching Rack. Enter exact IPv4 addresses separated by commas without spaces, for example `192.168.1.20,192.168.1.21`. Include your own LAN address for multiple instances on one computer. Apply the filter on every participant. With the variable unset, OSCQuery accepts all reachable peers when LAN is on. The filter covers incoming directory requests and subscriptions and outgoing subscriptions. It does not authenticate peers, encrypt traffic or restrict Ableton Link or mDNS. Use a trusted, isolated network.

Each remote directory may contain up to 64 SEND banks and 256 KiB. The process remembers up to 512 discovered identities, with additional space for restoring saved routes up to 1,024 total. Existing routes retain their addresses. New identities above the limit are ignored until Rack restarts. If Rack logs a restore limit warning, restart and reopen the original before saving.

### Install and explore

Close Rack and put **SignalCultLink-2.0.0.2-win-x64.vcvplugin** in `%LOCALAPPDATA%\Rack2\plugins-win-x64`. Restart Rack. The leading 2 in the package version identifies Rack 2. The project version is **0.0.2**.

[Open the interactive manual](https://rewired.github.io/signal-cult-link-vcv/) or jump to [session](https://rewired.github.io/signal-cult-link-vcv/#session), [send](https://rewired.github.io/signal-cult-link-vcv/#send) or [receive](https://rewired.github.io/signal-cult-link-vcv/#receive).

The plugin includes the offline English manual. You can also download **Signal-Cult-Link.html** separately and open it in your browser. Compare Connected and Disconnected in both themes in the overview and all three module chapters.

### Before a live session

Use a trusted, isolated LAN. The network service has no authentication or encryption. Networking starts off. Enable LAN on one session module per Rack instance. Check LINK and RX before playing.

Tests cover multiple processes and three local participants on one computer. Two physical computers, eight simultaneous peers and end-to-end latency remain untested. Control signals are not sample-accurate. Audio and video streaming are outside this preview.

If upgrading from the early numeric routing prototype, update all participants, reassign receive sources and save your patches.

**SignalCultLink-0.0.1-source.zip** includes the pinned submodules. **SHA256SUMS.txt** covers the plugin, standalone manual and complete source archive.
