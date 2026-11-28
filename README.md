# zaurus_os — NetBSD 10.2 for the Sharp Zaurus SL-C860

[Русская версия](README.ru.md)

A CompactFlash card image that turns the **Sharp Zaurus SL-C860** (2002/2003: Intel
PXA255 at 400 MHz, 64 MB RAM, 640×480 VGA screen on an ATI Imageon W100) into a small
NetBSD 10.2 handheld. It boots from the stock Sharp firmware, with no reflashing,
and brings up its own touch-friendly desktop with games, a file manager, a terminal
and a music player.

- NetBSD 10.2 (earmv5), kernel built from source with patches for the C860's
  keyboard, power button, battery/charging, screen modes, tablet hinge, and sound
- X11 desktop `pda_home`: six cards, works with keyboard and stylus, and switches
  to a 2×3 portrait layout in tablet mode
- Games: Doom (`doomgeneric`; Freedoom in the public image), NES (`InfoNES` +
  `nes-accurate` fallback), Fallout 1 (`Fallout CE`; you supply the game data)
- Streaming MP3/WAV player, Settings, battery/charging monitor, per-boot logs on FAT
- System updates (`inbox/update/`) and game import (`inbox/`) without rewriting the card
- Built on macOS from NetBSD release sources, verified in QEMU (`-M spitz`)

## What's Implemented

- **Kernel & Hardware (`ZAURUS_C860`):**
  - Safe booting from Sharp Linux 2.4 via patched `zbsdmod.o` + `zboot` (no NAND reflashing).
  - `w100lcd` driver (640×480 16-bit + hardware 320×240 `W100IO_QVGA` mode) and kernel panic
    output rendered over X (`DDB_ONPANIC`).
  - `zkbd` C860 matrix, Fn+1/Fn+2 volume, Fn+3/Fn+4 brightness, power button (short press
    toggles screen, 1 s hold powers off via `powerd`), and hinge sensors (`hw.zkbd.position`
    for tablet mode and lid-close screen off).
  - `zapm` battery ADC (MAX1111), A/C charging control with temperature/voltage checks,
    critical-battery auto-shutdown, and `zaurus_c860_poweroff()` via the Sharp boot loader.
  - `zaudio` (WM8731) 44.1 kHz audio with `pxa2x0_dmac_abort_xfer` fix.
- **Desktop, Apps & Power Saving:**
  - `pda_home` (X11/wsfb + `ctwm`) with 6 cards: Games (`pda_games` with `.game` descriptors,
    favourites and recent list), Music (`pda_player` streaming MP3/WAV), Terminal, Files
    (`nnn` 4.9), Settings (`pda_settings` for clock, time zone, brightness, idle timeouts),
    and Status (battery, charging, volume, brightness).
  - `pda_idle` daemon for backlight dimming/off and idle auto-shutdown.
- **Games & Graphics Performance:**
  - Direct W100 framebuffer output for SDL 1.2 and SDL 2 (`SDL_zaurusfb.c`), writing only
    changed 32-bit words.
  - **NES:** `InfoNES` with direct W100 line-diff output, `/dev/audio` pacing, PAL 50 Hz
    support, mapper 90 fix, and save states; automatic fallback to `nes-accurate` for
    unsupported mappers.
  - **Doom:** `doomgeneric` at native 320×200 with direct W100 output (`DOOM_SCALE=full`)
    and 8-channel DMX sound effects.
  - **Fallout 1 (`Fallout CE`):** unlocked `.dat` byte reads (84 s → 14 s CPU), MVE
    `getOffset()` fix, integer audio mixer, 16-bit surface blitter with 32×8 cycle-colour
    tiles and time-based fades, plus stylus touch mode (`Menu` = right click).
- **Storage, Fast Boot & Updates:**
  - Dual-partition CF layout: 64 MB FAT16 (`ZAURUS`) + NetBSD FFSv2 with WAPBL journaling,
    first-boot auto-resize to the full card, and 128 MB `/swap`.
  - Fast boot (~26 s from kernel to desktop on C860): trimmed `rc.d` (30 scripts + stubs),
    `pdalogin`, `xkbcomp_cache`, and `libGLst.so` stub.
  - Per-boot diagnostics on FAT (`logs/NNNN-date/`), atomic updates via `inbox/update/`
    (with 5 backups and `inbox/rollback`), and game/save import via `inbox/`.

