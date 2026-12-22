"""Exercise the explicit STR action on a home or public image with a spitz STR kernel."""
import os
from pathlib import Path
import re
import sys
import tempfile
import time

from tests import profile
from tests.framework import QemuVM
from tests.str import KERNEL, check


def main():
    report = profile.report_dir()
    print(report, flush=True)
    image = Path(sys.argv[1]) if len(sys.argv)>1 else profile.IMAGE
    with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
        path = tmp + "/monitor"
        for suffix in (".in", ".out"):
            os.mkfifo(path + suffix)
        monitor = os.open(path + ".in", os.O_RDWR | os.O_NONBLOCK)
        reader = os.open(path + ".out", os.O_RDWR | os.O_NONBLOCK)
        vm = QemuVM(kernel_path=str(KERNEL.resolve()), drive_path=str(image.resolve()),
                    extra_args=["-rotate", "90", "-monitor", "pipe:" + path])

        def guest(cmd):
            ok, log = vm.exec_command(cmd, timeout=35)
            print(log, flush=True)
            check(ok, log)
            return log

        def shot(keys, name, delay=1):
            for key in keys.split():
                os.write(monitor, f"sendkey {key} 100\n".encode())
                time.sleep(.45)
            time.sleep(delay)
            out = report / (name + ".ppm")
            os.write(monitor, f"screendump {out}\n".encode())
            time.sleep(.6)
            check(out.stat().st_size>900000, str(out))

        try:
            vm.start()
            check(vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=90)[0], "boot")
            # Public cards keep the rescue kernel on wd0a. The Sharp loader
            # selects W33 from the FAT partition, checked by public_boot.py.
            layout = ("cmp /netbsd /exchange/netbsd && test -s /exchange/netbsd.w33 && "
                      "test -s /exchange/netbsd.w21 && test -f /exchange/w33.go"
                      if profile.PUBLIC else "cmp /netbsd /exchange/netbsd.str")
            log=guest("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
                      f"{layout} && echo STR_IMAGE; "
                      "home=$(pgrep -x '(.*/)?pda_home'); echo awake >/tmp/probe")
            check(re.search(r"(?m)^STR_IMAGE$", log), log)
            shot("6 s q", "cancel")
            check("hw.str.attempts = 0" in guest("sysctl hw.str"), "cancel")
            shot("6 s", "warning")
            shot("c", "ready", 2)
            log=guest("sysctl hw.str")
            check("hw.str.attempts = 3" in log and "hw.str.cycles = 0" in log, log)
            shot("s", "resume", 4)
            log=guest("sysctl hw.str; test \"$home\" = \"$(pgrep -x '(.*/)?pda_home')\" && "
                      "cp /tmp/probe /var/tmp/probe && sync && cmp /tmp/probe /var/tmp/probe && echo ALIVE")
            for item in ("cycles = 1", "resumed = 1", "frozen = 0", "phase = 0",
                         "result = 0", "elapsed = 1", "wake = 8"):
                check("hw.str."+item in log, log)
            check(re.search(r"(?m)^ALIVE$",log), log)
            trace=guest('cat "$(cat /var/run/exchange.logdir)/str.txt"')
            check(re.search(r"(?m)^request .*cycles=0 ",trace),trace)
            check(re.search(r"(?m)^return .*errno=0 .*cycles=1 .*resumed=1 ",trace),trace)
            shot("q u","unix")
            check(re.search(r"(?m)^\d+$",guest("pgrep -x '(.*/)?pda_unix'")), "post-resume UI")
            print("PASS STR desktop")
        finally:
            vm.stop()
            os.close(monitor)
            os.close(reader)
            (report / "serial.log").write_text(vm.get_output_text())


if __name__ == "__main__":
    main()
