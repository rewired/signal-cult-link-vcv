# Signal Cult Link releases

## 2.1.0 · VCV Library candidate

The Rack manifest, package and manual now share one version. Routine updates increment the final number, starting with 2.1.1 and 2.1.2. A larger version change requires an explicit milestone. Existing module IDs and patch connections stay unchanged.

The dependency clean step preserves the Ableton Link and Asio sources. The plugin includes the applicable OpenSSL terms on Linux and macOS.

### Signal Cult Link 0.0.6 · Windows preview

The manual keeps the active explanation beside the panel on desktop and below it on phones. The tour updates its control names when the other artist disconnects. Existing patches, keys and routes still work.

[Download LAN16](https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.6/SignalCultLink-0.0.6-LAN16.zip) and extract the archive before opening Signal Cult Link.html.

### Signal Cult Link 0.0.5 · Windows preview

Session, Send, Receive and Plate now use the shared Signal Cult design. The manual shows new panel captures in both themes, including disconnected states. The LAN16 pair uses the same signal format as 0.0.4. No key or route migration is required.

[Download LAN16](https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.5/SignalCultLink-0.0.5-LAN16.zip) and extract the archive before opening Signal Cult Link.html. See the [LAN guide](https://rewired.github.io/signal-cult-link-vcv/#lan) for setup.

### Signal Cult Link 0.0.4 · Polyphonic Windows preview

Every SEND input and RECEIVE output now carries up to 16 independent voices. All eight inputs can carry CV at once, for 128 modulation values per bank. Each jack has one signal type. CV and V/OCT preserve voice order and voltage, limited to ±12 V per voice. TRIG and GATE track individual edges. Voice counts follow the cable automatically.

Look for **POLY 16** on SEND and **CV x16** on RECEIVE. Mute silences the entire output while preserving its width. Removing a cable or losing a source clears all voices. A held gate can return after reconnecting. CV updates are about 8 ms apart. This preview is for control signals.

### Upgrade together

Install 0.0.4 on all participants. Discovery and signal records changed, so 0.0.3 and earlier cannot join. SCL2 encryption and the patch format remain unchanged. Existing routes, names, mutes and local keys carry over. Check existing polyphonic inputs before playing. Earlier versions forwarded only voice one. Use Split to select that voice if you need the previous behavior. Ableton Link sync remains optional and uses unencrypted UDP independently of the room.

### Two-way LAN16 test

[Download the LAN16 test kit (ZIP)](https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.4/SignalCultLink-0.0.4-LAN16.zip) · [English guide](https://rewired.github.io/signal-cult-link-vcv/#lan) · [Deutsche Anleitung](https://rewired.github.io/signal-cult-link-vcv/#lan-de)

Extract the ZIP before opening `LAN16 - PC A.vcv` on A and `LAN16 - PC B.vcv` on B. Each direction carries 16 channels each of CV, V/OCT, gates and triggers. The ZIP includes the offline visual manual `Signal Cult Link.html`, English and German instructions and the Inklen preset `signal cult.vcvm`. Install VCV Free, Bogaudio, Inklen Cable Colour Key and Stoermelder PackOne on both computers. Choose a private network adapter and share your session key privately. The patches contain no key or audio device selection.

Both directions were tested with two local Rack instances. This documentation and patch update keeps the original plugin DLL.

### Installation and files

Close Rack and place `SignalCultLink-2.0.0.4-win-x64.vcvplugin` in `%LOCALAPPDATA%/Rack2/plugins-win-x64` on each computer. Leave it packed and restart Rack. Tested locally with Rack Free 2.6.6. Physical two-computer LAN validation is pending.

The plugin includes the offline visual manual. The separate `Signal-Cult-Link.html` download is optional. The complete `SignalCultLink-0.0.4-source.zip` includes the pinned Ableton Link and Asio sources. Verify downloads against `SHA256SUMS.txt`.

[Polyphony](https://rewired.github.io/signal-cult-link-vcv/#poly) · [16 CV-Signale auf Deutsch](https://rewired.github.io/signal-cult-link-vcv/#poly-de) · [LAN test](https://rewired.github.io/signal-cult-link-vcv/#lan) · [Signal Cult](https://rewired.github.io/signal-cult-vcv/)

### Previous releases

### Signal Cult Link 0.0.3 · Windows x64 preview

Signal Cult Link connects VCV Rack sessions on Windows x64. This preview adds encrypted SEND and RECEIVE connections, authenticated discovery, local session locking and per-artist revocation. Networking starts disconnected. CV and pitch are limited to ±12 V.

Follow the [two-computer LAN test](https://rewired.github.io/signal-cult-link-vcv/#lan) or [LAN-Test auf Deutsch](https://rewired.github.io/signal-cult-link-vcv/#lan-de). Both versions are included in the offline manual. Physical LAN validation is pending.

### Upgrade from 0.0.2

Update all participants together. SCL2 replaces the previous networking protocol. Existing artist IDs and routes remain in patches. Select a private adapter on each computer and share one freshly generated Session key privately. Same-computer sessions default to localhost. Windows DPAPI migrates version 2 local settings automatically. Confirm RX before playing.

Ableton Link is optional and uses unencrypted UDP independently of room membership. Enable sync on each trusted machine for shared tempo and transport. Lock and Revoke filter local artist IDs. Rotate the key when membership changes.

See the [visual manual](https://rewired.github.io/signal-cult-link-vcv/) and [Signal Cult downloads](https://rewired.github.io/signal-cult-vcv/).

### Installation and files

Close Rack and place `SignalCultLink-2.0.0.3-win-x64.vcvplugin` in `%LOCALAPPDATA%/Rack2/plugins-win-x64` on each computer. Leave the package intact and restart Rack. Tested with Rack Free 2.6.6.

The plugin includes the offline manual. The separate `Signal-Cult-Link.html` download is optional. Open it in your browser and choose **LAN test**. The complete `SignalCultLink-0.0.3-source.zip` includes the pinned Ableton Link and Asio sources. Verify downloads against `SHA256SUMS.txt`.

### Changes in 0.0.2

Separate banks with the new 2 HP Plate. Right-click to choose an accent or enter a hex color. This divider works without a network session.

Signal Cult Link lets performers share transport and control signals across VCV Rack instances on a trusted local network. This first public preview is for Windows x64, tested with Rack Free 2.6.6.

- **session** shares tempo, start, stop and reset via Ableton Link. Join on a beat, bar or 16-beat phrase.
- **send** publishes eight CV, pitch, gate or trigger channels per bank. Add more banks for each artist as needed.
- **receive** routes individual channels or a whole bank. Saved routes survive disconnects and reconnect by identity.

### Changes in 0.0.1

SEND keeps its bank while restoring saved identities. Existing routes keep stable addresses as new sources arrive. Local registry and network regression tests cover duplicate IDs, source limits and reconnection. There is no patch format change from 0.0.0.
