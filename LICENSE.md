# Licenses

Copyright (C) 2026 Giona Vinti (Fravarti Tools), for the parts added to the ER-301. The other parts belong to their authors, listed below.

**Simurgh301 (Fravarti Tools)** is free software, released under the **GNU GPL, version 2 or (at your option) any later version**, with no
warranty of any kind. You may use, copy, modify and redistribute it, in return for donations too, as long as you keep the same license and
include the source code. The GPL comes from **Ableton Link**, which is part of the program. The full texts are in the `licenses` folder.

**Source code.** The complete source of Simurgh301, with the scripts to build it, is in `source/Simurgh301-source.tar.gz` (see `BUILDING.md`
inside). If you redistribute this folder, keep it there.

## Inside the program

| Part | License | Text |
|---|---|---|
| ER-301, copyright 2021 Brian Clarkson, in the Stolmine fork | MIT | `ER-301.txt` |
| Ableton Link 4.1.1, copyright Ableton AG | GPL 2 or later | `Ableton-Link.txt`, `GPL-2.txt` |
| Asio, copyright Christopher Kohlhoff | Boost 1.0 | `Asio-Boost.txt` |
| Lua 5.4 | MIT | `Lua.txt` |
| miniz | public domain | `miniz.txt` |
| LodePNG | zlib | `LodePNG.txt` |
| Estrai Scala, the engine of FIND SCALE, by Giona Vinti | GPL 2 or later, as Simurgh301 | |
| SCNet, the network of STEMS, by W. Tong and others, with the weights published by its authors (`stems/scnet.stem`) | MIT | `SCNet.txt` |
| SDL_FontCache | MIT | `SDL_FontCache.txt` |
| NEON math functions by Julien Pommier | zlib | `NEON-math-Pommier.txt` |
| roethlin.lua, hump (class, timer), semver.lua | MIT | `roethlin.txt`, `hump-class-timer.txt`, `semver.txt` |
| FreeSans typeface (GNU FreeFont) | GPL 3 or later, with font exception | `FreeSans.txt`, `GPL-3.txt` |

## Separate libraries (in `pack.bin`, folder `lib`)

| Library | Version and origin | License | Text |
|---|---|---|---|
| SDL | 2.30.0, github.com/libsdl-org/SDL | zlib | `SDL2.txt` |
| SDL_ttf | 2.22.0, github.com/libsdl-org/SDL_ttf | zlib | `SDL2_ttf.txt` |
| FreeType | 2.13.3, github.com/freetype/freetype | FTL or GPL 2 | `FreeType.txt` |
| alsa-lib | 1.2.11, github.com/alsa-project/alsa-lib | LGPL 2.1 or later | `alsa-lib-LGPL.txt` |
| FFTW (single precision) | 3.3.10, Ubuntu package `fftw3` 3.3.10-1ubuntu3 | GPL 2 or later | `FFTW.txt` |
| glibc | 2.39, Ubuntu package `glibc` 2.39-0ubuntu8 | LGPL 2.1 or later | `glibc.txt`, `LGPL-2.1.txt` |
| libstdc++, libgcc | Ubuntu package `gcc-14` 14-20240412-0ubuntu1 | GPL 3 with GCC Runtime Library Exception | `libstdc++-libgcc.txt`, `GPL-3.txt` |

`stems/simurgh-stems` is a separate program, started only for STEMS. Its source is in the folder `stems` of the source archive; glibc, libstdc++ and libgcc, listed above, are linked into it.

None of these libraries has been modified. SDL, SDL_ttf, FreeType and alsa-lib are built by `build_libs.sh`; the others come from
Ubuntu 24.04. The sources of alsa-lib, FFTW and glibc are in `Simurgh301-library-sources.zip`, distributed next to Simurgh301; those of gcc are at
https://launchpad.net/ubuntu/+source/gcc-14/14-20240412-0ubuntu1 . They are kept as separate files so that you can replace them with your
own versions.

Portions of this software are copyright 2024 The FreeType Project (www.freetype.org). All rights reserved.

## Artwork

The Simurgh301 mecha artwork (the `art` folder, `docs/images/banner.jpg`, `docs/images/mecha.jpg` and the pictures made from it) is (C) 2026 Giona Vinti (Fravarti Tools), under the
Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International license: https://creativecommons.org/licenses/by-nc-sa/4.0/
These are separate files, which the program shows if it finds them and works without: they are not part of the program, and the GPL does not cover them.
The lettering uses Saira Condensed, Dela Gothic One, Lalezar and Noto Sans CJK JP, all under the SIL Open Font License 1.1. The font files are not included here.

## Trademarks

Ableton and Link are trademarks of Ableton AG; Claude of Anthropic; Akai, Akai Professional and MPC of inMusic; the ER-301 is a module by Orthogonal Devices.
Simurgh301 is not affiliated with, approved or endorsed by any of them. It contains no Akai software.
