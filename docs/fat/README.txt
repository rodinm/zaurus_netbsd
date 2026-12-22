reTTYx Z860 - NetBSD 10.2 for Sharp Zaurus SL-C860
==================================================

This FAT partition ("ZAURUS") is readable on the Zaurus, a Mac and Windows.
GUIDE_EN.md, GUIDE.md: the user guide (keys, desktop, settings, games, updates),
in English and in Russian. LICENSE.txt, THIRD_PARTY.md: the licences.

  On public cards with netbsd.w33, keep CF inserted and leave SD out.
  zboot tries W33 first. After the desktop opens, w33.ok confirms it.
  First install allows one extra attempt for the resize reboot. If both
  attempts fail, the next boot selects W21. Create W33.OFF for W21,
  W21.OFF for the standard rescue kernel, or NOAUTO to skip autoboot.
  To retry W33 remove both OFF files and run sh /mnt/cf/go.sh as root
  in Sharp Linux. Use zboot.bak for the interactive prompt below.

  zboot, zbsdmod.o   NetBSD boot loader, started from the Sharp Linux ROM
  Documents/Install_Files/     packages for the Sharp ROM (Settings ->
                               ソフトウェアの追加/削除 -> ソフトウェアをインストール):
    netbsd-boot_1.1_arm.ipk      "reTTYx Z860" icon ("NetBSD" on older builds) (no terminal needed)
    netbsd-autoboot_1.1_arm.ipk  NetBSD at every power-on while this card is in,
                                 right after the CF card service of the Sharp ROM
                                 (file NOAUTO on this card: stay in the Sharp ROM)
    netbsd-boot-now_1.1_arm.ipk  boots NetBSD right after it is installed
  netbsd             spare copy of the NetBSD kernel (the real one is in
                     the NetBSD partition as hd0a:netbsd)
  tools/bench.sh     speed measurements (NetBSD terminal: sh /exchange/tools/bench.sh)
  music/             MP3 and WAV files: AUDIO & MEDIA (card 4) plays them from here
  logs/              NetBSD writes boot logs here (one folder per boot;
                     rc.txt and boottime.txt: seconds since the kernel started;
                     no-shutdown.txt: that boot hung or lost power, its logs
                     were copied at the next boot)
  inbox/             put files here on a computer; NetBSD moves them into
                     place on the next boot (*.nes -> NES games, *.wad ->
                     Doom, fallout1/ -> Fallout's data)
  inbox/update/      system updates without rewriting the card: the folder
                     mirrors the root (inbox/update/games/nes/nes replaces
                     /games/nes/nes); replaced files are backed up, an empty
                     file inbox/rollback undoes the last update;
                     logs/<boot>/update.txt says what was done
  logs/<boot>/fallout.txt, fallout-prof.txt*
                     a log of each Fallout run: keys and taps, vmstat every
                     5 s, frames on the screen and a CPU profile
                     (scripts/lib/sdlprof_report.py on the computer)
  (SD card)          an SD card is mounted on /sd while it is in (FAT)
  inbox/saves.tgz    saved games from another card (made there in the
                     NetBSD terminal: tar -czf /exchange/saves.tgz -C /games saves)

Booting NetBSD without a terminal (Sharp ROM without Terminal)
---------------------------------------------------------------
1. Insert this card into the CF slot.
2. Settings (設定) -> ソフトウェアの追加/削除 (add/remove software) ->
   install netbsd-boot_1.1_arm.ipk from the CF card.
3. Applications (アプリケーション) -> NetBSD. NetBSD starts in a few seconds.
If the icon does nothing (no root rights), install netbsd-boot-now_1.1_arm.ipk
instead: NetBSD starts 5 seconds after the installation. To boot again, remove
it in the same menu and install it once more. The launcher writes
logs/netbsd-boot.log on this card.

Booting NetBSD from the stock Sharp ROM with a terminal
-------------------------------------------------------
1. Insert this card into the CF slot. Sharp Linux mounts it at /mnt/cf.
2. Open a terminal and become root:
       su
3. Load the boot module and start the boot loader:
       cd /mnt/cf
       insmod -f zbsdmod.o
       ./zboot
   If ./zboot is refused (card mounted noexec), copy it first:
       cp /mnt/cf/zboot /mnt/cf/zbsdmod.o /tmp
       cd /tmp && insmod -f zbsdmod.o && ./zboot
4. The original loader (zboot.bak on W33 cards) boots hd0a:netbsd after a short timeout. At its prompt you can type
       boot hd0a:netbsd -s           single user
       boot path:/mnt/cf/netbsd      the spare kernel from this partition
5. The first boot grows NetBSD to the whole card and switches the device
   off; switch it on again. "poweroff" (and "reboot") switch it off.

Problems: take a photo of the screen, then put the card into a computer and
send the newest folder from logs/.
