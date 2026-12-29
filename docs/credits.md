# Credits and distribution

[Home](../README.md) · [Build the player](build.md) · [Release downloads](https://github.com/carbiecarbie/psiimodern/releases/tag/v1.1.1)

PSIIModern is an independent fan project. Phantasy Star II and its original artwork, story, music and other game material belong to SEGA and the respective rights holders. The project is unaffiliated with SEGA. No cartridge image or emulator firmware is included.

## Source and game text

The PSIIModern code is available under [GPL-3.0-or-later](../LICENSE). The programmable sound generator adapts work from [PSModern](https://github.com/carbiecarbie/psmodern). The [source bundle](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Source.zip) includes the player, editable launcher artwork, build scripts, tests and the pinned FM sound library. The Android beta has [its own bundle](https://github.com/carbiecarbie/psiimodern/releases/download/v1.2.0-beta.1/PSIIModern-1.2.0-beta.1-Source.zip).

The original English text comes from your US/Europe cartridge. The TecToy option reads your own Brazilian cartridge. The separate [Brazilian Portuguese edition](../translations/PSIIModern-pt-BR-2.psiitext) is a fan translation from Japanese prepared for PSIIModern. Two independent AI-assisted drafts were compared against the Japanese script before editing and fitting the text to the original windows. Abbreviations in narrow menus were checked separately. This edition is independent of TecToy’s translation. The code licence does not grant rights to the original game or its story.

## Windows libraries

| Component | Version in 1.1.1 | Credit and terms |
| --- | --- | --- |
| [Nuked-OPN2](https://github.com/nukeykt/Nuked-OPN2/tree/335747d78cb0abbc3b55b004e62dad9763140115) | `335747d78cb0abbc3b55b004e62dad9763140115` | FM sound emulation by Alexey Khokholov. LGPL-2.1-or-later. Statically linked. |
| [SDL2](https://github.com/libsdl-org/SDL/tree/release-2.32.10) | 2.32.10-1 | Sam Lantinga and contributors. zlib licence. |
| [GCC runtime](https://gcc.gnu.org/) | 16.2.0-3 | libgcc and libstdc++. GPL-3.0-or-later with GCC Runtime Library Exception 3.1. |
| [MinGW-w64](https://www.mingw-w64.org/) | 14.0.0.r353.g6df76fa52-4 | C runtime. ZPL 2.1 and individual notices. |
| [winpthreads](https://www.mingw-w64.org/) | 14.0.0.r353.g6df76fa52-2 | MIT and BSD-3-Clause-Clear. |

The Windows ZIP contains the library notices and licence texts in `licenses`. To replace the FM library, see [Link your own version of Nuked-OPN2](build.md#link-your-own-version-of-nuked-opn2). You may modify the library and reverse engineer the combined work to debug those modifications. The version in development also steps the chip with [a faster arrangement of this library](../src/console/fm_fast.cpp). Neither release named here contains it.

The matching [MSYS2 GCC source package](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/mingw-w64-gcc-16.2.0-3.src.tar.zst) includes the upstream source, local patches and `PKGBUILD` used for the two GCC DLLs. The [original package](https://repo.msys2.org/mingw/sources/mingw-w64-gcc-16.2.0-3.src.tar.zst) and its [detached signature](https://repo.msys2.org/mingw/sources/mingw-w64-gcc-16.2.0-3.src.tar.zst.sig) come from MSYS2. The recipe builds the UCRT64 variant with the dependencies listed in `.SRCINFO`. You don’t have to rebuild GCC to build the game.

## Android libraries

| Component | Version | Credit and terms |
| --- | --- | --- |
| [Nuked-OPN2](https://github.com/nukeykt/Nuked-OPN2/tree/335747d78cb0abbc3b55b004e62dad9763140115) | `335747d78cb0abbc3b55b004e62dad9763140115` | FM sound emulation by Alexey Khokholov. LGPL-2.1-or-later. Statically linked. |
| [SDL2](https://github.com/libsdl-org/SDL/tree/release-2.32.10) | 2.32.10 | Sam Lantinga and contributors, with its Java classes. zlib licence. |
| [LLVM runtime](https://developer.android.com/ndk) | Android NDK 28.2.13676358 | libc++ and the compiler's support code. Apache-2.0 with LLVM Exceptions, and the other notices of that toolchain. |

The package carries [the notices](../android/notices/NOTICES.txt) and all licence texts under `assets`. An APK is a ZIP file, so any archive program can open them. You can [replace the FM library](build.md#with-your-own-nuked-opn2) here too.

## Artwork and type

The launcher scenery, lettering and icons are drawn by the [artwork source](../artwork/draw.js). Font files are from Fontsource’s Latin subsets, distributed under the SIL Open Font License 1.1.

| Typeface | Fontsource version | Weight | Licence |
| --- | --- | ---: | --- |
| Jersey 20 | 5.3.1 | 400 | [Soft Type Project](../artwork/fonts/jersey-20-LICENSE.txt) |
| Cinzel Decorative | 5.3.1 | 900 | [Natanael Gama](../artwork/fonts/cinzel-decorative-LICENSE.txt) |
| Cinzel | 5.3.1 | 700 | [Cinzel Project](../artwork/fonts/cinzel-LICENSE.txt) |
| IBM Plex Mono | 5.3.2 | 500 | [IBM](../artwork/fonts/ibm-plex-mono-LICENSE.txt) |

## Testing the game

The reference checks use [Moira](https://github.com/dirkwhoffmann/Moira), [RZ80](https://github.com/rejunity/z80-from-schematics), [Nuked-MD](https://github.com/nukeykt/Nuked-MD), [BlastEm](https://www.retrodev.com/blastem/) and processor tests from [SingleStepTests](https://github.com/SingleStepTests). The project also compared output with [BizHawk](https://github.com/TASEmulators/BizHawk) and [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX). These are separate development tools. The game does not ship them on Windows or Android.
