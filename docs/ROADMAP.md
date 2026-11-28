# zaurus_os Roadmap

Goal: a 2 GB CF card image for the Sharp Zaurus SL-C860 with NES games and ports of
classic PC games, tested in QEMU (`-M spitz`) and via a checklist on real hardware.

## Development Plan (2026-11-02)
Status: all core parts exist (~34 s boot, desktop and tablet mode, NES, Doom, Fallout,
charging, `inbox` updates), though several recent changes are still awaiting C860
hardware verification. Ordered by utility on the device and what unblocks the next steps.

1. **Full C860 hardware check** (top priority). Accumulated updates on the card
   (Fallout palette/tiles, tablet mode, MK2, battery, SD, time, X, power-off) — one
   checklist session: `date`, charging (`battery.txt`), SD in `/sd`, MK2 fight, Fallout
   (log and profile), hinge folding (`hingetest`), power-button shutdown & power-on,
   boot time. Fix any issues from the logs.
   On 2026-11-02: verified boot, MK2, and Fallout (`run-20261102b`); remaining: `date`,
   charging, SD, and hinge folding. PXA255 sleep-based power-off (2026-11-02) failed to
   wake on 2026-11-03 — switched to Sharp boot loader power-off, needs verification.
2. **Power**: Sharp boot loader power-off (2026-11-03, see `docs/POWER.md`) — verify
   on C860 (idle and button; wake via power button); then critical-battery shutdown;
   PXA255 200/300 MHz idle/eco frequency scaling; later — true suspend-to-RAM (W100,
   audio, CF resume).
3. **Fallout playability**. On the C860 with palette redraw (`build/device_logs/run-20261102`):
   screen output in game dropped from ~60M to 0.1–1.3M pixels per 10 s, CPU idles
   50–70%, main thread ~0.2 s CPU/s instead of ~0.8. Current profile: W100 output
   (`write_rect`) 20%, palette change scan (`showPaletteChange`) 16%, `Blit1to2` 10%,
   `obj_find_next` 5%. 2026-11-02 (`netbsd-video-tiles-and-fades.patch`, untested on C860):
   cycle colour positions tracked per 32×8 tile (was 40% of game CPU on map), custom
   8→16-bit blitter, time-based fades (~4 s per map transition fade → ~0.7 s),
   `block_for_tocks` sleeps. Next: W100 scrolling output (14 MB/s bus), `new_obj_id`
   (map load), memory/swap, save/load, music, full-screen keyboard for dialogues.
   Then Fallout 2 (32 MB, measure memory).
4. **Data without rewriting the card**: `inbox` on SD card for large files (game data,
   ROMs), copying saves to SD; this enables Fallout 2 and other large-data games.
5. ~~**Usability**~~ (2026-11-03, verified in QEMU, untested on C860): **Settings** card
   (clock instead of `date`, brightness, `pda_idle` timeouts), portrait game catalog,
   `.game` descriptors (greyed-out entries when data is missing), user guide (`docs/GUIDE.md`,
   `docs/GUIDE.en.md`).
6. **Games**: NES in 320×240 panel mode (faster output), Doom with music, Wolf4SDL,
   OpenTyrian, SDLPoP, ScummVM.
7. **System** (2026-11-03): ~~faster X startup~~ (verified in QEMU), ~~44.1 kHz audio~~
   (fixed `pxa2x0_dmac_abort_xfer`, verified in QEMU); UTC clock vs Sharp ROM time —
   verify on C860.
8. **Tests & Release**: Fallout gameplay test in QEMU (walking, saving), SD in QEMU,
   multi-session QEMU test ordering; C860 checklist, clean-slate image for a new card,
   then NetBSD 11.

## Public Build (2026-11-17)
The home build stays unchanged; a separate public build lives beside it (`make public`,
`PROFILE=public`):
- clean `build/public/rootfs` built from scratch every time, image `images/zaurus_cf_public.img`,
  FAT `build/public/fat`;
- nothing from `gamedata/`: no ROMs, no Fallout, no `doom1.wad`. Doom uses Freedoom:
  Phase 1 0.13.0 (BSD, downloaded with sha256 verification, `freedoom.game`, saves in
  `/games/saves/freedoom`); greyed-out "Doom" entry hints to place `doom1.wad` in `inbox/`;
