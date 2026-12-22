# reTTYx Z860 Roadmap

[План для C860 и критерии проверки на устройстве](PLAN-C860.md) · 2026-12-15.

Goal: a 2 GB CF card image for the Sharp Zaurus SL-C860 with NES games and ports of
classic PC games, tested in QEMU (`-M spitz`) and via a checklist on real hardware.

## Кандидат в релиз Z860 с W33

- [x] W32 прошёл ночной тест на C860, 52 из 52 проверок. На W33
  пользователь подтвердил восстановление Files и Terminal после сна.
- [x] Публичный образ запускает W33 с FAT и допускает повтор после расширения
  раздела. W21 и обычное ядро оставлены для отката. Проверка загрузчика
  и файлов на образе выполняется в tests/public_boot.py.
- [ ] Проверить на запасной CF чистую установку, повторную загрузку,
  подтверждение w33.ok и запасной путь W21. Проверить обновление без
  потери документов и сохранений на копии рабочей карты.
- [ ] На том же образе проверить быстрые движения крышки, Power, повторный
  сон, запись на CF, звук, боковые клавиши, сохранение и отмену при закрытии
  из списка окон. При белом экране сохранить pda_idle.log и журнал загрузки.
- [ ] Прогнать make test PROFILE=public, проверить состав публичного образа
  и архива исходников, SHA256SUMS, инструкции установки и отката. Обновить
  снимки рабочего стола и описание выпуска на обоих языках.
- Совместимость с SD, перенос корня на SD и новые режимы W100 остаются
  отдельными задачами. Указать условия сна W33 в [инструкции](STR.md).

## W20 overnight

- [x] Add eight-hour combined test with hourly battery checkpoints, shorter low-voltage intervals and automatic shutdown.
- [x] Offer combined lid sleep on W20 with a standard-mode toggle.
- [ ] Verify overnight duration, battery change, CF, VRAM and lid wake on Boxer before changing release defaults.

## W19 paired sleep comparison

- [x] Add one-shot Normal, VRAM and PXA+VRAM comparison with mirrored order and per-wake checkpoints.
- [x] Boxer passed 6/6 measurements, 12 wakes, CKEN restored, no VRAM errors or CF retries. ADC drops 2/1/1.

## W18 video sleep trials

- [x] Gate SSP/UARTs and idle MMC, suspend external W100 RAM, restore PLL and compare the mapped aperture in experimental trials.
- [x] W18 Normal and Ports passed on SL-C860. VRAM stopped before entry on PLL calibration mismatch (27).
- [x] W18.1 checks the stable PLL bits and schedules only the two missing stages on first boot.
- [x] W18.1 passed VRAM and PLL on SL-C860 (four timed wakes, zero VRAM errors).
- [ ] Compare with a timed Sharp Linux measurement before changing idle defaults.

## W17 clock trials

- [x] Compare PXA clocks, W100 dynamic clocks and combined CF standby. Record GPIO, CPR and clock readbacks.
- [x] W17 on Boxer passed eight wakes. The requested PXA and W100 clock masks were already clear.
- [x] Add guarded memory and PLL reinitialization for W18.

## W16 automated comparisons

- [x] Single-use boot scan, guarded atomic requests, mirrored night mode and per-step reports.
- [x] C860 W15 W100 restored in 22/22 cycles. Full run ADC 214 to 207.
- [x] W16 passed 8/8 RTC wakes on C860. Both CF standby requests completed. Audio outputs stayed at 0x40. Each ten-minute window lost one ADC count.

## W15 component trials

- [x] Add separate W100 display fetch, ATA standby and SCOOP audio experiments, GPIO snapshots and paired off-state samples.
- [ ] Validate each mode on C860. Compare discharge against W14 and a timed off-state reference before selecting a new default.
- [ ] Full W100 power gating requires cold resume and video memory reinitialization.

## W14 Power Lab full test

