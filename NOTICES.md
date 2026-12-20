# Signal Cult Link notices

Copyright © 2026 Signal Cult contributors. The original software, documentation
and technical LAN16 patch configurations use [GPL-3.0-or-later](LICENSE).
The Signal Cult logo and both favicon variants are original work by rewired-vfx. The four light and dark brand SVGs are also available under [GPL-3.0-or-later](LICENSE). Earlier permissions remain valid.

## Software in the plugin

- [Ableton Link](https://github.com/Ableton/link/tree/fd3cc12552995f16dd91109b4122fd02d8594f9f), copyright 2016 Ableton AG, GPL-2.0-or-later. This build uses the GPLv3 option. See LICENSE.md and GNU-GPL-v2.0.md.
- Standalone Asio, copyright Christopher M. Kohlhoff, Boost Software License 1.0. See COPYING and LICENSE_1_0.txt.
- Linux and macOS statically link [OpenSSL 3 libcrypto](https://openssl-library.org/source/), Apache-2.0. See OpenSSL-license.txt in those packages. The build downloads the pinned source archive, verifies its SHA-256 digest and compiles libcrypto for the target. Linux loads the system libsecret-1.so.0 at runtime. Apple Security and CoreFoundation, and Windows networking and cryptography services, are platform dependencies.
- For corresponding source, use the [matching release](https://github.com/rewired/signal-cult-link-vcv/releases) with the shared kit, Ableton Link and Asio submodules. Preserve the matching OpenSSL source and build instructions when redistributing static builds.

## Assets and examples

Oxanium SemiBold © 2019 The Oxanium Project Authors, SIL OFL 1.1.
[VCV Rack](https://github.com/VCVRack/Rack/blob/v2/LICENSE.md) supplies the host and component graphics. Rack component graphics © 2016–2023 VCV, CC BY-NC 4.0. Manual captures add cropping and interactive markers. Core panel designs © VCV, CC BY-NC-ND 4.0. Other panels remain the work of their authors.

LAN16 references Core, [Fundamental](https://library.vcvrack.com/Fundamental), [Bogaudio](https://library.vcvrack.com/Bogaudio), [Inklen Cable Colour Key](https://library.vcvrack.com/Inklen-CableColourKey/CableColourKey) and [Stoermelder PackOne](https://library.vcvrack.com/Stoermelder-P1). Install those plugins separately. Their binaries are outside the patch collection.
