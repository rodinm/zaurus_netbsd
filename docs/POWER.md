# Power Management on the SL-C860 under NetBSD 10.2

Reviewed from NetBSD 10.2 sources (`src/sys/arch/zaurus`, `src/sys/arch/arm/xscale`),
2026-10-25. Power draw can only be measured on real hardware: QEMU does not model power.

## Current State

| Mechanism | Status on C860 | Source |
|---|---|---|
| CPU idle | **Works**: kernel puts CPU to sleep when idle (`cpu_idle` → `xscale_cpu_sleep`, PXA idle mode) | `arm/xscale` |
| Sleep (suspend/standby) | **Not implemented**: `zapm_set_powstate` for STANDBY and SUSPEND are `/* XXX */` stubs | `zaurus/dev/zapm.c` |
| Battery, charging, A/C | Since 2026-10-26 `zapm` reports battery (MAX1111), A/C and lid (`apm`, Status card; verified on C860 2026-10-27). Since 2026-10-27 **charging** is implemented (awaiting hardware verification; `patches/kernel-zaurus-c860-keys-power-battery.patch`) | `zapm.c` |
| MAX1111 battery ADC | On C860: channel 4 = battery voltage, 2 = temperature (GPIO 21 = 1), 6 = A/C voltage | `zssp.c`, `zapm.c` |
| Backlight & brightness | Works via `wsconsctl` (`display.backlight`, `display.brightness`), though C860 uses the C3000 table marked `/* XXX: Is this okay for C7x0/860? */` | `lcdctl.c` |
| WM8731 audio codec | **Works**: enters standby when no audio is playing | `wm8731_zaudio.c` |
| CPU frequency scaling | **Not available for PXA255**: frequency scaling exists only for PXA27x | `pxa2x0_apm.c` |
| Power button | Since 2026-10-26: short press toggles screen off/on; hold 1 s → `sysmon` → `powerd` → `shutdown -p` | `zkbd.c` |
| Power off | **Since 2026-11-03 (untested on C860)**: `halt -p` (and 1 s power button hold) turns off backlight and green LED and triggers watchdog reset — `zaurus_c860_poweroff()`, `patches/kernel-zaurus-c860-poweroff.patch`. With green LED off, the Sharp boot loader halts instead of starting the ROM; power key boots again (same as Linux `corgi_poweroff()`). Earlier 2026-11-02 PXA255 sleep with `PSPR = 0` failed to wake on 2026-11-03 after idle poweroff (required removing the battery) | `zaurus/zaurus/machdep.c` |
| Userland apps | Idle-friendly: `pda_home` blocks on `XNextEvent` with no polling; cron, networking and unused daemons are disabled | `apps/pda`, `rc.conf` |

The largest power consumers on the C860 are the screen backlight, the CPU, and the CF card.
Because suspend-to-RAM is absent, power saving relies on turning off the backlight when idle
and powering off rather than sleeping.

## Implemented (Level 1, 2026-10-25)
- `/usr/bin/pda_idle` (started from `.xinitrc`, configured in `/etc/pda_idle.conf`): dims
  backlight after 30 s, turns backlight off after 2 min, wakes on any tap or key; after
  15 min shows a 30 s countdown window and runs `shutdown -p` (skipped while `pda_player` is
  running). Turns off backlight before shutting down. X screensaver is disabled (`xset s off`).
- 2026-11-03: timeouts can be edited in **Settings** (`pda_settings`, card 5), which updates
  `/etc/pda_idle.conf` and sends `SIGHUP` to `pda_idle` (verified in QEMU). Fixed `pgrep`
  matching `/usr/bin/pda_player` with `(.*/)?pda_player` (NetBSD `pgrep -x` matches `argv[0]`).
- 2026-11-03: user brightness is persisted in `/var/db/pda_brightness` (`apps/pda/pda_dev.h`).
  `pda_idle` restores it on startup and saves it when dimming or exiting (catching kernel-handled
  Fn+3/Fn+4 changes), never saving the dimmed value.