- UTC time zone (home uses Europe/Moscow).

Also for both builds:
- `doom1.wad` moved out of git into `gamedata/doom/` (stays in home repo history, so
  the public repo is exported separately via `make export`);
- `inbox/*.wad` → `/games/doom` (lowercased); after `inbox/fallout1`, Zaurus configs
  (`/usr/share/pda/fallout1`) are applied on top;
- `apps/pda/font_8x16.h` is NetBSD's `vt220iso8x16` (BSD-4-Clause notice added);
- `LICENSE` (BSD-2-Clause), `THIRD_PARTY.md`, SDL and doomgeneric licences in image
  (`/usr/pkg/share/doc`, `/games/doom`), `/usr/share/doc/zaurus_os`, and on FAT
  (`LICENSE.txt`, `THIRD_PARTY.md`, `GUIDE_EN.md`);
- English `README.md`, Russian `README.ru.md`, `docs/GUIDE.en.md`;
- `make release` (`scripts/07_release.sh`): checks public build for game data, creates
  compressed image, kernel, source tarball with upstream archives, `SHA256SUMS`;
  `NETBSD_SOURCES=1` adds NetBSD source sets.

## Settings Hang Investigation & Review (2026-11-03 evening; verified in QEMU, untested on C860)
- **C860 hang**: while changing the hour back and forth rapidly in Settings, the screen
  froze and the power button stopped responding (short press is kernel-handled in `zkbd`,
  so the kernel hung or panicked). Not reproduced in QEMU. Mitigations:
  - Settings applies clock changes once — 1.5 s after the last press or on exit (previously
    every press called `settimeofday` and wrote RTC).
  - Panic text and `db{0}>` prompt now render over X (`patches/kernel-wsdisplay-panic-over-x.patch`).
  - Incomplete-boot logs (`messages.txt`, `Xorg.0.log`, `pdagui.log`, etc.) are copied to
    FAT on the next boot with `no-shutdown.txt`. `battery.txt` logs load, free memory,
    and timestamp every minute.
- **Review**:
  - `apps/player/pda_player.c` streams MP3 (`minimp3`, ~1.3 MB RSS on a 27 MB MP3) and
    reads WAV in blocks (skips LIST/ID3v2, supports `WAVE_FORMAT_EXTENSIBLE`, 8/16/24/32-bit
    and float); playlist (`-l`, `-s N`), keys (Space, N/Right, P/Left, Q/Esc), `--bench`
    (3× real time in QEMU). Card 4 plays from FAT `music/`, `/sd/music`, `/games/music`
    (skipping macOS `._*` files).
  - `04_build_kernel.sh` checks that `netbsd-ZAURUS_C860` fits in `zbsdmod`'s 5 MB buffer
    (currently 72%).

## Usability & System (2026-11-03, `build/update-20261103`, untested on C860)
- **Settings** (`apps/pda/pda_settings.c`, card 5 / key `5`): date & time (`settimeofday`
  writes RTC in UTC), time zone (`/etc/localtime`), brightness, volume, `pda_idle` timeouts
  (rewrites `/etc/pda_idle.conf`, sends `SIGHUP`). Landscape and portrait layouts.
  `pda_home` re-reads `/etc/localtime` after each child app exits.
- **Persistent brightness** (`/var/db/pda_brightness`, `apps/pda/pda_dev.h`): written by
  `pda_light()` and `pda_idle` on dim/exit (capturing kernel Fn+3/Fn+4 changes), restored
  by `pda_idle` at startup.
- **Game catalog**: non-NES games are defined by `/usr/share/pda/games/*.game`
  (`name`, `info`, `run`, `dir`, `need`, `save`, `missing`). Missing data shows greyed-out
  at the bottom; Enter displays `missing`. Supports portrait layout (`ui.h` 480×640 canvas).
- **44.1 kHz audio**: fixed `pxa2x0_dmac_abort_xfer` NULL-dereference panic on format
  change (`patches/kernel-pxa2x0-dmac-abort.patch`). `rc.local` sets 44100 Hz before
  desktop launch.
