"""Capture the public desktop in a disposable QEMU snapshot.

Run python3 -m tests.release_screens from the project root on macOS.
Inspect build/screenshots before copying the PNGs to docs/screenshots.
"""
import os
from pathlib import Path
import subprocess
import tempfile
import time

from tests.framework import QemuVM


def capture():
    out = Path("build/screenshots").resolve()
    out.mkdir(parents=True, exist_ok=True)
    image = Path("images/zaurus_cf_public.img").resolve()
    with tempfile.TemporaryDirectory() as tmp:
        pipe = tmp + "/mon"
        for suffix in (".in", ".out"):
            os.mkfifo(pipe + suffix)
        vm = QemuVM(drive_path=str(image), extra_args=["-rotate", "90", "-monitor", "pipe:" + pipe])
        fd = os.open(pipe + ".in", os.O_RDWR | os.O_NONBLOCK)
        rd = os.open(pipe + ".out", os.O_RDWR | os.O_NONBLOCK)

        def monitor(command):
            try:
                while os.read(rd, 65536):
                    pass
            except BlockingIOError:
                pass
            os.write(fd, (command + "\n").encode())

        def keys(sequence, delay=1):
            for key in sequence.split():
                monitor("sendkey " + key + " 100")
                time.sleep(.35)
            time.sleep(delay)

        def shot(name):
            ppm = Path(tmp) / (name + ".ppm")
            monitor(f'screendump "{ppm}"')
            for _ in range(50):
                if ppm.exists() and ppm.stat().st_size >= 640 * 480 * 3:
                    break
                time.sleep(.1)
            else:
                raise RuntimeError("Missing framebuffer for " + name)
            subprocess.run(["sips", "-s", "format", "png", ppm, "--out", out / (name + ".png")],
                           check=True, stdout=subprocess.DEVNULL)
            print(name, flush=True)

        try:
            vm.start_with_retry()
            # Match the C860 X server's -nocursor without modifying the CF image.
            ok, log = vm.exec_command(
                "until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
                "/etc/rc.d/pdagui stop; sleep 2; "
                "sed 's/^XCONF=$/XCONF=-nocursor/' /usr/libexec/pdagui >/tmp/capture-gui; "
                "sh /tmp/capture-gui </dev/null >/tmp/capture.log 2>&1 & "
                "until [ $(grep -c 'pda_home drawn' /var/run/boottime.txt) -ge 2 ]; do sleep 1; done; "
                "ps axww | grep '[X] :0 -nocursor'", timeout=70)
            if not ok or "X :0 -nocursor" not in log:
                raise RuntimeError(log)
            time.sleep(2)
            shot("desktop")
            keys("p")
            shot("personal")
            keys("8", 2)
            shot("books")
            keys("ctrl-tab")
            keys("p 7", 2)
            keys("ctrl-tab")
            keys("q 2", 2)
            shot("files")
            keys("ctrl-tab")
            keys("q 3", 3)
            keys("ctrl-t", 2)
            keys("p w tab")
            shot("terminal")
            keys("ctrl-tab")
            shot("running")
            keys("c 3")
            shot("session-manager")
            keys("q c 5")
            shot("power-center")
            keys("q q 5", 2)
            shot("settings")
            keys("q", 2)
            keys("q 1", 2)
            shot("games")
        finally:
            vm.stop()
            os.close(fd)
            os.close(rd)


if __name__ == "__main__":
    capture()