## Screenshots

| Desktop (`pda_home`) | Game Catalog (`pda_games`) |
|---|---|
| ![Desktop](docs/screenshots/desktop.png) | ![Game Catalog](docs/screenshots/games.png) |
| **NES (`InfoNES`) on SL-C860** | **Doom (`doomgeneric`)** |
| ![NES on SL-C860](docs/screenshots/nes.jpg) | ![Doom](docs/screenshots/doom.png) |
| **Fallout 1 (`Fallout CE`)** | |
| ![Fallout 1](docs/screenshots/fallout.png) | |

## Status

A hobby project. It runs on the author's own C860 and is used there. Many parts were
first written and tested in QEMU, which emulates a different Zaurus (SL-C3000:
PXA270, other screen and keyboard).

| | On a real SL-C860 | In QEMU |
|---|---|---|
| Boot from the Sharp firmware (zboot, `.ipk` packages) | works, ~26 s from kernel to desktop | — (QEMU boots the kernel directly) |
| Keyboard, stylus, Fn volume/brightness, power button (short press) | works | works |
| Doom | works, ~38 fps in `-timedemo` | works |
| NES (InfoNES) | works, full speed (50/60 fps) | works |
| Fallout 1 | runs, slow (swaps with 64 MB) | works |
| Music player, settings, battery/charging status | written, not yet checked on the device | works |
| Power off (through the Sharp boot loader), tablet mode | written, not yet checked on the device | works (simulated) |
| Suspend/resume | **no**: a PXA255 sleep that wakes up does not exist yet | — |
| A hang in Settings while changing the hour quickly | seen once on the device, cause unknown | not reproduced |

Plans and the full log of decisions are in [docs/ROADMAP.md](docs/ROADMAP.md).

## Getting the image

Releases carry `zaurus_cf_public-<version>.img.xz`, the C860 kernel and the
sources. Write the image to a CF card of 2 GB or more (it grows to
the whole card on first boot):

```bash
xz -dc zaurus_cf_public-<version>.img.xz | sudo dd of=/dev/rdiskN bs=1m
```

Check `diskutil list` for the right `N` first: `dd` overwrites the whole disk.

### Booting from Stock Sharp Linux
1. **Without a terminal (recommended):** in Sharp Settings → Add/Remove Software, install
   `netbsd-boot_1.1_arm.ipk` from `Documents/Install_Files` on the CF card, then tap the
   **NetBSD** icon in Applications (or install `netbsd-autoboot_1.1_arm.ipk` to boot
   NetBSD automatically whenever the card is inserted).
2. **From the Sharp terminal:**
   ```bash
   su
   cd /mnt/cf
   insmod -f zbsdmod.o
   ./zboot
   ```
   *(If `/mnt/cf` is mounted `noexec`, copy `zboot` and `zbsdmod.o` to `/tmp` and run from there.)*

On the **first boot**, NetBSD expands to the full CF card and powers off; power on again
to enable the FFS WAPBL journal. Full details and checklist: [docs/HARDWARE_BOOT.md](docs/HARDWARE_BOOT.md).
User guide: [docs/GUIDE.en.md](docs/GUIDE.en.md).

Your own game data goes into `inbox/` on the card's FAT partition, readable on any
computer: `doom1.wad`, `*.nes`, Fallout's `master.dat`, `critter.dat` and `data/` in
`inbox/fallout1/`. NetBSD picks them up at the next boot.

## Turning the public image into a full setup

The public image ships without commercial game data and defaults to UTC, using
Freedoom for Doom and a single test ROM for NES. You can turn it into a full
setup in two ways:

1. **Without rebuilding (via the card's FAT partition `ZAURUS`):**
   Mount the CF card on any computer and copy your files to the FAT partition:
   - **Doom:** put `doom1.wad` (or another IWAD) into `inbox/` — NetBSD moves it to
     `/games/doom/` on the next boot.
   - **NES:** put `*.nes` ROMs into `inbox/` — they are moved to `/games/roms/`.
   - **Fallout 1:** put `master.dat`, `critter.dat` and `data/` into `inbox/fallout1/`
     — NetBSD copies them to `/games/fallout1/` and applies the Zaurus configs
     (`FALLOUT.CFG`, `F1_RES.INI`).
   - **Music:** put `.mp3` or `.wav` files into `music/` on the FAT partition; the
     Music card (4) plays them directly from there.
   - **Saved games:** if migrating from another card, put `saves.tgz` into `inbox/`.
   - **Time zone & preferences:** open the **Settings** card (5) on the desktop to set
     your time zone, clock, brightness and idle timeouts.

2. **By building a custom home image (`make` instead of `make public`):**
   Place your files in `gamedata/` (`gamedata/doom/doom1.wad`, `gamedata/nes/*.nes`
   or `*.zip`, `gamedata/fallout1/{master.dat,critter.dat,data/}`) and run `make`.
   This builds `images/zaurus_cf.img` with all your game data preinstalled.

## Building

Needs macOS with the Xcode Command Line Tools, a few Homebrew packages for QEMU, and
a **case-sensitive volume** outside iCloud (NetBSD's sources do not build on a
default macOS volume):

```bash
brew install ninja pkg-config pixman glib
```

```bash
hdiutil create -size 40g -type SPARSEBUNDLE -fs "Case-sensitive APFS" -volname zaurus ~/zaurus.sparsebundle
```

```bash
hdiutil attach ~/zaurus.sparsebundle
```

Clone the project onto `/Volumes/zaurus`, then:

```bash
make public
```

```bash
make test PROFILE=public
```

```bash
make run PROFILE=public
```

`make public` downloads QEMU 8.2.2 and the NetBSD 10.2 sets and sources, then builds
the toolchain, the sysroot, the kernels and `images/zaurus_cf_public.img`. The first
run takes about an hour; later runs take minutes, because each step skips work that
is already done.

There are two builds of the same system:

| | `make` / `make image` | `make public` |
|---|---|---|
| Image | `images/zaurus_cf.img` | `images/zaurus_cf_public.img` |
| Game data | from `gamedata/` (never committed): NES ROMs, Fallout, `doom1.wad` | none; Freedoom for Doom |
| Time zone | Europe/Moscow | UTC |
| Root file system | `build/rootfs` (kept between builds) | `build/public/rootfs` (made from scratch) |

`make release` builds the public image and puts the release files into
`build/release/<date>/`: the compressed image, the kernel, the sources and
`SHA256SUMS`. It first checks that the public build holds none of the files in
`gamedata/`. `make export` copies the tracked files into a separate public git
repository (`build/public-repo`), without the history of this one.

## Layout

```
apps/          our programs: pda_home, game catalog, settings, NES front ends, player, Doom back end
config/        kernel configs ZAURUS_C860 (device) and ZAURUS_QEMU (qemu -M spitz)
docs/          user guide, hardware boot, roadmap, power notes, FAT README
patches/       changes to NetBSD, QEMU, SDL, InfoNES and Fallout CE (applied by the build)
scripts/       build steps (00–07), cross compilers, diagnostics
tests/         QEMU tests: image checks, serial boot, desktop by screenshots
third_party/   upstream code fetched by the build (not in git)
gamedata/      your own game data for the home build (not in git)
```

## How it was made

This project was written together with Claude (Anthropic's AI model) in Claude
Code: the commits say so (`Co-Authored-By`), and `CLAUDE.md` holds the notes the
model works from. The owner of the device tested every build on the real Zaurus.
NetBSD's commit guidelines do not accept code generated this way without prior
approval, so the patches in `patches/` are offered here as they are, not as
contributions to NetBSD. The bugs they fix are described in `patches/README.md`.

## Licence

BSD 2-Clause for this project's own files ([LICENSE](LICENSE)). The image also holds
software under other licences (GPL 2 for Doom, LGPL for SDL 1.2, Apache 2.0 for
the NES cores, a non-commercial licence for Fallout CE): see
[THIRD_PARTY.md](THIRD_PARTY.md). No commercial game data is included. Sharp,
Zaurus, Doom and Fallout are trademarks of their owners; this project is not
affiliated with them.