- **Faster X startup**: empty `protocol.txt`, trimmed XKB `rules/base` (full in
  `base.full`), C helper `apps/tools/xkbcomp_cache.c`, minimal `fonts/pda` (4 fonts
  instead of 370). In QEMU: 0.23 s from Xorg start to keyboard ready (was ~1 s).

## System (2026-10-28, `build/update-20261028d`, untested on C860)
- **Mortal Kombat II**: mapper 90 ignores bit 5 of `$D000`
  (`patches/infones/mapper90-no-rom-nametables.patch`).
- **Charging**: `logs/<boot>/battery.txt` logs `hw.zapm` and `apm` every minute.
- **SD card**: `devpubd` (from `rc.local` after 20 s) + `/libexec/devpubd-hooks/50-sdcard`
  mounts FAT partition of SD card at `/sd` via `dkctl addwedge` (tested in QEMU on `vnd`).
- **X**: `scripts/lib/xorg_needed.py` replaces `libcrypto` (4.3 MB) with `libc` and
  `libGL` (0.7 MB) with a 14 KB stub `libGLst.so` (310 symbols).
- **Power off**: switched from PXA255 sleep (2026-11-02) to Sharp boot loader power-off
  (2026-11-03, `patches/kernel-zaurus-c860-poweroff.patch`).

## C860 Hardware Checks
- **2026-11-02 (`run-20261102b`)**: boot time from kernel start dropped to **26.3 s**
  (was 42 s: login/init 18.0 s, X 6.3 s, desktop 1.8 s). MK2 ran at 59.0–59.3 fps with
  clean audio. Fallout ran two ~3 min sessions without hangs (<1 MB free RAM, swapping).
- **2026-10-27 (`run-20261027b`)**: Fn volume/brightness, power key, Status & Files cards,
  favourites, `qvgatest`, full-width NES, MK2 (59.5 fps) all worked. Found MK2 mapper 90
  bit 5 `$D000` issue.
- **2026-10-26 (`run-20261026`)**: Sharp ROM → zboot 44 s, NetBSD → desktop 50 s.
  NES (Darkwing Duck, PAL): ~49.8/50 fps, clean audio. Doom (`-timedemo demo1`, 2i): 38 fps.
  Found NES 2.0 mapper header bug (`patches/infones/rom-nes2-header-mapper.patch`).

## Decisions
- **NetBSD 10.2** (decided 2026-10-24): stay on 10.2 until C860 hardware bring-up is
  complete; upgrade to NetBSD 11 later.

## Stage 0. Repo & Reliable Tests — Done
- [x] Git repo, `apps/` for custom code, `third_party/` for upstream
- [x] Case-sensitive APFS volume `/Volumes/zaurus` (outside iCloud)
- [x] QEMU boot-hang retry (`QemuVM.start_with_retry`, `_start_gui_vm`)
- [x] Marker-based `exec_command`
- [x] `Makefile` (`make`, `make test`, `make run`)

## Stage 1. Toolchain & Kernels from Source — Done
- [x] Sysroot from `comp`/`xcomp` (`scripts/04_make_sysroot.sh`), `scripts/cross-cc.sh`
- [x] `build.sh tools` with macOS patches (`patches/`)
- [x] `ZAURUS_C860` and `ZAURUS_QEMU` kernels with DDB symbols
- [x] Fixed QEMU PXA OS timer boot hang (`patches/qemu/` + `patches/kernel-saost-rearm-missed-match.patch`)
- [x] Single QEMU kernel (serial console + `/etc/rc.d/pdagui`)

## Stage 2. CF Layout for Real C860 — Done
- [x] MBR: partition 0 = FAT16 `ZAURUS` (64 MB, `zboot`, `zbsdmod.o`, `logs/`, `inbox/`, `music/`),
      partition 1 = NetBSD 169 (`wd0a` starting at partition start for `zboot`, 128 MB `/swap`)
- [x] First-boot auto-resize (`resize_disklabel` + `resize_root`) and WAPBL (`zaurus_firstboot`)
- [x] First real C860 boot (2026-10-25): W100 display, keyboard, stylus, CF, WM8731 audio,
      `zbsdmod` safe copy (`patches/kernel-zbsdmod-safe-kernel-copy.patch`)
