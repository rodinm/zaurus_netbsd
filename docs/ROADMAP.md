# reTTYx Z860 Roadmap

[План для C860 и критерии проверки на устройстве](PLAN-C860.md) · 2026-12-15.

Goal: a 2 GB CF card image for the Sharp Zaurus SL-C860 with NES games and ports of
classic PC games, tested in QEMU (`-M spitz`) and via a checklist on real hardware.

## Offline desktop and Personal · 2026-12-14

The first version runs locally on NetBSD 10.2. The launcher has pinned and
running apps, quick settings, English and Russian, and light and dark themes.
Personal adds notes, a calendar, tasks, contacts, calculator, clock and
monthly expenses. See the user guides for controls and exchange formats.
Run `make test-personal PROFILE=public` with a freshly built public image.
Check pen input, RAM with multiple clients, clock alerts and portrait on C860.

### Media Center and Library 2.0 · 2026-12-15

- Media (4) adds graphical audio playback, a persistent playlist, saved
  positions, MP3 tags, companion artwork, tracker modules, still images
  and ZAV video. Validate SD throughput, CPU, sync and battery on C860.
- Books (L) supports text EPUB, FB2, TXT and TSV, ZPG albums, indexed
  ZDB dictionaries, MediaWiki introduction extracts, Russian search,
  quotes in Notes and a visible Home action. See docs/Start.txt.
- Limits to revisit after hardware tests include embedded book artwork,
  non-UTF-8 tag encodings, multiple playlists, compressed video and
  ZIM import. Keep the first-run library small and personal files private.
- Exercise the update path from the Pen build. Check Ctrl+Tab, the stylus
  Home buttons, resume after a shutdown and peak RAM with six apps.

### Next offline milestones

1. **Desktop 3.0.** Translate older apps. Share an on-screen keyboard, RU
   layout, clipboard, file picker and save dialogs. Add notifications, a
   task strip, themes, wallpaper, boot splash and configurable agenda,
   battery and clock widgets. Test portrait and side keys throughout.
2. **Retro gaming.** Replace the orange NES demo with an original playable
   game. Evaluate Game Boy/Color, Master System, Game Gear, ZX Spectrum,
   ScummVM and Wolfenstein 3D first. Profile fheroes2, Fallout 2 CE,
   Quake, Mega Drive and GBA separately. Leave working games alone
   unless a regression is measured.
3. **Offline maps follow-up.** Raster MBTiles, GPX, drag, zoom, pins and
   a world atlas are in the 2026-12-15 build. Test SD latency and stylus
   input on C860. Add named points and export to GPX.
4. **Pocket Unix follow-up.** The Lua SDK, editor, monitor, archives,
   hex, timer, serial front end and quick reference are available.
   Test serial on C860. Plan offline manuals, an SD package installer,
   a small C compiler evaluation and a Mac cross-build kit.
5. **Mac companion.** Card imaging, update and rollback, contact and
   note exchange, media and book conversion, maps, game installs, logs,
   backup and restore. Preview conflicts and verify checksums and space.
6. **Power and device testing, in parallel.** Measure idle and playback
   battery drain, RTC, experimental STR and wake reliability on hardware.
   Keep NetBSD 11 on a separate evaluation branch after 10.2 baselines.
7. **Personal and Pen follow-up.** Named notebooks, pen tracking,
   periodic snapshots, note folders, multiline editing and CSV/iCalendar
   exchange. Verify data recovery from a spare card.

## Release priorities (2026-12-13)

1. **Power and clock reliability.** Battery polling follows monotonic time
   and bounds the idle daemon's sleep, including when screen timeouts are
   disabled. The Settings clock still uses a delayed commit. Run
   `make test-policy` and `make test-power PROFILE=public`. Repeat rapid hour
   changes on C860, check the RTC after reboot and keep any DDB photo and
   recovered logs. The prior hardware freeze is still unexplained.
2. **Release candidate.** Test both profiles with `make test` and
   `make test PROFILE=public`. Use `make test-stability` to require 30 boots
   without retries and 10 minutes of advancing guest time with a running
   desktop. Logs and images are grouped by profile and run in
   `build/test_reports/`. Packaging now checks a clean tree, runs public
   tests and compares decompressed artifacts to their inputs. Never replace
   an existing release. Use a new VERSION. Complete the hardware checks
   below before calling a candidate stable.
3. **Data transfer.** `pda-sd import`, `backup` and `restore` are documented
   in GUIDE.md and GUIDE.en.md. `make test-transfers PROFILE=public` checks
   the installed update/rollback functions, CF saves and a disposable FAT
   volume on vnd in a QEMU snapshot. It cannot verify the physical slot.
   Test insertion, removal, low space and recovery on a spare SD card.