- [x] Chain Quick Sleep, Battery and Extended with checked RTC segments and a single energy report.
- [x] C860 W14 Deep Auto passed all 14 timed wakes (4900 s). Ten pre-sleep waits, no busy post-resume queues or CF retries. ADC 204 to 195, estimated charge 78% to 55%.
- [ ] Compare a matched powered-off baseline and investigate standby drain before an overnight run.

## W13 CF queue

- [x] Wait for an idle CF queue, gate new transfers during STR and release on unwind. Record pre/post queue diagnostics in Power Lab.
- [x] C860 passed 12 awake checks and three RTC wakes per mode. Auto drained two 512-byte writes before entry. All six post-resume queues were idle.

## W12 CF readiness

- [x] Distinguish controller, socket, ATA readiness and IDENTIFY failures. Retry transient checks, record each wake and pause automatic sleep on repeated errors.
- [x] Add a single Auto vs Poll comparison to Power Lab.
- [x] W12 passed 12 awake Auto checks on the C860. The second wake stopped at CF ACTIVE (15). Poll was skipped. Continue with W13.

## W11 CF writes

- [x] Add an early status check for missing final PIO write interrupts, a polling comparison and a standalone Power Lab file test.
- [x] W11 Auto passed 12/12 awake writes. Quick Sleep stopped at 1/10 with blocker 11, one assisted completion and no lost IRQ or retry. Continue with W12.

## W10 CF recovery

- [x] C860_W100 suspend without ATA Standby, restore the socket configuration, check drive readiness and report CF errors in Power Lab.
- [ ] Confirm 10 clean cycles on the Hyperstone card. W9 had eight lost interrupts despite a passing file check.

## W9 Power Lab

- [x] Switchable oscillator and codec profiles, Quick Sleep, 20 and 60 minute tests, CSV history.
- [ ] Compare profiles and confirm speaker output on SL-C860.

## W8 Deep Sleep

- [x] Experimental C860 oscillator and codec power down, adaptive RTC,
      fresh APM reading after resume and sleep diagnostics. See [STR](STR.md).
- [ ] Verify wake, CF writes, audio and sleep discharge on a real SL-C860.

## Desktop 3.2

- [x] reTTYx Z860 на заставке, рабочем столе и панели терминала.
- [x] Session Manager сохраняет набор приложений отдельно от последнего запуска.
- [x] Power Center показывает заряд, профиль, таймеры и последнее пробуждение.
- [ ] Проверить на SL-C860 смену питания, график APM и восстановление после выключения.

- [x] Поиск, недавние документы, назначение карточек Home, контекстное меню, миниатюры и уведомления.
- [x] Приветствие reTTYx Z860 в терминале и экран выключения. Сборка через `make desktop32`, проверка в QEMU через `make test-desktop32`.
- [ ] Проверить на SL-C860 длительное касание, SD, аппаратную кнопку питания и выключение после Power Lab.

## Desktop 3.1

- [x] Control center, built-in wallpapers, CF activity, system information,
      process monitor and confirmed closing of launcher-owned apps.
- [x] Release private desktop canvases while hidden. Wake the launcher on
      child exit. Limit periodic clock and disk redraws to the header.
- [ ] Validate stylus targets, W100 redraws, audio, wake and battery impact
      on C860. Compare a complete charge cycle on the same profile.
- [ ] First-run setup is deferred.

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
- [x] Confirm VGA resume on C860 via RTC and Power. Add automatic sleep
      session logging and experimental W100 page preservation.
- [ ] Measure overnight battery drop in VGA. Verify QVGA resume on C860
      with both pages, input, audio and storage before wider use.
- [ ] Verify Sharp ROM handoff, RAM retention, GPIO and RTC wake, W100,
      WM8731 and CF on a spare C860 setup before considering integration.
- [ ] Follow POWER.md for PXA255 clock changes and hibernation. No automatic trial on boot.


### Desktop refresh (2026-12-14)

- Home, Games, Settings and Files share a header, palette and action buttons.
  Files supports stylus navigation, six locations, sorting, hidden files,
  a read-only viewer and nnn for file operations.
