# reTTYx Z860 — user guide (Sharp Zaurus SL-C860)

The reTTYx Z860 splash appears for up to 1.5 seconds when X11 starts. Tap or press a key to skip it. Run `touch /etc/rettyx-nosplash` to disable it at the next X11 startup. Remove the file to restore it.

NetBSD 10.2 with a handheld desktop: games (Doom, Fallout, NES), files, a terminal,
music. The CF card has a FAT partition "ZAURUS" (readable on a Mac or a PC) and a
NetBSD partition. How to prepare the card and start NetBSD from the Sharp firmware:
`docs/HARDWARE_BOOT.md` (in Russian; the short version is in `README.md`).

## Turning it on and off
- **Start**: the "reTTYx Z860" icon ("NetBSD" in older versions) in the Sharp firmware (or automatically, if
  `netbsd-autoboot` is installed). The desktop appears in about 30–40 s.
- **Power off**: card 6 "Power" then Y, or hold the power button for 1 s. The backlight
  goes dark first, and a few seconds later the device is off.
- **Turning it on again**: the power button. The Sharp firmware starts first, then
  NetBSD (by itself with `netbsd-autoboot`, otherwise from the icon).
- **On W33**, leave SD out and use battery power for sleep. Press Power briefly to suspend. Open the lid and press Power to resume. The standard rescue kernel only blanks the screen.
- **When idle**, the screen dims, then goes dark, then the system powers off. The times
  are set in Settings. 30 s before powering off a warning appears: touch the screen or
  press a key to cancel. While music plays (`pda_player`) the system stays on.
- **Charging** works under NetBSD too. The line above the cards shows it ("chg" —
  charging, "AC" — on mains power).

## Keys
| Keys | What they do |
|---|---|
| Side jog | volume with keyboard open, Up/Down in tablet mode |
| Fn + side jog | brightness |
| Side OK / Cancel | Enter / Esc |
| Fn+1 / Fn+2 | volume − / + (everywhere, games too) |
| Fn+3 / Fn+4 | brightness − / + |
| power button | short press — screen, 1 s — power off |
| Cancel | Esc: back, leave a program |
| stylus | left mouse button |

**Desktop**: 1–6 open the cards, arrows select, Enter opens. Or just touch a card.

## Desktop 3.2

