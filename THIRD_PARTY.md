# Third-party software

The original reTTYx Z860 code (scripts, `apps/`, tests, documents) is under the BSD 2-Clause
licence in `LICENSE`, unless a file says otherwise. The card image also holds
software from other projects. Each keeps its own licence, listed below. The image
has the licence texts in `/usr/share/doc/zaurus_os/` and next to the programs. The
release sources (`reTTYx-Z860-<version>-sources.tar.gz`) hold the source of every
component built from patched code.

## In the card image

| Component | Version | Licence | Where in the image | Source |
|---|---|---|---|---|
| libxmp-lite | 4.6.2 | MIT | pda_player, libxmp-LICENSE | https://github.com/libxmp/libxmp/releases/tag/libxmp-4.6.2 |
| stb_image | 2.34 | public domain option | pda_media and pda_library | https://github.com/nothings/stb (apps/player/stb_image.h) |
| NetBSD (kernel, base system, X11) | 10.2 | BSD-style; some GPL/LGPL programs in the base system | everywhere | NetBSD 10.2 source sets: https://cdn.netbsd.org/pub/NetBSD/NetBSD-10.2/source/sets/ ; our kernel patches: `patches/*.patch` |
| zboot, zbsdmod | NetBSD 10.2 | BSD | FAT: `zboot`, `zbsdmod.o` | NetBSD sources (`sys/arch/zaurus/stand`), `patches/kernel-zbsdmod-safe-kernel-copy.patch` |
| SDL | 1.2.15 | LGPL 2.1 | `/usr/pkg/lib/libSDL*` | https://www.libsdl.org/release/SDL-1.2.15.tar.gz + `patches/sdl/` |
| SDL2 | 2.30.9 | zlib | `/usr/pkg/lib/libSDL2*` | https://www.libsdl.org/release/SDL2-2.30.9.tar.gz + `patches/sdl/` |
| doomgeneric (Chocolate Doom engine) | e257a09 | GPL 2 | `/games/doom/doomgeneric` | https://github.com/ozkl/doomgeneric + `apps/doom/` |
| Freedoom: Phase 1 (public image only) | 0.13.0 | BSD 3-Clause | `/games/doom/freedoom1.wad` | https://freedoom.github.io |
| InfoNES | fe3295c | Apache 2.0 | `/games/nes/nes` | https://github.com/jay-kumogata/InfoNES + `patches/infones/`, `apps/nes/` |
| PeakRacing/nes | 1.0.0 | Apache 2.0 | `/games/nes/nes-accurate` | https://github.com/PeakRacing/nes + `apps/nes/zaurus_port.c` |
| Fallout Community Edition | 0609bcf | Sustainable Use License 1.0: free, non-commercial distribution only | `/usr/pkg/bin/fallout1-ce` | https://github.com/alexbatalov/fallout1-ce + `patches/fallout1/` |
| adecode, fpattern (for Fallout CE) | e4a8b0f, 8523173 | MIT | linked into `fallout1-ce` | https://github.com/alexbatalov/adecode , https://github.com/alexbatalov/fpattern |
| nnn | 4.9 | BSD 2-Clause | `/usr/pkg/bin/nnn` | https://github.com/jarun/nnn |
| minimp3 | (in `apps/player/`) | CC0 | linked into `pda_player` | https://github.com/lieff/minimp3 |
| vt220iso8x16 font | NetBSD 10.2 | BSD 4-Clause (Hellmuth Michaelis and Joerg Wunsch) | linked into the `pda_*` programs | `apps/pda/font_8x16.h` |

The binaries built from the Fallout CE engine are modified (`patches/fallout1/`),
as its licence asks to state. They are given away free of charge and for
non-commercial use only.

"This product includes software developed by Hellmuth Michaelis and Joerg Wunsch"
(the vt220iso8x16 font).

## Not in the image

- **Game data.** Doom (`doom1.wad`), Fallout and NES games are copyrighted by their
  owners. They are not part of this project or of its public image. Put your own
  copies into `inbox/` on the card's FAT partition (see `docs/GUIDE.md`). The home
  build takes them from `gamedata/`, which is never committed.
- **QEMU** 8.2.2 (GPL 2) is used only for testing. Its patches in `patches/qemu/`
  are under GPL 2 like QEMU itself.
- **The NetBSD toolchain** (`build/tools`) is built from the NetBSD sources and used
  only on the build machine.

## World.mbtiles

Derived from [Natural Earth](https://www.naturalearthdata.com/about/terms-of-use/)
public domain country polygons, 1:110m, version 5.1.2. Boundaries are
for overview only. To rebuild with Python and Pillow, download
[the source GeoJSON](https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_110m_admin_0_countries.geojson)
as world.json (SHA-256 6866c877d39cba9c357620878839b336d569f8c662d3cfab4cb1dbe2d39c977f).
Run `python3 scripts/prepare_maps.py world.json World.mbtiles --world`
with a new output path. The bundled atlas covers zoom levels 1–4.

## libvterm 0.3.3

[libvterm](https://www.leonerd.org.uk/code/libvterm/) is linked into rettyx-term.

The MIT License

Copyright (c) 2008 Paul Evans <leonerd@leonerd.org.uk>

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