- The reTTYx Z860 terminal uses X11, libvterm 0.3.3, ksh completion and tmux tabs.
  The default shell uses the native client. Custom commands retain xterm.
  Run `python3 -m tests.launch_time` on the host to check startup and tabs.
  Verify the three font sizes, stylus and Ctrl+Tab on C860. New images include 16 PTY pairs.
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
- [x] Per-title video overrides and exit summaries with FPS, mean and p95 frame intervals.
- [x] Opt-in W100 Xorg module and solid runs from eight desktop apps.
- [x] Fallout CE at 640×480 with guarded SDL scroll copies and opt-in profiling.
- [ ] Measure map scrolling, stylus accuracy, audio and frame times on C860.
      Compare with Classic and repeat after STR before changing defaults.
- [ ] Verify scanout latch timing and VGA recovery before promoting Smooth. Compare frame-time percentiles and audio against 2i and full.

### W22 · Панель SL-C860

- [x] Два ручных теста по 10 секунд, журнал на CF, однократная загрузка и возврат на W21. См. [STR](STR.md).
- [x] W22 на SL-C860. Этап 11 дважды прошёл по RTC за 10 с без повторов CF. В Power Lab W22.1 этапы разделены на P и V.
- [x] W22.2 автоматически запускает оба этапа по однократному маркеру panel22.once.
- [ ] Проверить этап 12, картинку, звук и CF на устройстве. Сверить калибровку панели с заводской.
- [ ] Сравнить ток сна при одинаковых условиях. До проверки не включать управление питанием панели в обычном режиме.

### W23 · Пакетные тесты с CF

- [x] Проверки Deep, VRAM, PLL, LCD и совместного режима, 20 повторов, сценарии day/full/night, отчёт и одна попытка продолжения после перезагрузки.
- [x] Ожидание отключения питания после отказа W22.2 с кодом 3. Прогон в QEMU с имитацией регистров.
- [ ] Проверить дневной сценарий на C860, изучить logs/w23.log и только после успешного восстановления сравнивать расход.

### W23.1 · Несколько гипотез за один прогон

- [x] Сверить [исходники Sharp для Boxer](SHARP_SLEEP.md) с регистрами W20 и W22.
- [x] Добавить sweep, matrix и survey, проверку восстановления GPIO и разбор парных замеров ADC на Mac.
- [ ] Проверить на C860 восстановление изображения, клавиатуры, звука и CF. Сравнить две серии в противоположном порядке. Повторять только перспективные варианты.
- [ ] Изолировать влияние CF на штатной системе из NAND и подготовить NetBSD с корнем в RAM для проверки питания гнезда и PCFR.

### W24 · Питание CF из RAM

- [x] W23.1 на C860 прошёл 37 циклов. Падение за два замера по 10 минут составило 4, 4, 3 и 4 отсчёта ADC для Deep, Remote, Keys и Both. Устойчивого выигрыша нет.
- [x] Однократная загрузка с md0, пять режимов, проверка восстановления CF и запись результатов между циклами. Прогон с имитацией сна в QEMU.
- [ ] Проверить на C860 отключение и возврат питания CF, режим PCFR=1 и повторяемость разницы ADC. Обычная система остаётся на W21.

### W25 · Сон с SD без CF

- [x] Загрузка диагностической системы из RAM, SD на ld0, журнал data/w25/test.log, проверка MBR и FAT в QEMU без CF.
- [ ] Сравнить два замера по 600 секунд на C860 с W24 Deep при похожем заряде. Проверить чтение и запись после сна.
- [ ] Перед переносом корня на SD проверить скорость, целостность данных и восстановление контроллера с загруженной файловой системой.
- [x] W25.1. Загрузка из RAM через CF с ожиданием извлечения по SCOOP для SD, которую Sharp Linux не читает.
- [ ] Получить журнал W24 Deep отдельно. При первом возврате CF маркер запуска остался на месте, журнал отсутствовал.

