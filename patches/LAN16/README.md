# LAN16 · Two-way test for Rack 2.6.6 on Windows x64

[Download LAN16 · Both patches and instructions (ZIP)](https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.6/SignalCultLink-0.0.6-LAN16.zip)

## Install on both computers

[Signal Cult](https://rewired.github.io/signal-cult-vcv/) · [Signal Cult Link 0.0.6 Preview](https://github.com/rewired/signal-cult-link-vcv/releases/tag/v0.0.6)

- [VCV Free](https://library.vcvrack.com/Fundamental) — [LFO](https://library.vcvrack.com/Fundamental/LFO), [Gates](https://library.vcvrack.com/Fundamental/Gates), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [Viz](https://library.vcvrack.com/Fundamental/Viz), [Split](https://library.vcvrack.com/Fundamental/Split), [Scope](https://library.vcvrack.com/Fundamental/Scope), [VCO](https://library.vcvrack.com/Fundamental/VCO), [ADSR](https://library.vcvrack.com/Fundamental/ADSR)
- [Bogaudio POLYCON16](https://library.vcvrack.com/Bogaudio/Bogaudio-PolyCon) · [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey)
- Stoermelder PackOne 2.7.0 — [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) · [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)

Rack includes Audio 2. The portable patches have no audio device selected. Leave Listen at zero for a visual test. The Inklen palette is embedded and supplied separately in case your preferences override it.

## Connect

1. Extract the ZIP. Open **LAN16 - PC A.vcv** on A and **LAN16 - PC B.vcv** on B. Use one instance per computer. Each patch has a different identity and listens to the other one.
2. On each computer, right-click SESSION → Network interface. Select the local private adapter on the same subnet. Leave Ableton Link off for independent start and stop.
3. Use SESSION → Session key → Copy session key on A. Transfer it privately to B and use Paste session key there. This changes B’s local key. Keep a private copy of its previous key if needed. Clear both clipboards. The files contain no key.
4. Click **LAN OFF** on both. Wait for **LAN ON**, **LINK OFF RX 1** and four ×16 routes. Keep the existing RECEIVE assignments. If RX stays at zero, check the key, adapter, private firewall permissions and multicast between hosts. See the [LAN manual](https://rewired.github.io/signal-cult-link-vcv/#lan).

## Test both directions

1. Tap **RST** on both. Press **RUN** once on A. After the beat boundary, check **RX from A** on B. B receives while stopped. Pitch is always present while connected.
2. Press **RUN** on B. Check **RX from B** on A. All four Split counters on each computer should read 16. The four Viz columns show all lanes at once.
3. Tap **RST** while running to restart the local waves together on the next beat. Stop A with RUN. B should lose motion, gates and flashes while A still receives B. Stop B and reset both. Disconnect via LAN ON when done.

| SEND → RECEIVE | Display | Expected on the receiving computer |
|---|---|---|
| 1 Waves · CV | R CV | 16 independent sine CVs, roughly −5 to +5 V. Rates rise across A’s channels and fall across B’s. |
| 2 Pitch · V/OCT | R V | A sends −8 to +7 semitones, B sends +8 to −7. Each step is 1/12 V. Lane 9 is 0 V and looks dark. |
| 3 Gates · GATE | R G | 0 or 10 V. Each gate stays high for half a cycle. |
| 4 Triggers · TRIG | R T | A short pulse at each falling gate edge. Flash stretches it to 100 ms locally for the display. The raw pulse is available on RECEIVE 4. |

**Inspect one lane.** CV / Pitch and Gate / Flash show lane 1. Expect +0.667 V on A and −0.667 V on B. Move the scope cable ends at CV tap, V tap, G tap and T tap to the same numbered output to inspect another lane. Lane 16 should read −0.583 V on A and +0.583 V on B. M on one RECEIVE row silences just that signal across all lanes. Click again to restore it.

**Optional listening.** Select an audio device and slowly raise Listen. RX tone and RX env synthesize lane 1 locally from pitch and gate. The same tone goes to both speakers. Network audio is not used.

**GOTO** with the pointer over the rack — Shift+1 SESSION, Shift+6 Waves, Shift+7 RX, Shift+8 Viz, Shift+9 scopes, Shift+0 RX tone.

## Licensing

The technical patch configurations use GPL-3.0-or-later. See LICENSE and NOTICES.md
in the archive. To build the public ZIP from the repository root, run `make lan16`.
