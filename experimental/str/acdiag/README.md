# One-shot C860 AC capture

For the Sharp launcher that copies /mnt/cf/zboot into /tmp. Stage on a
known CF with an empty update queue, an existing /root/.xinitrc and a
verified netbsd.ac. Keep the original FAT zboot as zboot.bak. Install
ac-auto at the FAT root and xinit as inbox/update/root/.xinitrc. Install
the wrapper as zboot last. Do not include these files in normal images.

The wrapper restores the original loader before feeding the boot command
to its copy in /tmp. The initial x is consumed by awaitkey. If the path
fails, the next command requests the ordinary kernel. The X startup hook
uses the exchange backup to restore .xinitrc before launching the terminal.
The report stays
in logs/ac-XXXXXX. Check the sequence and DONE marker before interpreting
the readings. Timed phase names are prompts, not inferred adapter states.

If interrupted before the wrapper restores zboot, replace it with zboot.bak
on the Mac. If the trial update is still pending, remove only its .xinitrc
from the inbox. The installed /netbsd and stock FAT kernel are unchanged.

The C860 trace ac-9MyKOn showed GPIO1 low with JK_VAD=0 on battery,
high with JK_VAD=129..131 on AC, and one transitional low/130 sample.
For an existing source tree with the earlier battery patch, apply
`patch -d src -p1 < patches/kernel-zaurus-c860-zapm-ac.patch` once before
rebuilding. Fresh trees get both patches in filename order.
Run `python3 tests/c860_ac.py` on the host after preparing sources.

On the corrected diagnostic kernel expect ac=0 charge=0 gate=0 on battery
with the cover locked and >=40% charge, then ac=1 gate=3 with the adapter,
then the original battery readings. Check charge separately (1 charging,
2 full, -1 fault). cached is the last charger check, not live voltage.
gate replays only the power check, without requesting suspend.
hw.str.blocked describes the last STR request (0 no specific blocker,
1 sensor unavailable, 2 inconsistent input, 3 AC, 4 cover, 5 charger,
6 battery level, 7 RTC alarm, 8 watchdog, 9 sync, 10 display).
