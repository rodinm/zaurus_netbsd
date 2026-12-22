# First Boot on the SL-C860

Step-by-step instructions and checklist for testing the image on real hardware
(stock Sharp firmware, 2 GB CF card).

## Requirements
- Sharp Zaurus SL-C860 with stock Sharp firmware, charged or on A/C power.
- 2 GB (or larger) CF card and a card reader for Mac.
- Image `images/zaurus_cf.img` (or `images/zaurus_cf_public.img`, built by `./scripts/02_create_image.sh`).
- A terminal in the Sharp firmware. If none is in the menu, install a terminal package
  (e.g., `qpe-terminal` / `embeddedkonsole` as an `.ipk`).

## 1. Writing the Image to the CF Card (Mac)
Writing overwrites everything on the card, including saved games. To back up saves,
run `tar -czf /exchange/saves.tgz -C /games saves` in a NetBSD terminal before shutting
down, copy `saves.tgz` from the card to your Mac, and after writing the new image
place `saves.tgz` into `inbox/` on the **ZAURUS** volume: it will be unpacked into
`/games/saves` on the next boot (logged in `logs/<boot>/inbox.txt`).

1. Insert the card into the reader and find its disk number:
   ```bash
   diskutil list external
   ```
   Look for the ~2 GB entry, e.g. `/dev/disk4`. **Double-check the number:
   writing to the wrong disk will erase it.**
2. Unmount the card's partitions and write the image (`rdisk` is much faster):
   ```bash
   diskutil unmountDisk /dev/disk4
   ```
   ```bash
   sudo dd if=images/zaurus_cf.img of=/dev/rdisk4 bs=4m
   ```
   ```bash
   diskutil eject /dev/disk4
   ```
3. Afterwards macOS will mount the **ZAURUS** (FAT) volume — this is normal; macOS
   cannot read the second (NetBSD) partition.

## 2. Booting

### Without a Terminal (if Sharp firmware has no Terminal app)
The card (`Documents/Install_Files`) contains `.ipk` packages for the stock package manager:
1. Settings (設定) → **Add/Remove Software** (ソフトウェアの追加/削除) → install `netbsd-boot_1.1_arm.ipk` from the CF card.
2. Applications (アプリケーション) → tap **NetBSD**: NetBSD boots in a few seconds.
3. If the icon does nothing (insufficient root privileges), install `netbsd-boot-now_1.1_arm.ipk`:
   NetBSD will boot 5 s after installation finishes. For subsequent boots, remove and
   reinstall it there. Details are logged in `logs/netbsd-boot.log` on the card.

### Autoboot
`netbsd-autoboot_1.1_arm.ipk`: boots NetBSD on every power-on when this card is inserted.
Since 1.1, boot runs from `/etc/rc.d/rc5.d/S07netbsd` right after PCMCIA (`S06pcmcia`),
before networking, USB and Qtopia (1.0 ran later from `qpe.sh`). Installing 1.1 over 1.0
removes the old line from `qpe.sh`; uninstalling the package removes `S07netbsd`.
- To stay in Sharp firmware: power on without the card (waits up to 10 s for a card;
  continues immediately if the slot is empty) or place an empty file named `NOAUTO` on
  the card.
- `logs/netbsd-boot.log` records the time from Sharp kernel start to `zboot` (`uptime … s`).

### With a Terminal
1. Insert the card into the Zaurus CF slot. Sharp firmware mounts the FAT partition at `/mnt/cf`.
2. Open the terminal and become root:
   ```
   su
   ```
3. Run the boot loader:
   ```
   cd /mnt/cf
   insmod -f zbsdmod.o
   ./zboot
   ```
   If `./zboot` fails to execute (card mounted `noexec`):
   ```
   cp /mnt/cf/zboot /mnt/cf/zbsdmod.o /tmp
   cd /tmp && insmod -f zbsdmod.o && ./zboot
   ```
4. On [W33 cards](RELEASE-W33.md), the wrapper tries `netbsd.w33` on FAT.
   A fresh card allows one extra attempt for the resize reboot. On subsequent
   failures it falls back to W21. To use the original interactive loader,
   copy `zboot.bak` to /tmp, make it executable and run it with zbsdmod loaded.
   The original `zboot` loads `hd0a:netbsd` after a few seconds. At its prompt you can also type:
   - `boot hd0a:netbsd -s` — single-user mode (for diagnostics);
   - `boot path:/mnt/cf/netbsd` — fallback kernel from the FAT partition.
5. **First boot** grows the NetBSD partition to the full card and powers off (rebooting
   on the C860 powers off: `kloader` hung there and was removed). Power on again — the
   second boot enables the FFS WAPBL journal.

`-f` is required on the C860: `zbsdmod.o` was built for Sharp's 2.4.20 kernel (C3000),
while the C860 runs 2.4.18 (`2.4.18-rmk7-pxa3-embedix`), so without `-f` it reports
`kernel-module version mismatch`. On C860 firmware the CF card is mounted at
`/usr/mnt.rom/cf` (`/mnt/cf` is a symlink to it).

## 3. First-Boot Checklist

Note how far it gets. If something goes wrong, take a photo of the screen.

