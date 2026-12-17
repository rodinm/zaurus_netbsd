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
- **A short press** of the power button turns the screen off and on.
- **When idle**, the screen dims, then goes dark, then the system powers off. The times
  are set in Settings. 30 s before powering off a warning appears: touch the screen or
  press a key to cancel. While music plays (`pda_player`) the system stays on.
- **Charging** works under NetBSD too. The line above the cards shows it ("chg" —
  charging, "AC" — on mains power).

## Keys
| Keys | What they do |
|---|---|
| Fn+1 / Fn+2 | volume − / + (everywhere, games too) |
| Fn+3 / Fn+4 | brightness − / + |
| power button | short press — screen, 1 s — power off |
| Cancel | Esc: back, leave a program |
| stylus | left mouse button |

**Desktop**: 1–6 open the cards, arrows select, Enter opens. Or just touch a card.

## Desktop 2.0 and Personal

Tab cycles pages, P opens Personal, Q returns home. F or the plus on a card
toggles a favourite. Tools 3 changes launcher and Personal language, Tools 4
toggles the theme. Reopen existing windows to pick up changes. Ctrl+Tab or
Home in Personal shows up to six running apps. Exit games first. Save drafts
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
2. **Files** — keys 1–6 open Games, ROMs, Saves, Exchange, SD and Home.
   Use the arrows to select, Enter to open a folder or view a file, Left to go
   up and Q to leave. With the stylus select a row and tap Open. S sorts by
   name or size, H toggles hidden files and R refreshes. The list shows up to
   1024 entries. **Manage** or M opens nnn here for copying, moving and renaming.
   In nnn use `?` for help and `q` to return. For bookmarks press `b` followed by
   `g`, `r`, `s`, `e`, `d` or `h`.
3. **Terminal** — ksh as root. Tab completes commands and paths or lists matches.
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
- **Video** or **V** cycles the preference for future launches. The header shows the
  selection saved in `/games/.state`. **Classic** is the default. **Performance** tries
  320×240 with panel doubling. **Smooth** tries two pages on the experimental W100 kernel.
  **Auto** uses one page only after the new driver verifies the chip. Games keep their
  normal output when QVGA is unavailable. Fallout stays at 640×480. Quit QVGA games before sleep.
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
60 seconds on battery. Max caps them at 10 and 30 seconds. Press B on the
desktop for the active profile and effective timers. Normal means no caps.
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

- Press **B** on Home for uptime, battery level, time on battery, screen-off
  and lid-closed times. Enter returns. Run `pda-power` for the same summary
  or `pda-power log` for CSV. The approximate percentage-point rate requires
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

D opens the notebook. Choose ink (1–4), width (W) or eraser (E).
U undoes up to six actions, C clears, G cycles plain, ruled and grid paper.
N adds a page, arrows change pages, P opens thumbnails. Tap one to open it.
Pages save on navigation, overview, export and exit (Q). Close before
powering off. Landscape and portrait notebooks are separate and stored
in /var/db/pda-pen.sqlite. BMP (S) and SD export ink without guides to
Sketches on CF or mounted SD.

### Library

Books or L opens Books on CF, SD or /root. Add UTF-8 TXT, FB2, DRM-free text EPUB or TSV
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
