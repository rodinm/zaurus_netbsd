"""Check Files minimize and resume on a private CF clone."""
import os
import sys
import shutil
from pathlib import Path
import time
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    fat = Path(work) / "fat"
    (fat / "logs").mkdir(parents=True)
    target=fat/"inbox/update/usr/bin"
    target.mkdir(parents=True)
    full="--windows" in sys.argv or "--save" in sys.argv
    if full:
        (fat/"Maps").mkdir()
        shutil.copyfile("apps/unix/World.mbtiles",fat/"Maps/World.mbtiles")
        subprocess.run(["scripts/build_desktop32.sh"],check=True)
        shutil.copytree("build/d32/pkg/inbox/update",fat/"inbox/update",dirs_exist_ok=True)
    else:
        subprocess.run(["bash","scripts/build_w33.sh","--apps-only"],check=True)
        for app in ("pda_home","pda_files"):
            shutil.copy2(Path("build/w33/bin")/app,target/app)
    subprocess.run(["scripts/cross-cc.sh","tests/home_key.c","-o",target/"keytest","-lX11"],check=True)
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

    def snapshot(name):
        path=profile.report_dir().resolve()/("desktop-"+name+".ppm")
        path.parent.mkdir(parents=True,exist_ok=True)
        os.write(monitor,f"screendump {path}\n".encode())
        time.sleep(1)
        assert path.stat().st_size>640*480
        print(path,flush=True)
        return path.read_bytes()

    try:
        vm.start_with_retry()
        ok,log=vm.exec_command("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
            "grep pda_home $(cat /var/run/exchange.logdir)/update.txt",timeout=80)
        assert ok and "updated: /usr/bin/pda_home" in log,log
        time.sleep(2)
        def key(k,wait=.65):
            os.write(monitor,f"sendkey {k} 120\n".encode())
            time.sleep(wait)
        def command(cmd):
            ok,log=vm.exec_command(cmd,timeout=25)
            print(log,flush=True)
            assert ok
            return log
        def inject(action):
            if action=="home":
                # spitz row 6, column 0 maps XT 0x37 to NetBSD Home (F4).
                return key("kp_multiply",1)
            import re
            log=command("DISPLAY=:0 /usr/bin/keytest "+action)
            time.sleep(.6)
            if action=="focus":
                return re.search(r"focus=(\d+)",log).group(1)
        if full:
            from tests.window_controls import exercise
            if "--save" in sys.argv:
                from tests.window_controls import save_on_close
                save_on_close(key,inject,command,snapshot)
            else:
                exercise(key,inject,command,snapshot)
        desktop=None
        key("2",3)
        key("4")
        files=inject("focus")
        assert int(files)>1
        before=snapshot("exchange")
        if full:
            inject("white")
            assert snapshot("white")!=before
            inject("wake")
            assert snapshot("wake")==before
            assert inject("focus")==files
        for action in ("home","tap"):
            inject(action)
            if desktop is None:
                desktop=inject("focus")
                assert desktop!=files
            else:
                assert inject("focus")==desktop
            home=snapshot("minimized")
            inject("home")
            running=snapshot("running")
            assert running!=home
            key("1",1)
            assert inject("focus")==files
            assert snapshot("restored")==before
        inject("close")
        assert inject("focus")!=files
        key("q")
        key("2",3)
        files=inject("focus")
        assert files!=desktop and int(files)>1
        inject("home")
        inject("home")
        snapshot("close-card")
        inject("card")
        snapshot("confirm-close")
        key("n")
        key("1",1)
        assert inject("focus")==files
        inject("home")
        inject("home")
        key("x")
        key("y",1)
        assert inject("focus")!=files
        assert "closed-ok" in command("pgrep -x pda_files || echo closed-'ok'")
        print("PASS Home and Files",flush=True)
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
