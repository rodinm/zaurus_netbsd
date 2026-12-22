# Power Management on the SL-C860 under NetBSD 10.2

Reviewed from NetBSD 10.2 sources (`src/sys/arch/zaurus`, `src/sys/arch/arm/xscale`),
2026-10-25. Power draw can only be measured on real hardware: QEMU does not model power.

## W33 Stable on the C860

The [W33 build and rollback instructions](STR.md) cover the daily CF
kernel. Short Power, closing the lid and inactivity start battery-only
suspend with periodic RTC checks. Leave SD out. Open the lid and press
Power to wake. The sleep shutdown timer defaults to off for W33 only.
Use C, 5, T to select a timer. The separate idle shutdown outside suspend
and the low battery policy remain active. W32 passed the eight-hour
hardware test. On the C860, Files and Terminal retained their state across
W33 suspend. One rapid close/open left the screen white until Home.
The updated kernel increments `hw.zkbd.reopens` on debounced lid openings.
The idle daemon requests a repaint even if both edges occurred between
polls. Check `pda_idle.log` for `missed=1` after shutdown. This mitigation
still needs a physical check.

## C860 power checks (2026-12-15)

On hardware, AC detection and the orange LED followed the adapter after
correcting GPIO1. See [the trace and wake checks](STR.md#диагностика-адаптера-на-c860).
When Eco or Max is enabled and the display is lit on AC, the idle daemon
checks APM every five seconds for an unplug. It retains the minute interval
on battery. A change of power source updates the policy and power log.
Actual energy savings and the full charging cycle still need device measurements.

## Experimental suspend (2026-12-14)

See [STR.md](STR.md) for the separate Boxer and spitz kernels. The manual
CP14 experiment is excluded from production builds. The spitz test exercises
physical resume without Sharp ROM. Only the C860 STR kernel supplies the button interface for automatic suspend.
Power and RTC wake have been observed on C860. Lid opening alone did not wake it.
The new automatic policy still needs hardware testing. See [STR.md](STR.md).

## Lid, desktop and battery accounting (2026-12-14)

The kernel already debounces the hinge and gates display and input. Userland
uses `hw.zkbd.position` (0 open, 2 tablet, 3 closed). In a QEMU snapshot the
test override is `/var/run/pda_position`. No sensor defaults to open. The
launcher and Settings skip status redraws when closed. The game catalog
creates a child process group per launch and waits on NOTE_EXIT with a
one-second lid check. SIGSTOP and SIGCONT target that group only. No game
state is serialized. Other applications and the music player keep running.
Short lid changes may be missed between polls. Test audio recovery on hardware.

Opening restarts the idle budget. Closing forces the backlight off even if
screen timers are disabled. Idle shutdown still applies while closed, with no
visible warning until opened. Music exempts idle shutdown, not critical battery.
The existing critical battery and charger logic is unchanged.

Home records a card ID and Files records a path on tmpfs. At clean shutdown,
`exchange_stop` writes a private record to `/var/db/pda-session` even if the
FAT mount failed. Terminal queries the tmux server for the number of windows
with a three second timeout. R opens a fixed action from cards 1–5, never
shutdown. Missing folders fall back to /games. No command, shell history,
game state or track position is replayed. Restoring Terminal creates up to
eight fresh shells. The saved record remains until replaced or cleared.

`pda_idle` samples on a monotonic 60-second deadline and logs display and
hinge changes to `/tmp/pda-state/power.csv`. Display transitions use the latest
APM sample. Two rotating 128 KiB segments bound RAM use. The recorded display
state is the daemon's intended state, not a light sensor. AC and percent use
-1 for unknown. Raw channels use -999 if unavailable. Monotonic uptime is
separate from wall time. An AC transition, missing percent or a gap over
90 seconds resets the discharge estimate. It is not a current measurement.
On clean shutdown the boot directory receives power.csv, power-prev.csv if
present, and battery.txt. Unexpected power loss discards unexported samples.

## Hardware bring-up gates

1. Run `make power-audit` on the build host. Keep build/c860-power-audit.json
   with the tested kernel. Run `pda-power prepare` on the device and save the
   output with its boot logs. Check the kernel hash, battery, CF layout, mount
   points and recovery path. Symbol presence does not prove working callbacks.
   Use a separate CF, recovery kernel and serial console for kernel experiments.
2. Baseline on battery at fixed brightness and comparable initial charge.
   Record 30 minutes each of Home, closed lid, closed lid with music, and a
   paused game. Repeat with Eco off. Keep automatic shutdown longer than each
   run, retain critical shutdown, and check actual current with instrumentation.
   Confirm playback, paused game, lid reopen, tablet switch and CF reads.
3. Suspend experiment on a separate kernel. First prove device quiesce and
   resume without entering PXA sleep. Inspect CF root, W100, WM8731, zkbd,
   ztp, timers, RTC and charger callbacks. Only then test a verified Sharp
   resume vector and wake sources. Stop at a missed wake, filesystem errors
   or charger anomaly. Require repeated cycles on battery and AC.
4. Frequency experiment separately. Establish PXA255 clock and SDRAM timing
   constraints, boot at stock settings, validate one reversible transition
   at a time. Compare memory tests, CF checksums, display, audio, timing and
   current against stock. Never persist an experimental frequency at boot.
5. Hibernation starts with a disposable disk image. Specify an independent
   storage extent outside root and swap without moving the zboot root start.
   Test size bounds, kernel identity, corrupted and interrupted writes, and
   one-shot invalidation before any RAM restoration. A stale or incomplete
   image must cold boot. No production partition changes are made here.

## Battery Eco (2026-12-13)

Settings persists `battery_eco` in `/etc/pda_idle.conf` and reloads the daemon.
New images enable it. Upgrades without this key preserve previous behavior.
On confirmed battery power the daemon caps enabled dim/off timers at
15/60 s (1, Eco) or 10/30 s (2, Max). Zero keeps ordinary timers.
The daemon publishes its effective policy to /tmp/pda-state/policy and the
backlight state to the X root property _PDA_BACKLIGHT_OFF. This is a software
request, not an electrical measurement. Home and Settings skip status polling
when dark. Clock keeps timers and alarms but skips drawing and time zone reads.
Closed-lid idle time advances on CLOCK_MONOTONIC without querying the X server
until the lid opens. Opening restarts the idle budget. The B summary uses the
latest policy and the available sample history. CSV format is unchanged.
AC or unknown power state uses the configured timers. Disabled timers stay
disabled. The idle shutdown timeout is unchanged. Battery checks run at
startup and use a 60 s CLOCK_MONOTONIC deadline independent of RTC changes.
`make test-policy` tests scheduling with synthetic power states.
`make test-power PROFILE=public` drives Settings and screen wake in QEMU.
Actual current and hardware sleep/resume require a C860.

## Current State

| Mechanism | Status on C860 | Source |
|---|---|---|
| CPU idle | **Works**: kernel puts CPU to sleep when idle (`cpu_idle` → `xscale_cpu_sleep`, PXA idle mode) | `arm/xscale` |
| Sleep (suspend/standby) | **Stock kernels only**. `zapm_set_powstate` for STANDBY and SUSPEND are `/* XXX */` stubs | `zaurus/dev/zapm.c` |
| Battery, charging, A/C | Since 2026-10-26 `zapm` reports battery (MAX1111), A/C and lid (`apm`, Status card; verified on C860 2026-10-27). Since 2026-10-27 **charging** is implemented (awaiting hardware verification; `patches/kernel-zaurus-c860-keys-power-battery.patch`) | `zapm.c` |
| MAX1111 battery ADC | On C860: channel 4 = battery voltage, 2 = temperature (GPIO 21 = 1), 6 = A/C voltage | `zssp.c`, `zapm.c` |
| Backlight & brightness | Works via `wsconsctl` (`display.backlight`, `display.brightness`), though C860 uses the C3000 table marked `/* XXX: Is this okay for C7x0/860? */` | `lcdctl.c` |
| WM8731 audio codec | **Works**: enters standby when no audio is playing | `wm8731_zaudio.c` |
| CPU frequency scaling | **Not available for PXA255**: frequency scaling exists only for PXA27x | `pxa2x0_apm.c` |
| Power button | Since 2026-10-26: short press toggles screen off/on; hold 1 s → `sysmon` → `powerd` → `shutdown -p` | `zkbd.c` |
| Power off | **Since 2026-11-03 (untested on C860)**: `halt -p` (and 1 s power button hold) turns off backlight and green LED and triggers watchdog reset — `zaurus_c860_poweroff()`, `patches/kernel-zaurus-c860-poweroff.patch`. With green LED off, the Sharp boot loader halts instead of starting the ROM; power key boots again (same as Linux `corgi_poweroff()`). Earlier 2026-11-02 PXA255 sleep with `PSPR = 0` failed to wake on 2026-11-03 after idle poweroff (required removing the battery) | `zaurus/zaurus/machdep.c` |
| Userland apps | The launcher checks position and skips status redraws with the lid closed. cron, networking and unused daemons are disabled | `apps/pda`, `rc.conf` |

The largest power consumers on the C860 are the screen backlight, the CPU, and the CF card.
Because suspend-to-RAM is absent from stock kernels, power saving relies on turning off the backlight when idle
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
    Manual prototype in experimental/str. Hardware validation is pending.

### Launcher idle comparison · 2026-12-15

A 20-second guest sample with the simulated lid closed and no child apps
showed 20 voluntary context switches in pda_home on 8d0e8e8 and 1 with
the display notification change. This single measurement covers one process.
It cannot estimate total CPU wakeups, device current or battery life.
Home retains a one-second child reap check with apps open.

To repeat, build the guest probe with
`scripts/cross-cc.sh -O2 tests/power_switches.c -o build/switch`. Put
`switch` on the FAT of a disposable snapshot and start the desktop.
Run these commands on the QEMU serial console only, with no foreground apps.

```sh
cp /exchange/switch /tmp/sw
chmod 755 /tmp/sw
echo 3 >/var/run/pda_position
sleep 4
pda-power
/tmp/sw $(pgrep -x '(.*/)?pda_home' | head -1)
echo 0 >/var/run/pda_position
sleep 2
pda-power
```

For hardware, compare identical brightness and workloads on the same
battery. Test Max, Eco and Off separately. Confirm AC detection, lid wake,
audio, timer alarms and critical battery handling before release.

## C860 field report and time accounting

The device showed four completed STR cycles and a last sleep of 608 seconds.
The screen showed Eco, 300 s idle and 3 s lid settings. It did not identify
the trigger or measure sleep current. The 55% reading is a single sample.

The uptime in pda-power is the latest sampled CLOCK_MONOTONIC value, which
excludes STR on this kernel. A wall-clock delta differing from the monotonic
delta by more than two seconds breaks the drain estimate. This prevents
charging awake time for a long sleep or a manual clock change.

### Automatic sleep history

Run `pda-power` for the last decision and session summary. Use
`pda-power sleep` for the CSV. Each row combines RTC maintenance cycles
until the daemon stops re-entering sleep. The duration sums time asleep.
The trigger is Power, Lid or Idle. Wake is the final hexadecimal mask.
The temporary log restarts at 64 KiB and is exported to the boot log
directory on FAT during clean shutdown. Manual kernel tests are separate.

For an overnight baseline use VGA on battery, save work and close the lid.
Open it in the morning, press Power and capture both reports before shutting
down. Repeat at comparable initial charge. A rate appears for the last
session after at least an hour with battery-only samples and a drop in
reported percentage. Gauge rounding and recovery can skew short runs.
Compare several nights before changing defaults.

STR saves and restores CKEN peripheral gates. Dynamic PXA255 CPU clock
changes require separate validation of clock and memory timing, CF I/O
and audio on hardware. This build leaves the CPU frequency unchanged.

### Games and display timers

While the catalog waits for a game, it holds a shared lock in tmpfs.
With the lid open, pda_idle treats this as activity even without X events.
This also covers demos and pause screens. Exit the game to resume idle
timers. Closing the lid, pressing Power and the empty battery warning
remain available. Launching a binary directly bypasses the catalog.
Run `python3 -m tests.game_activity` to check lock release in QEMU.

### C860 battery readout

The desktop shows CHG during charging, AC ! on a charger error and AC end
when charging stops (including the driver timeout). The ADC voltage under
charge is unsuitable for estimating remaining capacity. After unplugging,
allow 90 seconds for settling. A 100% reading on battery needs 180 seconds
of sustained readings. The desktop limits upward recovery to one percentage
point per minute. Drops and low readings are reported immediately.
These are display heuristics. APM, power.csv and kernel protection retain
raw estimates. Run `make test-policy` and optionally replay recorded data
with `build/test-battery /path/to/logs/*/power.csv`.

### SL-C860 sleep calibration capture

The W6 follow-up diagnostic kernel (netbsd.cal) publishes the raw MAX1111
battery sample already used for the mode 3 check in hw.str.preflight_adc.
It is the last preflight value, not a live voltage. The 189 ADC and 40%
guards are unchanged. pda_idle logs the start timestamp, cached ADC, fresh
ADC and cached APM percentage in pda_idle.log after each automatic attempt.
Ignore negative readings (-999 on kernels without this sysctl). Pair each
successful preflight with the following STR elapsed and wake lines. A failed
attempt is not a sleep interval. The log spans boots, so use the latest run.

After unplugging, leave the desktop idle with the lid open for 3 minutes.
Close the lid for 60–90 minutes, wake with Power, wait 3 minutes, then shut
down normally. Compare preflight ADC at successive RTC wakes and power.csv
after settling. APM polls every 60 awake seconds and can lag through several
RTC cycles. pda-power skips 90 seconds after gaps for the awake rate and
does not infer sleep drain from cached APM endpoints. Neither series measures
current or usable mAh. Avoid changing the discharge curve from one session.
