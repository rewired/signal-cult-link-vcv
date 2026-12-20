# LAN16 · Test in beide Richtungen mit Rack 2.6.6 für Windows x64

[LAN16 herunterladen · Beide Patches und Anleitung (ZIP)](https://github.com/rewired/signal-cult-link-vcv/releases/download/v0.0.6/SignalCultLink-0.0.6-LAN16.zip)

## Auf beiden Rechnern installieren

[Signal Cult](https://rewired.github.io/signal-cult-vcv/) · [Signal Cult Link 0.0.6 Preview](https://github.com/rewired/signal-cult-link-vcv/releases/tag/v0.0.6)

- [VCV Free](https://library.vcvrack.com/Fundamental) — [LFO](https://library.vcvrack.com/Fundamental/LFO), [Gates](https://library.vcvrack.com/Fundamental/Gates), [VCA](https://library.vcvrack.com/Fundamental/VCA-1), [Viz](https://library.vcvrack.com/Fundamental/Viz), [Split](https://library.vcvrack.com/Fundamental/Split), [Scope](https://library.vcvrack.com/Fundamental/Scope), [VCO](https://library.vcvrack.com/Fundamental/VCO), [ADSR](https://library.vcvrack.com/Fundamental/ADSR)
- [Bogaudio POLYCON16](https://library.vcvrack.com/Bogaudio/Bogaudio-PolyCon) · [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey)
- Stoermelder PackOne 2.7.0 — [GLUE](https://library.vcvrack.com/Stoermelder-P1/Glue) · [GOTO](https://library.vcvrack.com/Stoermelder-P1/Goto)

Audio 2 gehört zu Rack. In den portablen Patches ist kein Audiogerät ausgewählt. Für den Sichttest bleibt Listen auf null. Die Inklen-Palette ist eingebettet und liegt zusätzlich als Preset bei, falls deine Einstellungen die eingebetteten Farben überschreiben.

## Verbindung herstellen

1. Entpacke die ZIP-Datei. Öffne **LAN16 - PC A.vcv** auf A und **LAN16 - PC B.vcv** auf B. Starte pro Rechner eine Instanz. Jeder Patch hat eine eigene Kennung und empfängt die Gegenstelle automatisch.
2. Wähle auf beiden Rechnern per Rechtsklick auf SESSION → Network interface den jeweiligen privaten Netzwerkadapter im selben Subnetz. Lass Ableton Link für getrenntes Starten und Stoppen ausgeschaltet.
3. Kopiere auf A über SESSION → Session key → Copy session key den Schlüssel. Übertrage ihn vertraulich zu B und wähle dort Paste session key. Das ersetzt den lokalen Schlüssel auf B. Sichere den bisherigen Schlüssel bei Bedarf vorher privat. Leere danach beide Zwischenablagen. Die Patches enthalten keinen Schlüssel.
4. Klicke auf beiden Seiten **LAN OFF** an. Warte auf **LAN ON**, **LINK OFF RX 1** und vier Routen mit ×16. Lass die RECEIVE-Zuordnung unverändert. Bleibt RX bei null, prüfe Schlüssel, Adapter, Firewall-Freigabe für private Netze und Multicast zwischen den Rechnern. Mehr dazu im [LAN-Handbuch](https://rewired.github.io/signal-cult-link-vcv/#lan-de).

## Beide Richtungen testen

1. Tippe auf beiden Seiten **RST** an. Drücke auf A einmal **RUN**. Prüfe ab dem nächsten Beat auf B **RX from A**. B empfängt auch bei gestopptem Transport. Die Tonhöhenspannungen liegen bereits an, sobald die Verbindung steht.
2. Drücke auch auf B **RUN**. Prüfe auf A **RX from B**. Auf jedem Rechner sollten alle vier Split-Anzeigen 16 melden. Die vier Viz-Spalten zeigen alle Kanäle gleichzeitig.
3. Mit **RST** starten die lokalen Wellen im laufenden Betrieb auf dem nächsten Beat gemeinsam neu. Stoppe A mit RUN. Auf B sollten Bewegung, Gates und Blitze enden, während A weiter von B empfängt. Stoppe B und drücke auf beiden Seiten RST. Trenne zum Schluss über LAN ON die Verbindung.

| SEND → RECEIVE | Anzeige | Erwartung am Empfänger |
|---|---|---|
| 1 Waves · CV | R CV | 16 unabhängige Sinusspannungen von etwa −5 bis +5 V. Bei A werden sie mit steigender Kanalnummer schneller, bei B langsamer. |
| 2 Pitch · V/OCT | R V | A sendet −8 bis +7 Halbtöne, B +8 bis −7. Jeder Schritt entspricht 1/12 V. Kanal 9 liegt bei 0 V und bleibt dunkel. |
| 3 Gates · GATE | R G | 0 oder 10 V. Jedes Gate bleibt eine halbe Periode lang offen. |
| 4 Triggers · TRIG | R T | Ein kurzer Impuls pro fallender Gate-Flanke. Flash verlängert ihn lokal für die Anzeige auf 100 ms. Der Originalimpuls liegt an RECEIVE 4 an. |

**Einzelkanal prüfen.** CV / Pitch und Gate / Flash zeigen zunächst Kanal 1. Auf A erwartest du +0,667 V, auf B −0,667 V. Stecke für einen anderen Kanal die vier Scope-Kabel an CV tap, V tap, G tap und T tap auf dieselbe Ausgangsnummer um. Kanal 16 sollte auf A −0,583 V und auf B +0,583 V zeigen. Mit M in einer RECEIVE-Zeile schaltest du nur diesen Signaltyp auf allen 16 Kanälen stumm. Ein zweiter Klick hebt die Stummschaltung auf.

**Optional hören.** Wähle ein Audiogerät und drehe Listen langsam auf. RX tone und RX env erzeugen vor Ort aus Pitch und Gate von Kanal 1 einen Ton für beide Lautsprecher. Über das Netzwerk laufen nur Steuersignale.

**GOTO** mit Mauszeiger über dem Rack — Umschalt+1 SESSION, Umschalt+6 Waves, Umschalt+7 RX, Umschalt+8 Viz, Umschalt+9 Scopes, Umschalt+0 RX tone.

## Lizenz

Die technischen Patch-Konfigurationen stehen unter GPL-3.0-or-later. Die Dateien
LICENSE und NOTICES.md im Archiv enthalten die Lizenz und die Quellenhinweise.