| # | What to check | Expected result |
|---|---|---|
| 1 | `insmod -f zbsdmod.o` | No errors (kernel-module version warning is normal) |
| 2 | `zboot` sees the card | `hd0` appears in the disk list, NetBSD partition found |
| 3 | Kernel starts | `NetBSD 10.2 (ZAURUS_C860)` messages appear on screen |
| 4 | Display | `w100lcd0` driver, readable text, correct landscape orientation (not sideways) |
| 5 | CF disk | `wd0 at atabus0`, `root on wd0a`, no `cannot mount root` |
| 6 | First boot | `Growing wd0 MBR partition`, `Resizing /`, then power off |
| 7 | Shell / login | `zaurus-c860#` prompt (or direct desktop autologin) |
| 8 | Keyboard | Letters, digits, Shift, Fn, arrow keys match their labels |
| 9 | Desktop | `pda_home` dashboard appears |
| 10 | Touchscreen | Stylus taps land at the touched point; Fn + tap = right click; no mouse cursor arrow (X runs with `-nocursor`) |
| 11 | Audio | Audio & Media → test audio plays cleanly |
| 12 | Game catalog | Card 1 opens the list (Doom, NES); arrows, Enter, stylus tap |
| 13 | Doom | Launches, controls work, returns to catalog on exit |
| 14 | NES | Runs smoothly, clean audio; F5 or `5` saves, F8 or `8` loads, Cancel (Esc) or `Q` exits; `SAVE` badge appears in catalog |
| 15 | Power off | `poweroff` (or holding the power key for 1 s) turns the device off; `reboot` also powers off |

## 4. Logs
After booting, power off (`poweroff`, see item 15), insert the card into your Mac and
open **ZAURUS** → `logs/`. Each boot gets its own `NNNN-date` folder:

| File | Contents |
|---|---|
| `dmesg.txt` | Hardware detected by the kernel |
| `selftest.txt` | Display, keyboard, touchscreen, audio, memory, swap, disk space (45 s after boot) |
| `rc.txt` | System boot output; elapsed seconds from kernel start after each `rc.d` script |
| `boottime.txt` | X start, X ready, desktop on screen (seconds from kernel start) |
| `update.txt` | Files replaced from `inbox/update/` (if any) |
| `Xorg.0.log` | X server startup log |
| `messages.txt`, `pdagui.log` | System log and desktop output (saved on shutdown) |
| `games.log` | Output of games launched from the catalog (errors, NES fps) |

If a boot stops before FAT is mounted, no logs will be saved — take a photo of the last
lines on screen.

## Keys and Power (C860, since 2026-10-26)
- **Fn+1 / Fn+2** — volume −/+, **Fn+3 / Fn+4** — brightness −/+ (work everywhere, including inside games).
- **Power button**: short press toggles the screen off/on (NetBSD has no suspend), hold 1 s to power off.
- **Status** card on the desktop: battery and A/C status, volume and brightness −/+ buttons.
- **Battery**: NetBSD reports charge and **charges** from A/C (since 2026-10-27): orange LED
  lights while charging, Status shows `charging`, then `full`. If charging fails (`error` or
  LED stays off), charge in Sharp firmware and inspect `sysctl hw.zapm` in `selftest.txt`.
  Below ~5% without A/C, the system powers off automatically (30 s countdown window; plugging
  in the charger cancels it).
- **320×240 mode for games**: run `qvgatest` in a terminal — shows a 5 s test pattern (white
  border, colour bars, checkerboard, red diagonal), then restores the desktop. If the screen
  stays garbled, power cycle the device.
- **Hinge sensor**: run `hingetest` in a terminal — steps through six positions (open, swivelled,
  tablet, back, closed, open): 5 s to switch, 10 s recording; keep closed while counting to 20.
  Saves results to `hinge.txt` on FAT.
- **Tablet mode** (since 2026-10-28): fold the screen face-up — after ~1 s the desktop
  switches to portrait (2×3 cards). Side jog wheel selects a card, side OK opens it, stylus
  tap also opens. If upside down, tap **TURN 180** at the bottom (saved in `/root/.pda_portrait`).
  Keys under the screen are disabled in tablet mode (except side buttons and power). Apps
  launched from the desktop (terminal, games) stay landscape. Closing the lid turns off the
  screen and disables touch; opening turns it back on.

## 5. Transferring Files from a Computer
Place files on the **ZAURUS** FAT volume in `inbox/`:
- `*.nes` → moved to `/games/roms`;
- `*.wad` → moved to `/games/doom` (lowercased);
- `fallout1/`, `fallout2/` folders → moved to `/games/` (with Zaurus configs applied).

On the next boot NetBSD moves them and logs what was moved in `logs/.../inbox.txt`.
The FAT partition is 64 MB, so transfer large files in parts (or via SD card).

### Updating Without Rewriting the Card
`inbox/update/` mirrors the root tree: `inbox/update/games/nes/nes` replaces `/games/nes/nes`,
and `inbox/update/netbsd` updates the kernel (effective on the next boot). On boot, each
file is written alongside and atomically renamed over the old one (preserving ownership and
permissions; new executables get `755`). Backups go to `/var/backup/update-<date>/`
(last 5 updates kept), logged in `logs/.../update.txt`. Saves and settings are untouched.
To roll back the last update: create an empty file `inbox/rollback` (removes newly added
files from that update and restores backups).

See `docs/C860_REVIEW.md` for why these checks exist and what was verified from kernel sources.
