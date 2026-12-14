"""Exercise guest transfers on a fresh FAT volume in a disposable QEMU snapshot."""
import re

from tests import profile
from tests.framework import QemuVM


def exercise(vm):
    def check(command):
        ok, text = vm.exec_command(f"({command}) && echo TRANSFER'_OK'", timeout=45)
        if not ok or not re.search(r"(?m)^TRANSFER_OK$", text):
            raise RuntimeError(text)

    # Run the installed rc functions on a separate inbox. The system service
    # may be processing its own inbox in the background.
    check("sed '/^load_rc_config/,$d' /etc/rc.d/exchange >/tmp/qa-rc"
          " && mkdir -p /exchange/qa/inbox/update/etc"
          " && echo before >/etc/qa-old && echo after >/exchange/qa/inbox/update/etc/qa-old"
          " && echo added >/exchange/qa/inbox/update/etc/qa-new")
    rc = ". /tmp/qa-rc; EXCHANGE=/exchange/qa; "
    check(rc + "exchange_update && grep -q after /etc/qa-old && grep -q added /etc/qa-new")
    check(rc + "touch /exchange/qa/inbox/rollback; exchange_update; "
          "grep -q before /etc/qa-old && test ! -e /etc/qa-new")
    check(rc + "echo first >/games/saves/old; tar -czf /exchange/qa/inbox/saves.tgz -C /games saves"
          " && echo second >/games/saves/old && exchange_inbox; grep -q first /games/saves/old")
    check(rc + "mkdir -p /exchange/qa/inbox/update/etc && echo blocked >/exchange/qa/inbox/update/etc/rc.d"
          " && ! exchange_update && test -f /exchange/qa/inbox/update.failed.*/etc/rc.d")
    # vnd uses the same NetBSD msdosfs as the card, without touching host media.
    check("! mount | grep -q ' on /sd ' && dd if=/dev/zero of=/var/tmp/qa-fat bs=1m count=8"
          " && vndconfig vnd0 /var/tmp/qa-fat && newfs_msdos /dev/rvnd0d"
          " && mount_msdos /dev/vnd0d /sd")
    check("mkdir /sd/inbox && echo ROM >/sd/inbox/qa.nes && echo WAD >/sd/inbox/qa.wad"
          " && pda-sd import && pda-sd import && cmp /sd/inbox/qa.nes /games/roms/qa.nes"
          " && cmp /sd/inbox/qa.wad /games/doom/qa.wad")
    check("mkdir -p /sd/inbox/fallout1/data/savegame && echo fake >/sd/inbox/fallout1/data/savegame/qa"
          " && echo test >/sd/inbox/fallout1/master.dat && echo test >/sd/inbox/fallout1/critter.dat"
          " && rm -f /games/fallout1/master.dat /games/fallout1/critter.dat && pda-sd import"
          " && grep -q test /games/fallout1/master.dat && test ! -f /games/fallout1/data/savegame/qa")
    check("echo OTHER >/sd/inbox/qa.nes && ! pda-sd import && grep -q ROM /games/roms/qa.nes")
    check("echo original >/games/saves/qa && echo slot >/games/fallout1/data/savegame/qa"
          " && pda-sd backup && echo new >/games/saves/qa && rm /games/fallout1/data/savegame/qa")
    check("pda-sd restore backups/$(ls /sd/backups | head -1)"
          " && grep -q original /games/saves/qa && grep -q slot /games/fallout1/data/savegame/qa"
          " && grep -q new /games/previous.*/saves/qa")
    check("! dd if=/dev/zero of=/sd/fill bs=4096 count=2304"
          " && ! pda-sd backup && grep -q original /games/saves/qa && rm -f /sd/fill")
    check("echo bad >/sd/backups/saves-bad.tgz && ! pda-sd restore backups/saves-bad.tgz"
          " && grep -q original /games/saves/qa && umount /sd && vndconfig -u vnd0"
          " && ! pda-sd backup")


if __name__ == "__main__":
    vm = QemuVM(attach_sd=False)
    out = profile.report_dir() / "transfers.log"
    print(out, flush=True)
    vm.start()
    try:
        if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=90)[0]:
            raise RuntimeError("boot timed out")
        exercise(vm)
        print("FAT import, backup, restore and failure cases passed")
    finally:
        vm.stop()
        out.write_text(vm.get_output_text())