4. **Battery life.** Measure a repeatable idle workload with Battery Eco on
   and off. Verify the configured limits and Never. Keep PXA255 frequency
   changes and suspend-to-RAM experimental until W100, audio, keyboard,
   storage and the resume vector have been tested on the device. The earlier
   sleep-based power-off failed to wake. See POWER.md.

### Power milestones (2026-12-14)

- [x] Lid-aware desktop, catalog game pause and music exception. Preserve
      idle shutdown and critical battery handling.
- [x] Save the last card, Files directory or terminal tab count at clean
      shutdown. Require R to reopen. No memory snapshot or command replay.
- [x] B for live battery summary, bounded tmpfs samples, FAT export on shutdown.
- [ ] Measure actual current, CF writes and wake latency on SL-C860.
- [x] Separate manual STR kernels and QEMU tests for CP14, physical resume,
      PMF rollback and repeated cycles. See [STR.md](STR.md).
- [x] Explicit STR menu, FFS suspension, W100 redraw after controller
      initialization, PXA255 sleep entry and RTC test interval.
      Verify the desktop in spitz with `make test-str-gui`.
- [ ] Verify physical resume, input, alarm, power draw and storage on C860
      before enabling automatic suspend.
- [ ] Verify Sharp ROM handoff, RAM retention, GPIO and RTC wake, W100,
      WM8731 and CF on a spare C860 setup before considering integration.
- [ ] Follow POWER.md for PXA255 clock changes and hibernation. No automatic trial on boot.


### Desktop refresh (2026-12-14)

- Home, Games, Settings and Files share a header, palette and action buttons.
  Files supports stylus navigation, six locations, sorting, hidden files,
  a read-only viewer and nnn for file operations.
- Terminal uses ksh completion and tmux tabs. New images include 16 PTY pairs.
  On older images the first terminal launch adds missing pairs 2–9 under
  /dev when ptyfs is absent. Rolling back the files leaves these nodes in place.
- Verify Ctrl+T/N/P on the physical keyboard and test the SD shortcut with
  a mounted card. Check the stylus in both orientations.

- The launcher has icon cards and asks for confirmation on card 6.
- Terminal, the file viewer, nnn and Music share UTF-8 xterm profiles. Press T on the
  desktop or tap a size on card 3. The choice lives in `/var/db/pda_term_size`.
- On the C860, check readability, stylus targets in both orientations,
  cancellation with the side button and persistence after a restart.

### C860 acceptance checklist

- [ ] Record commit, profile, image and kernel SHA256. On a spare CF verify
      root growth, WAPBL and swap at first and second boot. Record time from
      kernel start separately from Sharp Linux startup.
- [ ] Check Settings clock edits, portrait mode, lid, stylus, sound and SD.
      Save a game, transfer the saves, reload and return to the desktop.
- [ ] Check `hw.zapm.*`, `apm` and `battery.txt` on AC attach/detach under
      supervision. Stop if readings disagree. Simulate critical battery in
      tests rather than draining the real battery.
- [ ] Verify Sharp boot loader shutdown and power-key restart three times
      for each of idle timeout and button. Stop at the first failed wake.
      Collect `/exchange/logs`, including `no-shutdown.txt` after a hang.

### Later work

Current game performance is sufficient. Investigate measured regressions
only. Evaluate Fallout 2 after SD testing, then additional ports. Baseline
both 10.2 profiles before trying NetBSD 11 on a separate branch.

The dated notes below describe earlier builds and experiments.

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

## W100 2D acceleration

- [x] [Diagnostic kernel and w100bench](W100.md), fixed offscreen fill/copy,
      CPU upload baseline, register model and spitz refusal test.
- [x] SL-C860 register capture, timed offscreen fill/copy and guarded pixel checks.
- [x] Bounded STR kernel rectangle interface with CPU overlap fallback.
- [x] Separate wsfb EXA module and spitz Xorg pixel tests with software fallback.
- [x] Opt-in SDL 1.2 W100 fills and repeated block copies, ARM model and spitz fallback tests.
- [ ] Verify W100 after STR and measure power consumption on C860.
- [ ] Validate overlap and clipping before using copies for scrolling.
- [ ] Evaluate Xorg and SDL separately against the current write-combined paths.
- [x] QVGA two-page RAM model on host and NetBSD/arm, including separate
      dirty histories, delayed vertical blank and lost acknowledgement.
- [x] Shared game presenter for Doom, both NES cores and SDL 1.2/2.
      Catalog mode persistence, experimental fixed-page ioctl and fallback tests.
- [ ] Fallout CE at 640×480. Compare optional profiling with the current periodic
      sync, measure palette conversion and dirty tiles during scrolling, then
      evaluate W100 fills and copies with stylus accuracy and audio checks.
- [ ] Verify scanout latch timing and VGA recovery before promoting Smooth. Compare frame-time percentiles and audio against 2i and full.
