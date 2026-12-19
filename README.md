# Signal Cult Link · 0.0.2

[Plate](https://rewired.github.io/signal-cult-link-vcv/#plate) · Separate banks with the new 2 HP Plate. Right-click to choose an accent or enter a hex color. This divider works without a network session.

[← Signal Cult · All manuals and downloads](https://rewired.github.io/signal-cult-vcv/)

**[Download](https://github.com/rewired/signal-cult-link-vcv/releases/tag/v0.0.2)** · [Visual manual](https://rewired.github.io/signal-cult-link-vcv/) · [Quick start](https://rewired.github.io/signal-cult-link-vcv/#start)

Windows x64 preview for Rack 2.6.6. The manifest prefixes the internal
version with the Rack ABI major (2.0.0.2).
Close Rack, place the .vcvplugin in %LOCALAPPDATA%/Rack2/plugins-win-x64
and reopen Rack. Use only a trusted, isolated LAN. Testing so far covers
multiple local processes on one computer.

## Live panels

[![Dark panels running in Rack](docs/dark.png)](https://rewired.github.io/signal-cult-link-vcv/#tour)

[Light theme](docs/light.png) · [Disconnected source](docs/offline.png)

- [SESSION](https://rewired.github.io/signal-cult-link-vcv/#session) (14 HP) — Click LAN OFF to connect. LAN ON opens a disconnect
  action. Click the display to rename the artist. The sixteen segments track
  the current beat, grouped into four bars. LINK counts other Link peers.
  RX counts inbound OSCQuery subscriptions to remote artists. Choose Link
  accent from the SESSION context menu to set all three panels. The six colors
  follow the Rack theme and the selection is saved with SESSION.
- [SEND](https://rewired.github.io/signal-cult-link-vcv/#send) (12 HP) — Click the header display to name the bank. Click a row to
  edit its name or signal type. Connected inputs display volts, gate state
  or trigger activity. A short flash holds a trigger visible for 120 ms.
- [RECEIVE](https://rewired.github.io/signal-cult-link-vcv/#receive) (12 HP) — Click a row to select artist, SEND and channel. ALL 8
  assigns a complete bank. Hover for full names. M locally forces one output
  to zero volts until MUTE is clicked again. Other listeners keep receiving.
  Muting a pitch signal sets pitch to 0 V and does not silence the oscillator.
  Mutes are saved per output. OFFLINE preserves the route while the source
  is absent.

## Try it

Use one SESSION in each Rack instance on a trusted, isolated LAN. Right-click
SESSION, enter an artist name and press Enter. Choose Connect LAN on each
instance. The panel shows Link peers and the number of inbound OSCQuery
connections. The SESSION menu lists the available remote SEND modules.

1. Add as many SEND modules as needed. Right-click each to name it, for
   example Drums or Bass. Open a channel submenu to name the input and select
   CV, TRIG, GATE or V/OCT. Press Enter to apply names (48 UTF-8 bytes maximum).
2. On another instance, right-click RECEIVE. Choose All eight outputs, then
   an artist and SEND to map inputs 1–8 to the corresponding outputs.
3. For an individual output select artist, SEND and channel. Each output
   may use a different artist or share a source with another output.
   Disconnect clears a selection. Offline assignments remain in the patch
   and return to zero until the selected artist and SEND reappear.
4. Save each patch. Network connections require Connect LAN after reopening.
   Use Disconnect LAN before removing SESSION.

### Identity and migration

Each SESSION and SEND stores a random identifier. RECEIVE saves artist ID,
SEND ID and channel index, along with names for offline display. Renaming or
reordering sources leaves routes intact. Duplicating a SEND in one patch
creates a fresh ID. Deleting a SEND and creating a new one with the same name
requires reassignment. Short ID fragments in menus distinguish repeated names.

When using one patch as a template on multiple computers, choose New artist ID
for copied patch on the offline SESSION of each copy and save it before
connecting. A second connection claiming the same identity is ignored.

This changes the original single-source prototype. Old numeric RECEIVE
selections have no artist or SEND identity and load unassigned. Reassign
them in the menu and save. Update all participants together.

## Network limits

To limit OSCQuery connections, set the Windows environment variable `SIGNAL_CULT_LINK_PEERS` before launching Rack. Enter exact IPv4 addresses separated by commas without spaces, for example `192.168.1.20,192.168.1.21`. Include your own LAN address for multiple instances on one computer. Apply the filter on every participant. With the variable unset, OSCQuery accepts all reachable peers when LAN is on. The filter covers incoming directory requests and subscriptions and outgoing subscriptions. It does not authenticate peers, encrypt traffic or restrict Ableton Link or mDNS. Use a trusted, isolated network.

Each remote directory may contain up to 64 SEND banks and 256 KiB. The process remembers up to 512 discovered identities, with additional space for restoring saved routes up to 1,024 total. Existing routes retain their addresses. New identities above the limit are ignored until Rack restarts. If Rack logs a restore limit warning, restart and reopen the original before saving.

## Session transport

Connect LAN on each instance. Use the SESSION peer count to check Ableton Link.
CONNECTED reports the separate OSC channel subscriptions. The internal version
is 0.0.2. Network access is opt-in and playback is never saved as running.

- RUN or a rising edge on its TRIG input starts everyone at 1.1.1 on the
  chosen grid. Press again to cancel ARMED or stop PLAY. Stop is immediate.
  The three-position switch selects BEAT, BAR (default) or PHRASE.
- Joining an existing performance waits locally for the chosen boundary.
  The existing performers continue. The display counts phrase, bar within
  phrase and beat within bar from one. The meter is 4/4 with four bars per phrase.
- RST or its TRIG input during playback returns all participants to 1.1.1
  on the next beat with at least 50 ms lead time. A stopped reset pulses RST
  without starting playback. An armed start already targets 1.1.1.
- BPM + and BPM - change the shared tempo by one BPM per tap (20 to 300).
  A standalone session initializes at 120 BPM. Joining adopts Link tempo.

| Output | Behaviour |
| --- | --- |
| CLK | One 10 V pulse per quarter note |
| BAR | Pulse at beats 1, 5, 9 and 13 of the phrase |
| PHRASE | Pulse at the first beat of every 16-beat phrase |
| RUN | 10 V during local playback, 0 V while armed or stopped |
| RST | Pulse on launch, local entry and reset |
| PHASE | Beat ramp from 0 to just below 10 V, zero when inactive |

Pulses last 1 ms. The downbeat and reset share a DSP frame. Arrangement Sync
in the pinned Ableton Link dependency carries the shared position. A running
peer reannounces that position after discovery so late arrivals can join.
Tempo and position derive from Link. No OSC clock packets are required.

## Network and limitations

The prototype binds HTTP and WebSocket to all IPv4 interfaces on an ephemeral
port. There is no authentication or encryption. Any reachable client can read
the signals. Discovery uses mDNS PTR queries and SRV responses for
_oscjson._tcp.local. The client uses the source address of the response.
Up to eight simultaneous remote endpoints are accepted per instance. Link tempo and playback can also
interact with other Link-enabled applications on the network.

OSCQuery root and HOST_INFO are available over HTTP. LISTEN and IGNORE
use WebSocket text messages. The client subscribes to all eight slots of every SEND from each peer.
OSC paths /<send-id>/1 through /<send-id>/8 are scoped to the artist identified by SC_ARTIST_ID at the root. DESCRIPTION
holds the name. The SC_SIGNAL metadata extension distinguishes CV and V/OCT
(both OSC float volts), TRIG (OSC impulse I) and GATE (OSC integer 0 or 1).
The read-only /rev integer is a directory revision and heartbeat. A change
causes a fresh HTTP query over the existing session. No custom packet framing
is used. Persistent IDs identify routing targets but do not authenticate them.

CV and pitch are sampled at intervals of at least 8 ms without interpolation.
Event counters preserve trigger counts and alternating gate edges, not original
timing. Receive regenerates 1 ms triggers and 0/10 V gates. When the connection
is lost, outputs go to zero after disconnect detection (heartbeat timeout 1 s).
Events while offline are discarded. A gate still high on reconnect is restored.
The Link worker polls position
at approximately 1 ms intervals. No sample-accurate scheduling is claimed.

## Build and verification

In MSYS2 MinGW64 with Rack SDK 2.6.6 and RACK_DIR configured, run
git submodule update --init --recursive and make -j3. Run make dist to package the plugin and offline manual. The test tools also
use MinGW Jansson and an installed Rack Free 2.6.6.

- Run `make registry` to test SEND identity restoration, bounded source storage and peer filtering without opening any sockets. Use clang-format 19.1.7 for the code in src.
- tests/panels.cpp exercises the Rack window with a second local engine,
  patched ports, a long name, mute isolation and both panel themes. It writes
  screenshots to the isolated test profile. Run it on an idle Link network.
- tests/load.cpp loads the DLL and processes each model in an isolated profile.
- Run make probes, then run each probe separately in an idle Link network.
- build/pair.exe checks channel exchange and reconnection.
- build/multi.exe checks three local artists, multiple SEND modules, repeated
  names, identity collisions between senders, removal, replacement and rejoin.
- build/transport.exe checks clock and reset edges, tempo, late entry, shared
  start/stop, reset and phrase alignment using two local Link instances.
- tests/process.cpp and tests/process.ps1 run separate processes on one host.
  Use an otherwise idle Link network. The test exchanges a gate to verify both subscriptions before firing. It does not measure transport accuracy or latency.

## Next steps

Verify on separate machines. Add full DNS-SD records, interface selection and timing
measurements. Profile traffic with more artists and selectively subscribe to routed channels. No audio or video streaming.

GPL-3.0-or-later. Dependencies retain their own licenses in dep/link
(Ableton Link and Asio), dep/http (cpp-httplib) and dep/mdns (mdns).
