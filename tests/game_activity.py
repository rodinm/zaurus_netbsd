"""Check game display inhibition and crash recovery on a private CF clone."""
import os
from pathlib import Path
import re
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    fat = Path(work) / "fat"
    (fat / "logs").mkdir(parents=True)
    for src, name, libs in (("tests/game_hold.c","hold",[]),
                            ("apps/pda_idle/pda_idle.c","idle",["-lXss","-lXext","-lX11"])):
        subprocess.run(["scripts/cross-cc.sh","-O2",src,"-o",fat/name,*libs],check=True)
    image = Path(work) / "test.img"
    subprocess.run(["cp", "-c", profile.IMAGE, image], check=True)
    subprocess.run(["build/tools/bin/nbmakefs", "-t", "msdos", "-o",
                    "volume_label=ZAURUS,fat_type=16", "-O", "1048576",
                    "-s", "67108864", image, fat], check=True)
    pipe = work + "/monitor"
    for suffix in (".in", ".out"):
        os.mkfifo(pipe + suffix)
    monitor = os.open(pipe + ".in", os.O_RDWR | os.O_NONBLOCK)
    reader = os.open(pipe + ".out", os.O_RDWR | os.O_NONBLOCK)
    vm = QemuVM(drive_path=str(image), extra_args=["-rotate", "90", "-monitor", "pipe:" + pipe])

    def run(cmd, pattern):
        ok, log = vm.exec_command(cmd, timeout=180)
        print(log, flush=True)
        if not ok or not re.search(pattern, log, re.M):
            raise RuntimeError(pattern)

    try:
        vm.start_with_retry()
        run("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
            "pkill -TERM -x '(.*/)?pda_idle'; sleep 2; cd /tmp; cp /exchange/idle /exchange/hold .; "
            "chmod +x idle hold; printf 'dim_after=3\\nbacklight_off_after=5\\n' >/etc/pda_idle.conf; "
            "./hold & game=$!; DISPLAY=:0 ./idle >/tmp/activity.log 2>&1 & daemon=$!; sleep 10; "
            "kill -0 $game && kill -0 $daemon && ! grep -E 'idle [0-9]+s, (dimmed|backlight off)' activity.log && echo PLAY_OK; "
            "kill -KILL $game; sleep 9; cat activity.log; kill $daemon",
            r"^PLAY_OK$[\s\S]*idle [0-9]+s, backlight off")
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