- [x] Sharp ROM packages `netbsd-boot` and `netbsd-autoboot` in `Documents/Install_Files`
- [x] `inbox/` and `inbox/update/` + `inbox/rollback`
- [ ] `inbox/` on SD card for large files

## Stage 3. SDL & Ports — Done (Verified in QEMU)
- [x] Cross-built SDL 1.2.15 (wscons + X11) and SDL2 2.30.9 (X11)
- [x] `sdl2-selftest`, `sdl12-selftest` (`test_08`/`test_09`)
- [x] Direct framebuffer output under X (`patches/sdl/SDL_zaurusfb.c`)
- [ ] Optional SDL2 wscons backend
- [ ] Per-game hardware audio rate (stage 5)

## Power Management (`docs/POWER.md`)
- [x] Level 1: `pda_idle` (backlight dim/off, auto power-off), `atactl` for CF
- [ ] Power-off on C860 via Sharp boot loader (2026-11-03, untested on hardware)
- [x] Battery/charging in `zapm` (MAX1111, GPIO), critical-battery shutdown (2026-10-27, untested on C860)
- [x] Power button → `powerd`; Fn brightness (verified on C860 2026-10-27)
- [ ] PXA255 200/300/400 MHz frequency scaling; true suspend-to-RAM (optional)

## Stage 4. NES & Doom
- [x] PeakRacing/nes SDL 1.2 port (`apps/nes/zaurus_port.c`, `nes-accurate` fallback)
- [x] InfoNES primary port (`apps/nes/infones_zaurus.cpp`) with direct W100 output,
      `/dev/audio` pacing, PAL 50 Hz (`patches/infones/pal-timing.patch`), save states
      (`infones_mark.cpp`), replay/benchmark (`NES_RECORD`/`NES_REPLAY`), `SIGPROF` profiling
- [x] Game catalog `pda_games` with `SAVE` badges and `/games/.state` (FAV / LAST)
- [x] Doom (`doomgeneric`) with direct W100 output (`DOOM_SCALE=full`) and `i_sound_zaurus.c`
- [ ] D10/D11/D12: InfoNES hot-path optimization, DMA to W100, Doom OPL music
- [ ] Homebrew NES download script

## Stage 5. PC Games
- [x] **Fallout 1** (`fallout1-ce` via `scripts/build_fallout1.sh` and `patches/fallout1/`):
      unlocked `.dat` byte reads (84 s → 14 s CPU), MVE `getOffset()` fix & sleep sync,
      integer audio mixer, 16-bit surface blitter with 32×8 cycle tiles & time-based fades,
      stylus touch mode + Menu = right-click
- [ ] Verify `netbsd-video-tiles-and-fades.patch` on C860, optimize `new_obj_id()`, Fallout 2
- [ ] Candidates: Wolf4SDL, OpenTyrian, ScummVM 1.x, SDLPoP

## Stage 6. UI, Tablet Mode & Fast Boot
- [x] `pda_home` 3×2 desktop, `pda_settings`, `nnn` 4.9 file manager, `pda_player`
- [x] Tablet mode (`patches/kernel-zaurus-c860-tablet-hinge.patch`): 2×3 portrait canvas in
      `pda_home`, side jog/OK support, `TURN 180`, lid-close screen off
- [ ] Verify tablet mode on C860 (`hingetest`); portrait mode for `pda_games`; SD card mounting
- [x] Fast boot: `boottime`, `trim_rcd.py` (30 `rc.d` scripts + stubs), `pdalogin`,
      `xkbcomp_cache`, `libGLst.so`, deferred `fsck_msdos`
- [ ] Strip unused drivers from `ZAURUS_C860`

## Stage 7. Verification
- [x] Automated 3-tier QEMU suite (`tests/deep_test_runner.py --all`, `scripts/05_test_boot.sh`)
- [ ] Real C860 checklist: `zboot`, `w100lcd` & tablet rotation, keyboard, touchscreen, WM8731,
      power-off, charging
