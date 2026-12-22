"""Exercise mode persistence and the no-W100 fallback on a private CF clone."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    fat = Path(work) / "fat"
    (fat / "logs").mkdir(parents=True)
    for binary in ("model", "pda_games", "games/doom/doomgeneric", "games/nes/nes", "games/nes/nes-accurate"):
        shutil.copyfile(Path("build/w100/games-test") / binary, fat / Path(binary).name)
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
        run("cd /tmp && cp /exchange/model /exchange/pda_games /exchange/doomgeneric "
            "/exchange/nes* . && chmod +x model pda_games doomgeneric nes* && "
            "./model && echo MODEL_OK", "^MODEL_OK$")
        run("export DISPLAY=:0 SDL_VIDEODRIVER=x11 ZAURUS_VIDEO=Smooth; "
            "until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
            "echo 'video unknown' >/games/.state; cp ./pda_games /usr/bin/pda_games && echo READY", "^READY$")
        time.sleep(2)
        for mode in ("Performance", "Smooth", "Auto", "Classic"):
            os.write(monitor, b"sendkey 1 100\n")
            time.sleep(2.5)
            for key in ("v", "q"):
                os.write(monitor, f"sendkey {key} 100\n".encode())
                time.sleep(.6)
            run("grep '^video ' /games/.state", "^video " + mode + "$")
        for expected in ("Classic","Performance"):
            for key in ("1","g","q"):
                os.write(monitor,f"sendkey {key} 100\n".encode())
                time.sleep(2.5 if key=="1" else .6)
            run("grep '^gamevideo ' /games/.state", "^gamevideo "+expected+" ")
        for nes in ("nes", "nes-accurate"):
            run(f"NES_NOSOUND=1 NES_DIRECTFB=force NES_EXIT_AFTER=100 ./{nes} "
                "/games/roms/retro_zaurus.nes; echo NESRET=$?",
                r"^reTTYx: VGA .* FPS .*p95 [0-9]+ ms.*\n(?:.*\n)*NESRET=0$")
        run("DOOM_NOSOUND=1 DOOM_DIRECTFB=force ./doomgeneric "
            f"-iwad {profile.DOOM_WAD} -timedemo demo1 2>&1 | grep timed",
            r"timed \d+ gametics in \d+ realtics")
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
