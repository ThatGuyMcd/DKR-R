# Third-party software and assets

DKR-R project code is distributed under `LICENSE.md`. A runtime linked with
N64ModernRuntime must also satisfy GPL-3.0; see
`runtime-recomp/COPYING-NOTICE.md`.

## Build and runtime components

| Project | Purpose | Licence |
|---|---|---|
| DavidSM64/Diddy-Kong-Racing | Matching source, ELF symbols and structures | See upstream `LICENSE.md` |
| N64Recomp | Static CPU and RSP translation | MIT |
| N64ModernRuntime | libultra-compatible host services | GPL-3.0 |
| RT64 | RDP rendering and presentation | MIT |
| elliotttate/wave-race-64-recomp | Enhanced-water renderer reference, adapted through DKR-R's patch pipeline | MIT |
| GekkoNet | Pinned netplay research dependency; DKR-R's integrated Experimental Rollback uses its project-owned checkpoint/replay runtime, not the retired GekkoNet coordinator | BSD-2-Clause |
| Monocypher | Authenticated online multiplayer datagrams and standard Ed25519 update signatures | BSD-2-Clause or CC0 (DKR-R uses BSD-2-Clause) |
| libdatachannel | Optional WebRTC data channels and WebSocket signaling for five-character Quick Join | MPL-2.0 |
| Mbed TLS | Static TLS/DTLS provider used by Quick Join | Apache-2.0 or GPL-2.0-or-later (DKR-R uses Apache-2.0) |
| libcurl | Linux updater HTTPS transport using the system certificate store | curl licence (MIT/X derivative); deployed system-library notices are included |
| libjuice | ICE/STUN peer-route establishment used by libdatachannel | MPL-2.0 |
| usrsctp | SCTP data-channel transport used by libdatachannel | BSD-3-Clause |
| nlohmann/json | Signaling message encoding used by Quick Join | MIT |
| plog | Logging dependency used internally by libdatachannel | MPL-2.0 |
| SDL2 | Window, audio, input and controllers | Zlib |
| SDL3 | Private headless controller and Steam Deck sensor helper | Zlib |
| SDL_GameControllerDB | Community controller mappings loaded before user mappings | Zlib |
| Dear ImGui | Launcher and in-game settings UI | MIT |
| Native File Dialog Extended | Private desktop open/save/folder dialog helper | Zlib |
| GCC runtime libraries | Statically linked libstdc++/libgcc in the Linux file-picker helper | GPL-3.0 with the GCC Runtime Library Exception; applicable upstream notices are included |
| DirectX Shader Compiler | Windows shader compilation | University of Illinois/NCSA and bundled notices |
| dr_mp3 / dr_wav (mackron/dr_libs) | Decoding a custom track's own MP3/WAV music; vendored in `runtime-recomp/third_party/dr_libs` | Public domain (Unlicense) or MIT-0 |
| Project Nayuki QR Code generator | Encodes temporary Launcher sign-in links on the device | MIT |

Exact dependency commits are recorded in `dependencies.lock.json`. Windows
packages include applicable notices in `ThirdPartyLicenses`. Linux AppImages
include project notices plus the copyright records and common licences for each
deployed system library under `usr/share/doc/dkr-port`.

## QR Code generator

