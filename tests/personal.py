"""Desktop and Personal smoke test on a disposable QEMU overlay."""
import os
import tempfile
import time
from pathlib import Path

from tests import profile
from tests.framework import QemuVM


def exercise(vm, monitor):
    def command(cmd):
        ok, text = vm.exec_command(cmd, timeout=30)
        if not ok:
            raise RuntimeError(text)
        return text

    def keys(sequence):
        for name in sequence.split():
            os.write(monitor, f"sendkey {name} 100\n".encode())
            time.sleep(0.4)
        time.sleep(0.7)

    def capture(name):
        path = profile.report_dir() / (name + ".ppm")
        os.write(monitor, f"screendump {path}\n".encode())
        time.sleep(0.5)

    command("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done")
    time.sleep(2)
    keys("p")
    capture("personal")
    keys("1")
    keys("n a b")
    capture("draft")
    keys("ctrl-tab")
    capture("running")
    keys("1")
    keys("c ret")
    capture("notes")

    keys("q")
    keys("p 1")
    capture("reopen")
    if "abc" not in command('sqlite3 /var/db/pda-personal.sqlite "select name from items"'):
        raise RuntimeError("draft was lost")
    keys("q")
    keys("p 2")
    capture("calendar")
    keys("q")
    keys("p tab tab 3 4")
    capture("russian")
    if "1 1 " not in command("cat /var/db/pda-desktop"):
        raise RuntimeError("desktop preferences were lost")
    keys("p 6")
    capture("clock")
    if "\nFN:Alice\n" not in command("printf 'BEGIN:VCARD\\nFN:Alice\\nEND:VCARD\\n' | "
                                 "pda_personal --import-vcf && pda_personal --export-vcf"):
        raise RuntimeError("contact exchange failed")


if __name__ == "__main__":
    out = profile.report_dir() / "personal.log"
    print(out, flush=True)
    with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
        path = Path(tmp) / "keys"
        os.mkfifo(str(path) + ".in")
        os.mkfifo(str(path) + ".out")
        monitor = os.open(str(path) + ".in", os.O_RDWR | os.O_NONBLOCK)
        vm = QemuVM(extra_args=["-rotate", "90", "-monitor", f"pipe:{path}"])
        try:
            vm.start()
            if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=90)[0]:
                raise RuntimeError("boot timed out")
            exercise(vm, monitor)
            print("Desktop and Personal passed")
        finally:
            vm.stop()
            os.close(monitor)
            out.write_text(vm.get_output_text())
