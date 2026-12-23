# reTTYx Z860 · Pocket UNIX for the Sharp Zaurus SL-C860

[По-русски](README.ru.md) · [Download the CF image](https://github.com/rodinm/zaurus_netbsd/releases/tag/v1.0.0) · [Release notes](docs/RELEASE-W33.md) · [Installation](docs/HARDWARE_BOOT.md) · [User guide](docs/GUIDE.en.md)

**reTTYx Z860 is a pocket desktop for the Sharp Zaurus SL-C860.** This 2003 clamshell has a 400 MHz PXA255, 64 MB of RAM and a 640×480 touchscreen. Keep a couple of shells open, jot down a note with the stylus or pick up a book where you left off. It all works offline.

Built on the NetBSD 10.2 zaurus port, reTTYx boots from a **2 GB or larger CompactFlash card** through Sharp Linux. The original firmware stays in NAND. A small FAT16 partition lets you move files between the Zaurus and a Mac or PC.

**Stable image 1.0** includes Desktop 3.2 and the W33 kernel. The [1.0.1 changes](#rettyfetch) are available on `main`.

| Home | Personal |
|---|---|
| ![Home with five navigation tabs](docs/screenshots/desktop.png) | ![Eight applications including Pen and Books](docs/screenshots/personal.png) |

## What's on the card

- **Desktop** · Switch between a tabbed terminal and a stylus-friendly file manager. Session Manager remembers which apps to reopen after a reboot.
- **Personal** · Sketch on plain, ruled or squared paper, export pages as BMP, or keep typed notes, contacts, a calendar and a to-do list.
- **Books** · Read TXT, FB2 and DRM-free text EPUBs. Bookmark a page or send a passage to Notes.
- **Maps and tools** · Browse offline MBTiles maps, load GPX tracks and try the Lua console in Pocket UNIX.
- **Media** · View photos and play MP3, WAV and tracker music (MOD, XM, S3M and IT).
- **Games** · Play Freedoom, save and resume NES games, or use the stylus in Fallout 1 CE. **Menu** acts as a right click. Supply your own NES ROMs and Fallout data.

## Desktop 3.2 and W33 sleep

- Press **P** to open **Personal**, then **7** for Pen or **8** for Books. **D** and **L** open them directly from the desktop.
- **−** minimizes a window and **×** closes it. Return to an app from **Running**. Open Session Manager with **C → 3** or Power Center with **C → 5**.
- **[Sleep on battery](#sleep-on-the-sl-c860)** · Close the lid for three seconds to suspend. Open it and press **Power** to resume. Leave the SD slot empty and keep CF inserted while asleep.
- In **Terminal**, use **Tab** for shell completion, **Ctrl+T** for a new tab and **Ctrl+N/P** to switch tabs.

## Screenshots

Captured in QEMU. Its separate kernel shows auto sleep as unavailable in Power Center. W33 supports it on the SL-C860.

| Terminal | Running |
|---|---|
| ![Terminal](docs/screenshots/terminal.png) | ![Running](docs/screenshots/running.png) |

| Files | Books |
|---|---|
| ![Files](docs/screenshots/files.png) | ![Books](docs/screenshots/books.png) |

| Session Manager | Power Center |
|---|---|
| ![Session Manager](docs/screenshots/session-manager.png) | ![Power Center](docs/screenshots/power-center.png) |

| Games | Settings |
|---|---|
| ![Games](docs/screenshots/games.png) | ![Settings](docs/screenshots/settings.png) |

**What can I play?** The public image includes Freedoom: Phase 1. The NES entry `retro_zaurus.nes` is a diagnostic ROM. A solid orange screen is possible, and there is no gameplay. Press **Q** to return to the catalog. Copy your own `.nes` files to `inbox/` on the FAT partition and reboot.

[Earlier NES photo on the SL-C860](docs/screenshots/nes.jpg) · [Doom](docs/screenshots/doom.png) · [Fallout 1](docs/screenshots/fallout.png). These examples use separately supplied game data.

## rettyfetch

**1.0.1 preview** · Run `rettyfetch` in Terminal for a hardware summary, memory usage including cache, battery level and uptime. Use `NO_COLOR=1 rettyfetch` for plain text. The new kernels also omit the build account, host, directory and timestamp from `uname -a`.

![rettyfetch running in QEMU on the emulated SL-C3000](docs/screenshots/rettyfetch.png)

This screenshot shows QEMU. On the SL-C860 the utility identifies the PXA255 and ATI Imageon W100.

## Sleep on the SL-C860

On my SL-C860 with a 900 mAh battery, the gauge barely moves overnight. With W33 I can close the lid and come back to the same terminal session and folder in Files. The shutdown timer during sleep is off by default. Low-battery protection stays active.

The earlier W32 test completed all 52 steps with **8 hours of accumulated sleep** and periodic wake-ups. The raw battery reading went from 215 to 213. Those are ADC counts. The test did not measure a percentage or a current. [Power settings and test notes](docs/POWER.md)

## Technical details

- **Kernel & Hardware (`ZAURUS_C860`):**
  - Safe booting from Sharp Linux 2.4 via patched `zbsdmod.o` + `zboot` (no NAND reflashing).
  - `w100lcd` driver (640×480 16-bit + hardware 320×240 `W100IO_QVGA` mode) and kernel panic
    output rendered over X (`DDB_ONPANIC`).
  - `zkbd` C860 matrix, Fn+1/Fn+2 volume, Fn+3/Fn+4 brightness, power button (short press
    suspends on battery with W33, 1 s hold powers off via `powerd`), and hinge sensors (`hw.zkbd.position`
    for tablet mode and lid-close screen off).
  - `zapm` battery ADC (MAX1111), A/C charging control with temperature/voltage checks,
    critical-battery auto-shutdown, and `zaurus_c860_poweroff()` via the Sharp boot loader.
  - `zaudio` (WM8731) 44.1 kHz audio with `pxa2x0_dmac_abort_xfer` fix.
- **Desktop** · `pda_home` runs on X11/wsfb and ctwm. Terminal uses tmux and ksh. The `pda_idle` daemon controls the backlight and sleep policy.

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

## Status

Hardware results come from one SL-C860. The emulator uses a separate kernel for the SL-C3000.

| | On a real SL-C860 | In QEMU |
|---|---|---|
| Boot from the Sharp firmware (zboot, `.ipk` packages) | works, ~26 s from kernel to desktop | — (QEMU boots the kernel directly) |
| Keyboard, stylus, Fn volume/brightness, power button (short press) | works | works |
| Doom | works, ~38 fps in `-timedemo` | works |
| NES (InfoNES) | works, full speed (50/60 fps) | works |
| Fallout 1 | runs, slow (swaps with 64 MB) | works |
| Music player, settings, battery/charging status | Audio and charge indicator verified | works |
| Power off (through the Sharp boot loader), tablet mode | written, not yet checked on the device | works (simulated) |
| W33 suspend to RAM | Tested on an SL-C860 with an upgraded CF | [Separate STR kernel](docs/STR.md) |
| A hang in Settings while changing the hour quickly | seen once on the device, cause unknown | not reproduced |

Plans and the full log of decisions are in [docs/ROADMAP.md](docs/ROADMAP.md).

## Getting the image

Release v1.0.0 includes `reTTYx-Z860-1.0.0.img.xz`, the C860 kernel and the
sources. Write the image to a CF card of 2 GB or more (it grows to
the whole card on first boot):

```bash
xz -dc reTTYx-Z860-1.0.0.img.xz | sudo dd of=/dev/rdiskN bs=1m
```

Check `diskutil list` for the right `N` first: `dd` overwrites the whole disk.

### Booting from Stock Sharp Linux
1. **Without a terminal (recommended):** in Sharp Settings → Add/Remove Software, install
   `netbsd-boot_1.1_arm.ipk` from `Documents/Install_Files` on the CF card, then tap the
   **reTTYx Z860** icon (**NetBSD** on older builds) in Applications (or install `netbsd-autoboot_1.1_arm.ipk` to boot
   NetBSD automatically whenever the card is inserted).
2. **From the Sharp terminal:**
   ```bash
   su
   cd /mnt/cf
   sh ./go.sh
   ```

On the **first boot**, NetBSD expands to the full CF card and powers off; power on again
to enable the FFS WAPBL journal. Full details and checklist: [docs/HARDWARE_BOOT.md](docs/HARDWARE_BOOT.md).
User guide: [docs/GUIDE.en.md](docs/GUIDE.en.md).

Your own game data goes into `inbox/` on the card's FAT partition, readable on any
computer: `doom1.wad`, `*.nes`, Fallout's `master.dat`, `critter.dat` and `data/` in
`inbox/fallout1/`. NetBSD picks them up at the next boot.

## Adding games and music

The public image uses UTC and includes no commercial game data. You can add your files in two ways.

1. **Without rebuilding (via the card's FAT partition `ZAURUS`):**
   Mount the CF card on any computer and copy your files to the FAT partition:
   - **Doom:** put `doom1.wad` (or another IWAD) into `inbox/` — NetBSD moves it to
     `/games/doom/` on the next boot.
   - **NES:** put `*.nes` ROMs into `inbox/` — they are moved to `/games/roms/`.
   - **Fallout 1:** put `master.dat`, `critter.dat` and `data/` into `inbox/fallout1/`
     — NetBSD copies them to `/games/fallout1/` and applies the Zaurus configs
     (`FALLOUT.CFG`, `F1_RES.INI`).
   - **Music:** put `.mp3` or `.wav` files into `music/` on the FAT partition; the
     Media card (4) plays them directly from there.
   - **Saved games:** if migrating from another card, put `saves.tgz` into `inbox/`.
   - **Time zone & preferences:** open the **Settings** card (5) on the desktop to set
     your time zone, clock, brightness and idle timeouts.

2. **By building a custom home image (`make` instead of `make public`):**
   Place your files in `gamedata/` (`gamedata/doom/doom1.wad`, `gamedata/nes/*.nes`
   or `*.zip`, `gamedata/fallout1/{master.dat,critter.dat,data/}`) and run `make`.
   This builds `images/zaurus_cf.img` with all your game data preinstalled.

## Building

For the published image, start from the [v1.0.0 source tree](https://github.com/rodinm/zaurus_netbsd/tree/v1.0.0).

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
| Game data | from `gamedata/` (never committed): NES ROMs, Fallout, `doom1.wad` | Freedoom and an NES test ROM |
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

I built the desktop around X11, wsfb and ctwm. Most of the UI is written in C using Xlib. I used Claude Code and OpenAI Codex to help write code and tests and to work through kernel logs.

I ran boot, desktop and application tests in QEMU on a MacBook. QEMU's `spitz` machine emulates an SL-C3000 with a different CPU, display and keyboard. I tested charging, audio, the W100 and suspend on my SL-C860. Without a serial cable, that meant a lot of trips between the two machines with a CF card.

The [kernel patches](patches/README.md) are maintained here as part of reTTYx. If you try a fresh card on another SL-C860, please report how the first boot goes and include the exact model of any working SD card.

## Licence

BSD 2-Clause for this project's own files ([LICENSE](LICENSE)). The image also holds
software under other licences (GPL 2 for Doom, LGPL for SDL 1.2, Apache 2.0 for
the NES cores, a non-commercial licence for Fallout CE): see
[THIRD_PARTY.md](THIRD_PARTY.md). No commercial game data is included. Sharp,
Zaurus, Doom and Fallout are trademarks of their owners; this project is not
affiliated with them.