- W26 — собран парный тест из RAM с SD и без обеих карт. В QEMU проверены
  последовательность замеров и сохранение после пропуска записи. На C860
  проверить восстановление MMC, повторное подключение SD и разницу ADC
  за два 20-минутных интервала по `data/w26/test.log` (см. STR.md).

- W27 — автономный тест без карт из RAM, SD отключена. После проверки
  в QEMU нужен снимок таблицы с C860 через 30 минут. Сравнить изменение
  ADC с замером при установленной CF в сопоставимых условиях.

- W27 на C860 прошёл 4/4, ADC 210 → 208 за 30 минут без карт.
- W28 — подготовлен проход из 18 циклов без карт, включая 8 замеров.
  Сравнить с обоими контрольными интервалами Deep и повторить перспективные
  режимы на более длинных интервалах. Проверка SDRAM оценивает сохранность данных.

- [Linux Power Lab L1](../experimental/l1/README.md) — собрана автономная
  Linux 6.1.128 для сопоставления с W27. Проверены загрузка в QEMU Spitz и
  остановка на Connex без экрана. На C860 проверить вывод, датчики,
  пробуждение по RTC и сравнить три интервала по 600 секунд с NetBSD.

- [W29 и W30](STR.md#w29-и-w30-восстановление-w100-на-sl-c860) — собраны
  автономные ядра. W29 проверяет сброс W100 без сна. W30 включает W29,
  короткие пробы и зеркальное сравнение Control, Sharp и Linux. Проверены
  модели регистров, запуск из RAM в QEMU и одноразовый загрузчик на макете CF.
  Остаётся проверка на C860 и подтверждение эффекта длинным A/B/B/A.
- W30 CF AUTO — вариант с автоматическим журналом на установленной CF.
  Проверено в QEMU с имитацией сна и записью на FAT. Для проверки
  на C860 сохранить карту в слоте до выключения и прочитать logs/w30cf.log.

- W30 CF r3 прошёл на C860 12/12. Суммарное падение ADC за два
  десятиминутных интервала составило Control 2, Sharp 1, Linux 1.
  Разница в один код требует подтверждения.
- Linux L1 CF AUTO подготовлен для сравнения с установленной CF.
  На QEMU Spitz проверены запись и отмонтирование FAT. На C860
  проверить logs/l1.log и три длинных интервала по 600 секунд.
- Linux L1 CF AUTO на C860 прошёл 4/4. Три интервала по 600 секунд
  показали ADC 213 → 213. Для более длинной проверки подготовлен
  [Linux L2 CF AUTO](../experimental/l1/README.md) с 12 интервалами по
  600 секунд, отдельной проверкой на 10 секунд и журналом logs/l2.log.
- Linux L2 на C860 прошёл 13/13, ADC 213 → 213 за 7200 с.
- [NetBSD W31 CF AUTO](STR.md) подготовлен для сравнения с L2.
  Проверены сценарии QEMU с имитацией сна, отказа W100 и потери CF.
  На C860 проверить восстановление CF после снятия питания и журнал
  logs/w31.log за 12 интервалов по 600 секунд.
- W31 на C860 прошёл 16/16, ADC 215 → 215 за 7200 с и 13 успешных
  восстановлений CF с корнем в RAM.
- [W32 CF root](STR.md) подготовлен для ночной проверки на wd0a.
  Проверены установка, одноразовая загрузка с возвратом к W21 и
  сценарии QEMU с имитацией STR и потери прерывания CF. Дождаться
  аппаратного журнала logs/w32.log за 48 интервалов по 600 с перед
  решением о переносе в повседневный профиль.
- W32 на C860 прошёл 52/52 с системным разделом на CF. За 8 ч 48 с
  ADC 215 → 213, все 49 отключений CF завершились восстановлением.
- [W33 Stable](STR.md) подготовлен для повседневного сна с отключаемым
  таймером выключения и откатом на W21. В QEMU проверены сценарии
  сна, таймера, восстановления сеанса и работа приложений. На SL-C860
  остаются ранний выход по Power, повторный сон, звук и запись на CF.
