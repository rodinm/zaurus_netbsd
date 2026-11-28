# SL-C860 Driver Review (Without Hardware)

What QEMU does not test (it emulates the C3000: PXA270, PXA LCD, different keyboard
and audio codec), reviewed from the NetBSD 10.2 sources (`src/sys/arch/zaurus/dev`).
Date: 2026-10-25.

## Summary

| Component | Driver | Finding | What was done |
|---|---|---|---|
| Display | `w100lcd` (ATI W100) | **Would have been rotated wrong**: W100 rotates the panel in hardware, and our X config rotated it again | `xorg.conf.c860` without `Rotate`, selected automatically |
| Starting X | `pdagui` | **Input conflict**: on the C860 the console is on the screen, so getty and X would share `ttyE0` | Desktop starts from console autologin; verified in QEMU with a glass-console kernel |
| Touchscreen | `ztp` | Compatible; shared calibration across models may be slightly off | — (test on hardware, `tpctl`) |
| Keyboard | `zkbd` | Dedicated C860 matrix, keymap and XT table — compatible | — |
| Audio | `zaudio` + WM8731 | Driver present, 8–48 kHz | Default 48 kHz hardware rate → resampling (stage 5) |
| CF disk | `pxapcic` + `wdc` | Compatible; on the C860 the card is on `pcmcia0` | MBR re-read patch (stage 2) |
| Power | `zapm` | Battery monitoring present, **no suspend** | WAPBL journal on root |

## Details

### Display: ATI W100 (`w100lcd`, `w100.c`)
- The 480×640 panel is configured with `W100_PANEL_ROTATE_CW`: the controller rotates
  the picture **in hardware**, and the driver reports `display_width = 640`,
  `display_height = 480`, pitch `0x500` (1280 bytes = 640 × 16-bit). The console draws
  without `RI_ROTATE_*`.
- In QEMU (PXA LCD, `zlcd`), the framebuffer is portrait 480×640 and only the console
  rotates (`RI_ROTATE_CW`), so `xorg.conf` has `Option "Rotate" "CW"`. On the C860
  that would produce a sideways image and extra software rotation on every frame.
- **Fixed:** the image includes `/etc/X11/xorg.conf.c860` (without `Rotate`);
  `/usr/libexec/pdagui` picks it when `w100lcd0` is present in `dmesg`.
- For X (`wsfb`), the driver provides everything needed: `WSDISPLAYIO_GINFO` (640×480,
  16 bpp), `LINEBYTES`, and `mmap` of video memory (`W100_EXTMEM_ADDRESS`).
  `GET_FBINFO` is absent — same as PXA LCD in QEMU, and X already passes tests via this path.
- Unverified: `WSDISPLAYIO_GTYPE` returns `WSDISPLAY_TYPE_UNKNOWN`; no palette ioctls
  (not needed for 16-bit); W100 video memory write speed unknown.

### Starting the Desktop with a Glass Console
- In QEMU the console is on the serial port, and `/etc/rc.d/pdagui` starts the desktop.
- On the C860 the console is the screen (`kern.consdev = ttyE0`), where getty runs
  root autologin. If an rc service started X as well, X and the shell would fight over
  `ttyE0` and keyboard input.
- **Fixed:** when the console is on the screen, rc `pdagui` does nothing, and console
  autologin runs `/usr/libexec/pdagui` from `/root/.profile` (X replaces the shell).
- **Verified** in QEMU with a temporary glass-console kernel: desktop appeared and
  keystrokes went to X (GUI test passed).

### Touchscreen (`ztp`)
- The C860 has its own interrupt and sync pins (`GPIO_TP_INT_C860`, `CCNT_HS_400_VGA_C860`).
- Calibrated coordinates are portrait 0–479 × 0–639 on all models; X rotates them
  (`Rotate CW` on the input device). Final orientation on the C860 matches QEMU —
  the same settings work for both.
- Default calibration is shared across all models and may miss slightly on the C860 →
  use `tpctl`/calibration if needed.
- Useful: **Fn + tap = right button**, **Alt + tap = middle button** (for Fallout and menus).

### Keyboard (`zkbd`)
- Dedicated C860 matrix sense pins, sticky keys, `zkbd_keydesc_us_c860` layout and
  `xt_keymap_c860` table for the raw mode used by X. Compatible.
- Check on hardware: Fn combinations, OK/Cancel/Home keys, Japanese keys.

### Audio (`zaudio`, WM8731)
- `zaudio` attaches `wm8731_zaudio.c` when `ZAURUS_ISC860` is true; formats: 16-bit
  stereo, 8/11.025/16/22.05/44.1/48 kHz.
- Default hardware rate is 48 kHz (`audio0: … 48000Hz, blk … (10ms)`): MP3 (44.1 kHz)
  and games (22 kHz) would be resampled in software by the kernel, plus 100 interrupts/s.
  At 400 MHz this is noticeable — set the hardware rate and `hw.audio0.blk_ms` per game.
- Any "WM8750" label in `pda_home` or the player is C3000-specific and should be updated.

### CF and Booting
- On the C860 the single CF slot is `pcmcia0` → `wdc0` → `wd0`; `ZAURUS_C860` mounts `wd0a`.
- Partition layout matches what `zboot` expects (stage 2). The MBR re-read patch protects
  against an empty first read after PCMCIA power-up (observed in QEMU).
- `reboot` loads `/netbsd` via `kloader` without returning to the Sharp ROM (later
  removed on C860 in favour of `zaurus_c860_poweroff`).

### Power
- `zapm` (battery, APM interface) is present, **no suspend** — the device must be
  powered off (`halt -p`). Against sudden power loss: root uses WAPBL journaling, and
  the FAT partition is checked with `fsck_msdos -p` at boot.

## Hardware Checklist (Added to `docs/HARDWARE_BOOT.md`)
1. Picture is not rotated or doubled (640×480 landscape desktop).
2. Stylus taps hit the intended spot; Fn + tap opens the context menu.
3. Keyboard works in X and terminal; Fn keys work.
4. Audio plays without stuttering.
5. `dmesg` in logs shows: `w100lcd0`, `zkbd0`, `ztp0`, `zaudio0 … WM8731`, `wd0`.