The C sources in `runtime-recomp/third_party/qrcodegen` are from
[Project Nayuki QR Code generator v1.8.0](https://github.com/nayuki/QR-Code-generator/tree/720f62bddb7226106071d4728c292cb1df519ceb/c).

> Copyright (c) Project Nayuki. (MIT License)
>
> Permission is hereby granted, free of charge, to any person obtaining a copy of
> this software and associated documentation files (the "Software"), to deal in
> the Software without restriction, including without limitation the rights to
> use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
> the Software, and to permit persons to whom the Software is furnished to do so,
> subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> The Software is provided "as is", without warranty of any kind, express or
> implied, including but not limited to the warranties of merchantability,
> fitness for a particular purpose and noninfringement. In no event shall the
> authors or copyright holders be liable for any claim, damages or other
> liability, whether in an action of contract, tort or otherwise, arising from,
> out of or in connection with the Software or the use or other dealings in the
> Software.

## Additional runtime notices

The Linux picker includes `licenses/GCC-RUNTIME-COPYRIGHT.txt` and
`licenses/GCC-GPL-3.txt` under that directory. The copyright record includes
the runtime exception and source references. Host desktop dialog/portal services
are not bundled by the helper; they retain their own system licences.

The optional enhanced-water adapter derives renderer code from Wave Race 64
Recomp at commit `9041cc8024f6d2015859f88f5a0307b36cd4e50a` (see the
source patch provenance for the exact source revision). No game assets or ROM
data are included. Its MIT notice is distributed as `WAVE-RACE-WATER-LICENSE.txt`.

The complete GekkoNet licence is distributed as `GEKKONET-LICENSE.txt`.
The complete Monocypher licence is distributed as `MONOCYPHER-LICENSE.txt`.
Quick Join packages also distribute the complete libdatachannel, Mbed TLS,
libjuice, usrsctp, nlohmann/json and plog licence texts. The public PeerJS
rendezvous carries signaling metadata only; DKR-R gameplay, controller input
and synchronized save data remain on the authenticated peer connection.

The controller mapping snapshot is documented in `assets/controllers/README.md`.
Its Zlib licence is distributed as `SDL-GAMECONTROLLERDB-LICENSE.txt`. Locally
created or imported mappings are stored in the user's DKR-R configuration
directory and are never written into the installed database.

## Fonts

Noto Sans Regular supplies missing Latin and Cyrillic launcher/overlay glyphs.
The unmodified unhinted TrueType font is distributed under the SIL Open Font
License 1.1. Its full licence is in
`runtime-recomp/assets/localisation/OFL-NotoSans.txt` and packaged as
`NotoSans-LICENSE.txt`. Source and SHA-256 are recorded beside the font in
`FONT-SOURCE.txt`. Existing project and system fonts retain their supported
glyphs; system fonts are not redistributed.

Racing Banana is the launcher body font supplied by the project owner. It is not
extracted from Diddy Kong Racing. Its supplied source SHA-256 is
`AEADA6E5FF1388D27CC5D29DE9C67B74C0F6D851D6C772EE35376AF4E288C896`.
Public distributors are responsible for confirming redistribution permission.

Jumpman by Neale Davidson / Pixel Sagas is used for headings and the performance
overlay. Its supplied licence is packaged as `Jumpman-LICENSE.txt`; source
SHA-256 is
`36D473DF3E85F93AEECB619EF06432F4F6DCC572773AAB668D09C8AD9A04C334`.

Selawik by Microsoft Corporation (<https://github.com/microsoft/Selawik>,
release 1.01) is the embedded reading face of the MODS / HACKS page. It is an
open-source, metric-compatible stand-in for Segoe UI, licensed under the SIL
Open Font License 1.1, packaged as `Selawik-OFL.txt`. The Regular and Semibold
TTF sources have SHA-256
`E9D98518D8AC2817782A9A382430463A2E0793EA68350B695BB727D9A830EE1C` and
`0A9E9D0549A10F24BEF9B3A29E06FE6E0B5C21E7A784C503B048A307841A7783`.
Segoe UI itself is never bundled: on Windows the launcher reads the copy the
operating system installed, and uses Selawik when it is absent.

## CRT masks

Six optional PNG display masks are included for Modern presentation. They are
not game assets. Provenance, hashes and redistribution notes are in
`assets/filters/README.md` and `packaging/licenses/CRT-FILTERS-NOTICE.md`.

## Legacy mod importer dependencies

The separate legacy importer uses xdelta 3.2.0 (Apache-2.0), pinned at
`ff322e592383227b0d65ddfde7e0e5bbc504dc15`, and liblzma from XZ Utils 5.8.1
(0BSD). Sources and archive hashes are pinned in `runtime-recomp/cmake/LegacyMods.cmake`.
Only the decoding library is used; no external decompression commands or
user-supplied executable code are run. The private worker has resource and
cancellation limits, not a complete OS security sandbox. Compression/ZIP and
hashing reuse the existing miniz and Mbed TLS implementations. Notices are in
`LEGACY-MODS-NOTICE.txt` in both packages. No game or mod assets are bundled.

## Golden Balloon HUD reference

Golden Balloon (<https://github.com/akratch/goldenballoon>), revision
`83a847ccbd3e6334c9cc9c697122d5b3cddb91c1`, informed the one/two-player HUD
grouping, edge-placement and animation regression criteria. Thanks to all
developers and contributors. The explicit mode/element anchor classification,
horizontal-offset rule and draw-only slide behavior are adapted in
`hud_reference_layout.hpp`; Golden Balloon is not a linked runtime dependency.
Its first-party MIT license and the separate provenance of its decomp-derived
`game/` adaptations are documented in `GOLDEN-BALLOON-NOTICE.txt`, included in
both platform packages. Permission was reported by the DKR-R project owner.
No Golden Balloon game assets are redistributed here.

Nintendo, Rare, Diddy Kong Racing and related names and assets belong to their
respective owners. DKR-R includes no game ROM or extracted game assets.
