"""Smoke-test the installed wrapper and SDL2 with the user's local Fallout data."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from tests import profile
from tests.framework import QemuVM
from tests.validators.gui_framebuffer import GuiFramebufferValidator

if not (profile.ROOTFS / "games/fallout1/master.dat").is_file():
    raise SystemExit("Requires a home image built with Fallout data")

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as tmp:
    fat = Path(tmp) / "fat"
    (fat / "logs").mkdir(parents=True)
    s = Path("scripts/02_create_image.sh").read_text()
    wrapper = s.split('cat << \'EOF\' > "${ROOTFS_DIR}/usr/libexec/fallout1"\n')[1].split("\nEOF\n")[0]
    # Install the exact candidate payload via exchange on the snapshot.
    update=fat/"inbox/update"
    for sub in ("usr/libexec","usr/pkg/lib","usr/bin"):
        (update/sub).mkdir(parents=True,exist_ok=True)
    (update/"usr/libexec/fallout1").write_text(wrapper+"\n")
    subprocess.run(["scripts/cross-cc.sh","-O2","apps/pda/pda_games.c",
                    "-o",update/"usr/bin/pda_games","-lX11"],check=True)
    shutil.copyfile("build/w100/sdl/usr/pkg/lib/libSDL2-2.0.so.3000.9", update/"usr/pkg/lib/libSDL2-2.0.so.3000.9")
    disk = Path(tmp) / "fallout.img"
    subprocess.run(["cp", "-c", profile.IMAGE, disk], check=True)
    subprocess.run(["build/tools/bin/nbmakefs","-t","msdos","-o",
                    "volume_label=ZAURUS,fat_type=16","-O","1048576",
                    "-s","67108864",disk,fat],check=True)
    pipe = tmp + "/monitor"
    for suffix in (".in", ".out"):
        os.mkfifo(pipe + suffix)
    monitor = os.open(pipe + ".in", os.O_RDWR | os.O_NONBLOCK)
    reader = os.open(pipe + ".out", os.O_RDWR | os.O_NONBLOCK)
    vm = QemuVM(drive_path=str(disk),extra_args=["-rotate","90","-monitor","pipe:"+pipe])
    try:
        vm.start_with_retry()
        ok, log = vm.exec_command(
            "until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
            "test ! -d /exchange/inbox/update && grep -q RETTYX_FALLOUT_SCROLL /usr/libexec/fallout1 && "
            "echo 'video Performance' >/games/.state && echo READY",timeout=90)
        if not ok or "\nREADY" not in log:
            raise RuntimeError(log)
        time.sleep(2)
        for key in ("1","down","ret"):
            os.write(monitor,f"sendkey {key} 100\n".encode())
            time.sleep(2)
        for n in range(24):
            time.sleep(5)
            shot = Path(tmp)/f"shot{n}.ppm"
            os.write(monitor,f"screendump {shot}\n".encode())
            time.sleep(.6)
            if GuiFramebufferValidator._fallout_menu_share(shot)>.05:
                print("FALLOUT_MENU_OK",flush=True)
                break
            os.write(monitor,b"sendkey spc 100\n")
        else:
            print(vm.exec_command("tail /var/log/games.log; tail /exchange/logs/*/fallout.txt"))
            raise RuntimeError("Fallout menu missing")
        os.write(monitor,b"sendkey e 100\n")
        time.sleep(12)
        ok,log=vm.exec_command("pgrep -f '^/usr/pkg/bin/fallout1-ce' || echo EXIT_OK")
        if not ok or "\nEXIT_OK" not in log:
            raise RuntimeError(log)
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
