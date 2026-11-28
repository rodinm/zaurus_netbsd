# zaurus_os — user guide (Sharp Zaurus SL-C860)

NetBSD 10.2 with a handheld desktop: games (Doom, Fallout, NES), files, a terminal,
music. The CF card has a FAT partition "ZAURUS" (readable on a Mac or a PC) and a
NetBSD partition. How to prepare the card and start NetBSD from the Sharp firmware:
`docs/HARDWARE_BOOT.md` (in Russian; the short version is in `README.md`).

## Turning it on and off
- **Start**: the "NetBSD" icon in the Sharp firmware (or automatically, if
  `netbsd-autoboot` is installed). The desktop appears in about 30–40 s.
- **Power off**: card 6 "POWER OFF", or hold the power button for 1 s. The backlight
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

## Desktop
1. **GAMES** — the game catalog (below).
2. **FILES** — the nnn file manager: `?` — help, `q` — quit. Bookmarks under `b`:
   `g` — /games, `r` — ROMs, `s` — saves, `e` — /exchange (FAT), `h` — /root.
3. **TERMINAL** — a root terminal, `exit` closes it.
4. **AUDIO & MEDIA** — music (MP3 and WAV) from the `music/` folder on the FAT, and a
   sound test. "Play all" plays everything, "Choose a track" starts from the chosen
   song. While playing: space — pause, N or → — next, P or ← — previous, Q or Cancel —
   stop.
5. **SETTINGS** — the − and + buttons on the card change volume and brightness.
   Touching elsewhere on the card, or key 5, opens Settings.
6. **POWER OFF** — power off.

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
- **Volume** is kept at power off (card "POWER OFF", the power button, when idle). If
  the battery is pulled, the next start has the volume from before.
- **Dim screen after / Screen off after / Power off after** — when the screen dims, when
  it goes dark, when the system powers off. "Never" — never. The values are written to
  `/etc/pda_idle.conf` at once.

## Tablet
Fold the Zaurus with the screen up, and the desktop, the catalog and Settings turn to
portrait. In this position the keyboard under the screen does not work, only the
buttons on the side: joystick up/down selects, OK opens (in Settings it increases the
value), Cancel goes back. If the picture is upside down, press "TURN 180" at the bottom
of the desktop: the choice is remembered. A closed lid turns the screen off.

## Games
The catalog shows Doom, Fallout and all NES games in `/games/roms`. Favourites come
first (F, or touch the right end of the line), then recent games, then the rest. A SAVE
mark — the game has a saved game. A grey line — the game's data is missing: the bottom
line says what to add.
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
