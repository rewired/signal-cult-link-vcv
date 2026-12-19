### Unreleased · Windows x64

Update all participants together. SCL2 replaces the previous networking protocol. Existing artist IDs and routes remain in patches. Select a private adapter on each computer and share one freshly generated Session key privately. Same-computer sessions default to localhost. Windows DPAPI migrates version 2 local settings automatically. Confirm RX before playing.

Ableton Link is optional and uses unencrypted UDP independently of room membership. Enable sync on each trusted machine for shared tempo and transport. Lock and Revoke filter local artist IDs. Rotate the key when membership changes.

See the [visual manual](https://rewired.github.io/signal-cult-link-vcv/) and [Signal Cult downloads](https://rewired.github.io/signal-cult-vcv/).

### Previous releases

### Changes in 0.0.2

Separate banks with the new 2 HP Plate. Right-click to choose an accent or enter a hex color. This divider works without a network session.

Signal Cult Link lets performers share transport and control signals across VCV Rack instances on a trusted local network. This first public preview is for Windows x64, tested with Rack Free 2.6.6.

- **session** shares tempo, start, stop and reset via Ableton Link. Join on a beat, bar or 16-beat phrase.
- **send** publishes eight CV, pitch, gate or trigger channels per bank. Add more banks for each artist as needed.
- **receive** routes individual channels or a whole bank. Saved routes survive disconnects and reconnect by identity.

### Changes in 0.0.1

SEND keeps its bank while restoring saved identities. Existing routes keep stable addresses as new sources arrive. Local registry and network regression tests cover duplicate IDs, source limits and reconnection. There is no patch format change from 0.0.0.