- Press **S**, **/** or tap the magnifier on the desktop. The empty search shows up to six recent documents and your apps. Type an app, file, book or game name, or search note text. **Tab** switches input language. Use arrows and **Enter** to open a result and **Ctrl+Q** to close search. Games open in the catalog for confirmation.
- Search scans Books and Documents on CF, SD and in /root when opened. It holds up to 1024 entries including up to 256 recent notes.
- Select one of the first four Home cards and press **E** to replace it. Apps already on Home swap places. Hold an app card for just over half a second and release for its menu.
- Press the physical **Home** key to minimize an app to the desktop.
  Press Home again for Running and select a window to resume it.
  You can minimize the game catalog. Exit a running game before switching.
- The top right controls **−** and **×** minimize and close the window.
  Pause full-screen video to reveal them.
  In Terminal, **×** closes the current tab.
- In Running, tap **×** on a card or select it and press **X**.
  Press **Y** to confirm or **N** to cancel. Personal, Pen and Pocket Unix
  return to the editor if there are pending edits. **S** saves and closes,
  **D** discards and **N** or Esc resumes editing. A failed save keeps the
  window open. Pocket Unix saves all modified tabs and creates a .bin copy
  for HEX changes. Save manually in games and programs inside Terminal.
  Closing Terminal can leave tmux running. Type `exit` to end a shell in a tab.
- **Ctrl+Tab** shows open apps with previews captured when switching. Games and direct video retain icons.
- The desktop reports SD mount changes, SD transfer completion, power changes and low battery. After **Power → Shut down**, wait for power off before removing the CF card.
- A new terminal session displays the reTTYx Z860 greeting and tab shortcuts.

## Control center

Press **C** on the desktop or tap the reTTYx Z860 logo. Use Tab, 1–5 or the
stylus to switch panels. Q returns to the desktop.

1. **Control**. Up/down selects volume, brightness, battery profile or
   wallpaper. Left/right changes the value. Normal, Eco and Max affect
   display timers on battery. Configure sleep timers in Settings.
2. **Monitor**. CPU usage appears after two samples. RAM includes cache.
   CF shows free space on the root filesystem. Use left/right to page
   through processes by resident size. Shared pages can appear in several rows.
3. **Session Manager**. Enter resumes an app. X requests closure, Y confirms and N
   cancels. Save first. Terminating a process group can lose unsaved work.
   A detached tmux server can retain the session. Tap Running twice to
   reach this list. System processes are read-only.
   Press **S** to replace the saved list with the current apps. **R** shows
   the saved set and **L** shows live windows. Select an app and press **Enter**
   to reopen it or switch to its existing window. Files remembers its last
   folder. Terminal remembers up to eight tabs. Commands, unsaved edits, RAM
   and Power Lab runs are excluded. Shutdown saves the last app separately.
4. **About**. Desktop version, NetBSD kernel, processor, display and sleep
   count when supported.
5. **Power Center**. Tap the battery or press **C**, then **5**. Left/right
   sets the battery profile. Timers show effective delays in seconds (0 disables
   a timer). Supported kernels report sleep cycles, last duration and wake source.
   The plot shows up to 60 APM charge estimates on one power source.
   **Enter** opens Settings and **B** opens Power Lab.

The CF mark highlights wd0 activity over the last desktop sampling interval
(about two seconds). Always shut down before removing the card.

## Personal and switching apps

Tap the date for Calendar, the battery for Power Center or the time for
Clock. Portrait mode hides the date. Running (Apps in portrait) shows the
number of open apps. Tap a card with a mint underline to resume its window.

Tab cycles pages, P opens Personal, Q returns home. F or the plus on a card
pins or unpins a card in Favorites. A star marks pinned apps. Tools 3 changes launcher and Personal language, Tools 4
toggles the theme. Reopen existing windows to pick up changes. Ctrl+Tab shows up to six running apps. Exit games first. Save drafts
before powering off.

Personal 1–6 open Notes, Calendar, Tasks, Contacts, Calculator and Clock.
Tools 1 opens Expenses with a monthly total and three leading categories.
N adds a record, digits open rows, Tab changes fields, Enter saves, Esc
cancels, Q closes the list. Fields allow 1023 bytes with append and backspace.
Use EN/RU to switch input, Copy and Paste for whole fields. Search with /
including folder names. Cyrillic search is case sensitive. Use YYYY-MM-DD.
For recurring tasks enter a due date and a 1–365 day interval. Checking
a task advances its due date. Contact birthdays appear in Calendar.
Calculator uses radians and left-to-right evaluation. Tap Stopwatch to
select Timer. Clock must remain open on an awake device for the one-shot
alarm and timer. The X bell may be silent.

Use `pda_personal --export-vcf > /exchange/contacts.vcf` or
`pda_personal --import-vcf < /exchange/new.vcf` for basic UTF-8 vCards
(FN, first TEL and EMAIL, ISO BDAY). Import appends without deduplication.
Back up with `sqlite3 /var/db/pda-personal.sqlite ".backup /exchange/personal.sqlite"`.
Anyone with the card can read the backup.

## Desktop
1. **GAMES** — the game catalog (below).
2. **Files** — keys 1–6 open Games, ROMs, Saves, Exchange, SD and /root.
   Tap **−** at the top right to keep the current folder and selection.
   Open Files again to resume. **Cancel** or **×** closes the window.
   Use the arrows to select, Enter to open a folder or view a file, Left to go
   up and Q to leave. With the stylus select a row and tap Open. S sorts by
   name or size, H toggles hidden files and R refreshes. The list shows up to
   1024 entries. **Manage** or M opens nnn here for copying, moving and renaming.
   In nnn use `?` for help and `q` to return. For bookmarks press `b` followed by
   `g`, `r`, `s`, `e`, `d` or `h`.
3. **Terminal** runs ksh as root in the reTTYx Z860 terminal. Tap a tab to select it.
   **+** opens a tab and **−** minimizes the entire window. **×** asks
   before closing the active tab and stopping its jobs. Choose **Y Close**
   to confirm or **N Cancel** to go back. Run `RETTYX_TERM=xterm pda-term` from a console with
   DISPLAY set to use the previous client. Files still uses xterm for viewers. Tab completes commands and paths or lists matches.
   Ctrl+T opens a tab, Ctrl+N and Ctrl+P switch tabs. Alternatively type
   `new`, `next` or `prev` and press Enter. Type `files` for nnn and `exit`
   to close the current tab. Closing the last tab returns to the desktop.
   Tap a size on the card or press T on the desktop to switch between
   7×14 (90 columns), 9×18 (70, default) and 10×20 (63). The viewer and nnn use the same saved size.
4. **Media**. Choose Music (1), Playlist (2), Photos (3) or Video (4).
   Add MP3, WAV, XM, MOD, S3M or IT under music on CF or SD. Use cover.jpg
   or cover.png for artwork. F toggles playlist membership. Space pauses,
   N/P change tracks and S stops. Home or Ctrl+Tab leaves playback running.
   Use the Media card for pause and next. Q exits. Add JPEG, PNG or BMP
   up to 2.4 MP under Photos. Enter zooms and Space toggles slides.
   Convert movies with audio on a Mac using FFmpeg and
   `python3 tools/prepare_media.py movie.mp4 film.zav`. Put ZAV files in
   Video on SD (about 90 MiB/min). Space pauses and Q exits.
5. **SETTINGS** — the − and + buttons on the card change volume and brightness.
   Touching elsewhere on the card, or key 5, opens Settings.
6. **Power** — confirm with Y or the Shut down button. Q or Cancel goes back.

If the X server or the desktop exits, it starts again by itself.

## Settings
Up/down choose a line, left/right change the value. With the stylus: the arrows above
and below the digits of the date and time, the − and + buttons on the other lines.
Leave with Cancel (Esc), Q or BACK. There is nothing to save: every change takes
effect and is written at once, except the time.
- **Date and time**: the digits change at once, while the system clock is set in one
  step — 1.5 s after the last key press, or when you leave Settings. The time is written
  into the device's clock and survives a restart. Changing the hour or the minutes sets
  the seconds to zero.
- **Time zone** — `/etc/localtime`, UTC on the public image. NetBSD keeps UTC in the
  device's clock, as Linux does. If the Sharp firmware shows a time a few hours off after
  NetBSD, set the same time zone in the Sharp firmware.
- **Brightness** is kept until the next start: at once when changed here or with − and +
  on card 5; after Fn+3/Fn+4 — when the screen dims while idle, or at power off.
- **Volume** is kept at power off (card "Power", the power button, when idle). If
  the battery is pulled, the next start has the volume from before.
- **Dim screen after / Screen off after / Power off after** — when the screen dims, when
  it goes dark, when the system powers off. "Never" — never. The values are written to
  `/etc/pda_idle.conf` at once.

## Tablet
Fold the Zaurus with the screen up, and the desktop, the catalog and Settings turn to
portrait. In this position the keyboard under the screen does not work, only the
buttons on the side: joystick up/down selects, OK opens (in Settings it increases the
value), Cancel goes back. If the picture is upside down, select Tools → Rotate. The choice is remembered. A closed lid turns the screen off.

## Games
The catalog shows Doom, Fallout and all NES games in `/games/roms`. Favourites come
first (F, or touch the right end of the line), then recent games, then the rest. A SAVE
mark — the game has a saved game. A grey line — the game's data is missing: the bottom
line says what to add.
- **All (V)** changes the default. **Game (G)** cycles the selected title through
  Classic, Performance, Smooth, Auto and back to All. NES settings follow the ROM path.
  On normal exit Doom, NES and direct SDL output report the display path, FPS,
  mean frame interval and 95th percentile. Gaps over 500 ms are excluded and
  counted separately in the log. The header shows the
  selection saved in `/games/.state`. **Classic** is the default. **Performance** tries
  320×240 with panel doubling. **Smooth** tries two pages on the experimental W100 kernel.
  **Auto** uses one page only after the new driver verifies the chip. Games keep their
  normal output when QVGA is unavailable. Fallout stays at 640×480. Quit QVGA games before sleep until you have verified the experimental kernel.

The updated `pda-power` shows the last automatic sleep trigger, wake source
and duration. Run `pda-power sleep` for history. Press Power after opening the lid.
- **Catalog keys**: up/down — choose, left/right — pages, Enter — play, F — favourite,
  Cancel or Q — back. With the stylus: touch a game, touch it again to play.
- **Doom**: the public image comes with Freedoom: Phase 1, free game data for the Doom
  engine. For the original shareware episode, put `doom1.wad` into `inbox/` on the FAT.
  Arrows or WASD, X or Ctrl — fire (a stylus tap too), space — open, Shift — run, 1–7 —
  weapons, Esc — menu. Saves are in `/games/saves/doom` (`/games/saves/freedoom` for
  Freedoom).
- **Fallout**: your own copy of the game's data — `master.dat`, `critter.dat` and the
  `data` folder from the CD — goes into `inbox/fallout1` on the FAT. At the next start it
  moves to `/games/fallout1`. The stylus moves the cursor, a tap clicks, the Menu key
  under the screen is the right button (switches between the walk and action cursors).
- **NES**: Z — B, X — A, space — Select, Enter — Start, arrows — the D-pad, A and S —
  turbo B and turbo A. 5 (or F5) — save, 8 (or F8) — load, Cancel or Q — back to the
  catalog. Your games: `*.nes` files in `inbox/` on the FAT; at the next start they move
  to `/games/roms`. If InfoNES does not support a game's mapper, the catalog starts the
  spare emulator by itself. Emulator settings: `/etc/nes.conf`.
- **Saves to another card**: in the terminal `tar -czf /exchange/saves.tgz -C /games saves`,
  then put `saves.tgz` into `inbox/` on the new card.

## Exchanging files (FAT "ZAURUS")
The card can go into a computer. In NetBSD this partition is `/exchange`.
- `inbox/` — files for the Zaurus: `*.nes`, `*.wad`, `fallout1/`, `saves.tgz`. Sorted out
  at the next start.
- `music/` — music for card 4: `*.mp3`, `*.wav`, subfolders too.
- `logs/<boot>/` — logs of each start: `rc.txt`, `boottime.txt`, `dmesg.txt`,
  `battery.txt` (charge, load and free memory every minute), `Xorg.0.log`,
  `messages.txt`, the games' logs. Send them when something goes wrong. If the Zaurus
  hung and only pulling the battery turned it off, the logs of that start are completed
  at the next one, and its folder gets `no-shutdown.txt`.
- An SD card (FAT) is at `/sd` while it is in.

Files copied by macOS show up in NetBSD with 8.3 names in capitals (`BIG.MP3`). Looking
a file up by name ignores case, shell patterns do not.

## Updates without rewriting the card
`inbox/update/` on the FAT mirrors the system's root: `inbox/update/usr/bin/pda_home`
replaces `/usr/bin/pda_home`, and `inbox/update/netbsd` — the kernel (it runs from the
next start). The update is installed at boot. Replaced files are kept in `/var/backup`
(the last 5 updates), what was done — in `logs/<boot>/update.txt`. An empty file
`inbox/rollback` undoes the last update at the next start. The `._*` and `.DS_Store`
files that macOS makes are skipped.

## When something is wrong
- **No sound**: check the volume (Fn+2 or card 5).
- **The screen is dark**: touch the screen or press a key. If that does not help, press
  the power button briefly.
- **The Zaurus does not respond**: hold the power button for 1 s. If that does not help
  either, take the battery out and put it back.
- **Kernel text and `db{0}>` on the screen** (instead of the desktop or over it): the
  kernel crashed. Take a photo of the screen, then type `reboot` and Enter — the Zaurus
  powers off. The photo and the `logs/` folder of that start are worth sending.
- **Another keyboard layout** (not us): in `/etc/X11/xorg.conf.c860`, in the keyboard
  section, set `Option "XkbRules" "base.full"` — the full XKB rules. The reduced rules in
  the image know only one layout without options.

## Battery Eco

On the Home page press 5 and use Left/Right on the last row (Battery Eco).
Off keeps the configured timers. Eco caps dim and backlight timers at 15 and
60 seconds on battery. Max caps them at 10 and 30 seconds. Tap the battery
for the active profile and effective timers. Normal means no caps.
STR manual indicates a manual-only kernel. On the C860 STR build with
automatic sleep, short Power suspends and wakes. Open the lid and press Power.
Settings offers Sleep after (5 minutes) and Lid sleep after (3 seconds).
Never disables each timer separately. Disable both during transfers.
Sleep requires battery power, at least 40% charge and the player closed. Never and shorter intervals are preserved. Allow up
to a minute for charger changes. Input wakes the screen. Programs continue
running and the shutdown timeout is unchanged.

## Lid, desktop session and battery

Closing the lid blanks the display and pauses a game started by the catalog.
Opening it, including in tablet mode, continues the game. Music keeps playing.
Ordinary backlight timeouts do not pause games.

**Save before a long break.** The computer remains powered. Idle and critical
battery shutdown still apply. Unsaved game progress and RAM are lost on shutdown.

- Run `pda-power` for uptime, battery level, time on battery, screen-off
  and lid-closed times. Run `pda-power log` for CSV. The approximate percentage-point rate requires
  ten uninterrupted minutes on battery and a decrease in the reported level.
- After a clean shutdown **R** reopens the last app from Home. Files tries
  the previous directory. Terminal starts up to eight fresh tabs. Games and
  Music return to their menus. Commands and screen contents are never replayed.
- Use `pda-session save`, `show` or `clear` to save, inspect or remove the
  record. Clean shutdown saves again if an app was launched. A sudden loss
  of power may leave only an older record.
- On clean shutdown the FAT boot folder receives `power.csv` and `battery.txt`.
  After applying an update to an older image, reboot once more to load all hooks.


## SD transfers

Close games and check that `mount` shows a FAT card on `/sd`. In Terminal:

- `pda-sd import` copies NES and WAD files from `/sd/inbox/`. Fallout 1 uses
  `/sd/inbox/fallout1/` containing `master.dat`, `critter.dat` and `data/`.
  Sources stay on SD. Identical files are skipped. Resolve conflicts before retrying.
- `pda-sd backup` writes a dated archive in `/sd/backups` containing
  `/games/saves` and `/games/fallout1/data/savegame`.
- `pda-sd restore backups/saves-20261213-120000.tgz` replaces both directories.
  Use the name printed by backup. Allow space for another copy on CF. The old
  directories remain under `/games/previous.*`. Inspect them after interrupted
  restores. Use this command for SD archives. CF inbox/saves.tgz is for
  `/games/saves` only.

Wait for completion, then run `cd / && umount /sd` before removing the card.

### Pen

Personal → Pen (P then 7) or D opens the notebook. Choose ink (1–4), width (W) or eraser (E).
U undoes up to six actions, C clears, G cycles plain, ruled and grid paper.
N adds a page, arrows change pages, P opens thumbnails. Tap one to open it.
Pages save on navigation, overview, export and exit (Q). Close before
powering off. Landscape and portrait notebooks are separate and stored
in /var/db/pda-pen.sqlite. BMP (S) and SD export ink without guides to
Sketches on CF or mounted SD.

### Library

Personal → Books (P then 8) or L opens Books on CF, SD or /root. Add UTF-8 TXT, FB2, DRM-free text EPUB or TSV
(up to 4 MiB of text and 512 files per shelf). Tap a title or press Enter.
Arrows or taps turn pages. Z changes size, M bookmarks and B returns to
the bookmark. Search with F, Tab for EN/RU, Enter and N for next. Tap the first
and last lines near the centre and press C to quote to Notes.
Use a matching .jpg or .png beside a book as cover art. Open Pocket.zdb
for a small bilingual lookup sample. Run
`python3 tools/prepare_reference.py terms.tsv Books/terms.zdb --reverse`
to index tab-separated pairs on a Mac. For MediaWiki introduction extracts
use a pages XML or XML.bz2 dump and replace --reverse with --limit 5000. Q saves your place in
/var/db/pda-library.sqlite and returns to the shelf. Q again exits.
Choose portrait or landscape before launch.

On the Mac use `python3 tools/prepare_book.py novel.epub -o Books/novel.txt`
for DRM-free EPUB or `python3 tools/prepare_book.py manual.pdf -o Books/manual.zpg`
for PDF. A list of photos can replace the PDF. Images need Pillow and PDF
also needs pdftoppm from Poppler. Allow 251 KiB per ZPG page.

## Pocket Unix and offline maps

Press U (Tools 2), then 1 and Enter to edit Hello.lua. Ctrl+R saves and
runs it after confirmation. Use only trusted scripts, which run as root.
Press Q then Enter to return. Ctrl+N creates a tab, Tab changes tabs,
Ctrl+S saves, Ctrl+F finds and Ctrl+H replaces one match. Copy files from
Pocket on CF or SD with Import (4). Projects live in /root/Pocket.
System (2) lists processes. Lua (3) starts a console. Archives (5) creates
ZIP/TAR/TGZ and extracts individual files. Hex (6) saves a separate copy.
Timer (7) needs the app open and visible to launch. Serial (8) runs cu.
Guide (9) shows short examples. Use pda_unix --run Hello.lua for the SDK.

Press M (Tools 6) for the bundled overview atlas. Drag or use arrows,
I/O to zoom, P to mark the centre, B for pins and D to delete a pin.
Place raster MBTiles and GPX in Maps on CF or SD. Restart Maps and press
M to choose a map, then M again for an overlay. No GPS or routing.
Convert local XYZ tiles on a Mac with
`python3 tools/prepare_maps.py ~/Tiles Maps/Region.mbtiles`.
Use Web Mercator PNG/JPEG 256 or 512 pixels at zoom 0–20.
GPX input is limited to 8 MiB and 20,000 points.

## W9 Power Lab

Press B on the desktop. A selects original oscillator settings and codec
standby, B enables oscillator power down, C also powers down the codec
(default). Profiles apply to normal sleep until reboot. Save work, unplug
AC, stop music and transfers, keep the lid open. Wait three minutes after
unplugging before comparisons. Press 1, 2 or 3 then Y. Power stops sleep.
Quick Sleep runs ten 10-second cycles, checks root file I/O and silent audio
stream progress. Test speaker output separately. Battery and Extended request
20 and 60 minutes with ADC samples. A new profile first checks RTC for 10 s.
Safety limits may shorten a run. ADC differences do not measure current.
Use 4 for hardware, 5 for /exchange/logs/powerlab.csv and 6 for pda-power.

W10 Quick Sleep stops on disk retry, lost IRQ or a CF recovery or file
check taking at least two seconds. Let pending writes finish before
shutdown. Press 6 to see boot-wide counters and last probe latency.

### W11 CF check

Save your work, keep the lid open and stop audio and file transfers.
Press **B** on the desktop. Leave **CF Auto** selected. Press **7**, then
**Y**. After **PASS 12/12**, disconnect AC and press **1**, then **Y**
for ten sleep cycles. **CF RECOVERED** indicates a timer-assisted write
completion. If this appears or a test fails, photograph the result,
select **Poll** with **M** and repeat the awake check. Stop sleep tests
on disk errors. See `/exchange/logs/powerlab.csv`. Shut down before
removing the card.

### W12. Auto vs Poll

Save work, unplug AC, stop playback and file transfers and keep the lid
open. From the desktop press **B**, select **C Deep**, then **8 → Y**.
Each mode runs 12 awake writes and three 10-second sleeps. Power wakes
early and stops the test. Press **5** for results. CF REPROBE means a
later readiness probe succeeded. CF RECOVERED indicates timer-assisted
write completion. Repeated CF errors pause automatic sleep until reboot.
See [STR.md](STR.md#w12-cf-readiness) for codes 11–19. Shut down before
removing the card.

### W13. CompactFlash queue

Run **B → C → 8 → Y** with the lid open and AC disconnected. Pre and
Post show wait ticks, last busy operation and remaining bytes on each
side of sleep. Blocker **20** cancels entry on a busy queue. Blocker
**15** means the queue stayed busy after wake. Photograph the result
and shut down before removing the card. See `/exchange/logs/cfqueue.csv`.

### W14. Full battery test

Save work, stop music and transfers, unplug AC and keep the lid open.
Press **B**, select **C Deep** and check **CF Auto**, then press **9 → Y**.
Allow about 82–85 minutes for ten 10-second sleeps, Battery (20 minutes)
and Extended (60 minutes). The screen briefly wakes between intervals.
The kernel may split long sleeps to check the battery. Press Power once
during sleep to stop early and wait for the summary.

**CHECK CF** indicates an assisted completion or a successful reprobe.
**STOPPED** indicates an incomplete run. See `logs/energy-*` on the FAT
partition for per-cycle data. The estimated drop in percentage points per
hour (pp/h) includes brief awake checks. Voltage and rounding can mask
small changes. Shut down before removing the card.

### W15. Component trials

Unplug AC, stop audio and transfers, save your work and use a backed-up
card. Press **B → C**. **D** cycles Normal → W100 → CF sleep → Audio →
Normal for tests 1, 2, 3 and 9. Ordinary lid sleep is unchanged.
Try **W100** with **1 → Y** first. Check display, input and sound after
ten cycles before **9 → Y**. Stop on errors. CF sleep is experimental
and targets the root disk. Never remove the card while asleep.
See `logs/rails.csv` and `logs/energy-*`.

For an off-state reference on battery, press **0 → Y**, shut down
manually and time the interval externally. After boot let readings settle
and press **B → 0 → Y** again. The pair in `logs/offstate.csv` includes
shutdown and boot cost.

### W16 automated comparison

Save work, use a backed-up CF, unplug AC and leave the lid open.
Use Deep and Auto. The prepared card starts the scan once, with 15
seconds to cancel by key. B, S, Y runs four ten-minute samples (Normal,
W100, Audio, CF). B, N, Y runs eight fifteen-minute samples in forward
then reverse order. Each starts with a ten-second check. Power wakes
early and stops the series. Any failure stops further trials.

Successful unattended and night scans shut down after a 30-second
cancel window. Press any key to stay on. An idle lab window closes
after two minutes. Read logs/scan-* and logs/rails.csv on FAT.
ADC readings are approximate. Never remove the card during sleep.

### W17 clock and CF scan

Keep the lid open and unplug AC. Start above 75% if possible. The lab
stops below ADC 195. The first boot starts a scan after 15 seconds.
Press Power in sleep to stop. Normal, PXA peripherals, W100 dynamic
clocks and combined clocks with CF standby each run for 10 seconds
then 10 minutes. A successful auto run shuts down after 30 seconds.
Keep the CF inserted. Read logs/scan-* after shutdown. B, S, Y repeats
the scan on W17. B, N, Y runs a two-hour mirrored comparison.

For a separate Sharp ROM baseline run sh /mnt/cf/tools/w17ref.sh
on battery under Sharp Linux, suspend for 40 minutes by external
clock, wake and press Enter. Read logs/sharp17.log on FAT.

### W18 video sleep trials

Use a backed-up CF, preferably above 75% charge, with AC, SD and serial
accessories disconnected. Keep the lid open. The one-shot scan starts
after a 15-second cancellation window. Normal, Ports, VRAM and PLL
each run for 10 seconds and then 10 minutes. Allow 42–45 minutes.
Power during sleep stops the series. A dark screen alone does not
confirm shutdown. Keep the card inserted until shutdown is confirmed.

The automatic scan saves logs/scan-* and schedules shutdown after 30
seconds on success or a reported video restore error. A hardware hang
can prevent shutdown. The next boot uses the original loader.
For a timed Sharp Linux baseline follow the W17 procedure separately.

### W18.1 W100 retry

Leave the lid open on battery. The one-shot boot scan runs VRAM and
PLL only, each for 10 seconds then 10 minutes. Allow about 22 minutes
and confirm shutdown before removing the card. Look for PASS 2/2 in
logs/scan-*. Manual Scan and Night still cover all four W18 modes.

### W19 sleep comparison

The one-shot W19 boot starts Power Lab after 15 seconds. Unplug AC and keep
the lid open. A starting charge of 60–80% is preferable. Any key cancels
the countdown. Power during sleep stops the series.
Normal, VRAM and PXA+VRAM run forward then in reverse, each with a 10 s
check and a 600 s measurement. Allow about 65 minutes. After PASS 6/6
shutdown starts in 30 s. Confirm shutdown before removing CF. Each wake
is recorded in logs/scan-*. ADC_drop covers 1200 s per mode in raw ADC
counts, not percentage or current. Manual Scan and Night retain W18 modes.

### W20 overnight PXA+VRAM

Charge the battery, unplug AC and leave the lid open. The one-shot W20
boot starts after 15 seconds unless cancelled with a key. A 10 s check
precedes eight hours of sleep. The display can light briefly on each
wake. Power stops the test. Manual launch is N then Y in Power Lab with
C Deep and CF Auto. The report in logs/night-* records hourly estimates
and shorter intervals as voltage drops. Below ADC 195 the test stops.
The automatic run shuts down after a 30 s countdown on completion or
failure unless stopped by the user. Confirm shutdown before removing CF.

On W20, automatic lid sleep with C Deep and CF Auto uses PXA+VRAM.
Press L in Power Lab to toggle normal lid sleep until reboot, then quit
with Q. The overnight test always uses PXA+VRAM. The next ordinary boot
uses the previous kernel.

### W21 sleep and session recovery

Close the lid on battery. Press Power before 30 minutes of sleep to return to the live session. On expiry the device wakes, saves the application list and shuts down. Save documents and games first. At next boot pick an application and press Enter. Q dismisses the offer. C → 3 → A reopens the list. Apps restart individually. RAM, running processes and shell commands are lost.

C → 5 → T cycles through 15, 30, 60, 120 minutes and off. This setting persists. The timer counts verified sleep across RTC wakes. Allow extra time for entry, wake checks and shutdown. It covers ordinary lid, button and idle sleep. Power Lab, the manual S test and awake idle shutdown have separate policies.
