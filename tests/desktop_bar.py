"""Check the desktop and task switcher on a private CF clone."""
import os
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
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda/pda_home.c",
                    "-o",target/"pda_home","-lX11","-lsqlite3"], check=True)
    subprocess.run(["scripts/cross-cc.sh","-O2","apps/pda/pda_personal.c",
                    "-o",target/"pda_personal","-lX11","-lsqlite3","-lm"],check=True)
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
        home=snapshot("home")
        os.write(monitor,b"sendkey p 100\n")
        time.sleep(2)
        personal=snapshot("personal")
        assert personal!=home
        os.write(monitor,b"sendkey 1 150\n")
        time.sleep(6)
        notes=snapshot("notes")
        ok,log=vm.exec_command("pgrep -lf pda_personal",timeout=25)
        print(log,flush=True)
        os.write(monitor,b"sendkey ctrl-tab 100\n")
        time.sleep(2)
        running=snapshot("running")
        assert ok and any(line.split()[0].isdigit() and "pda_personal" in line
                          for line in log.splitlines() if line.strip()),log
        # Ignore the clock in the first 48 rows.
        body=640*(480-48)*3
        assert len({frame[-body:] for frame in (home,personal,notes,running)})==4
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