- 2026-11-03 (evening): C860 hung in Settings while changing the hour rapidly; power button did
  not respond (kernel stopped/panicked). Mitigations in `docs/ROADMAP.md` (1.5 s debounce,
  `patches/kernel-wsdisplay-panic-over-x.patch`, `no-shutdown.txt` log recovery).
- `rc.local`: 90 s after boot runs `atactl wd0 setidle 120` — puts CF into idle mode after
  2 min without I/O (`setstandby` slept the card immediately, costing 2.2 s on boot).
- Verified in QEMU: dim, backlight off/on, countdown window, key cancel, clean halt.

## Charging (2026-10-27, from Linux `sharpsl_pm.c` and `corgi_pm.c`, C860 = husky)
- Pins: GPIO 38 = charger enable, 43 = 0 (kept low), 13 = orange LED, 16 = charge-full
  (interrupt), 1 = A/C present, 11 = battery cover; 42 (measurement load) untouched.
- Charging starts when A/C is present and cover is closed, if battery temperature (MAX1111
  ch 2) ≤ `0xe0` and A/C voltage (ch 6) is in `0x34–0x9b`; re-checked every minute. First
  charge-full signal restarts the charger, second ends it (matching `sharpsl_chrg_full_timer`).
  6 h max limit. Recharges below ~80% (`205`); after an error, only on A/C replug. Charging
  is disabled on shutdown (`zapm_shutdown`).
- Percentage tables: Linux `_noac` on battery (`213` → 100%, `175` → 5%), `_acin` while
  charging. Below `185` = `low`, below `175` = `critical`.
- `sysctl hw.zapm`: `battery`, `temperature`, `acin` (raw MAX1111), `charge` (−1 error, 0 off,
  1 charging, 2 full). Kernel messages logged in `messages.txt`; `hw.zapm` in `selftest.txt`.
- Status card shows `charging`, `full`, `error`. At `critical` without A/C, `pda_idle` shows
  a 30 s shutdown countdown (cancelled if A/C is connected).

## Proposals

### Level 1 — No Kernel Changes (Done)
1. **Backlight dimming & off on idle** (`pda_idle` via `libXss` XScreenSaver extension).
2. **Auto power-off instead of sleep** (15 min idle → 30 s warning → `shutdown -p now`).
3. **CF idle timeout** (`atactl wd0 setidle 120` after 90 s).
4. **Fewer wakeups & writes** (`noatime`, `/tmp` on tmpfs, no cron/network).

### Level 2 — Kernel Changes (Hardware Verification Needed)
0. **Real power-off** — switched on 2026-11-03 to Sharp boot loader power-off (`corgi_poweroff()`:
   green SCOOP LED off + watchdog reset). Replaced the earlier 2026-11-02 PXA255 `PWRMODE = 3`
   sleep approach which failed to wake on 2026-11-03.
5. **Battery & charging on C860** — `zapm` MAX1111 + GPIO + critical battery shutdown.
6. **Power button → shutdown** via `sysmon_pswitch` and `powerd`.
7. **Keyboard brightness** — Fn+3/Fn+4 in `zkbd` → `lcdctl`.
8. **C860 backlight table** — verify against Linux `corgi_lcd` if needed.
9. **PXA255 CPU frequency scaling: 200 / 300 / 400 MHz** via `sysctl` (CCCR + frequency change
   sequence). Moderate gain since PXA255 on Zaurus does not scale voltage with frequency;
   medium risk (SDRAM/W100 timings).

### Level 3 — Major Project
10. **True suspend-to-RAM.** Not present in NetBSD for `zaurus`; `pxa2x0_apm.c` only has an
    OpenBSD-ported implementation for PXA27x (C3000). On the C860 this requires: PXA255 sleep
    mode, saving/restoring W100, re-initializing PCMCIA/CF, keyboard wakeup, and Sharp boot
    loader resume vector (`PSPR`). Weeks of hardware-only debugging, ideally with a serial cable.
    Deferred in favour of items 1–2 and 5.
