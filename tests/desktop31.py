"""Exercise Desktop 3.1 on a disposable CF snapshot on a private CF clone."""
import os
import re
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
        def key(k,wait=.65):
            os.write(monitor,f"sendkey {k} 120\n".encode())
            time.sleep(wait)
        def command(cmd):
            ok,log=vm.exec_command(cmd,timeout=25)
            print(log,flush=True)
            assert ok
            return log
        home=snapshot("home")
        key("c")
        controls=snapshot("control")
        key("down")
        key("down")
        key("right",1)
        key("down")
        key("right")
        config=command("cat /var/db/pda-desktop; grep battery_eco /etc/pda_idle.conf")
        assert re.search(r"(?m)^\d+ \d+ \d+ 1$",config) and "battery_eco = " in config,config
        key("2",3)
        monitor_pic=snapshot("monitor")
        key("right")
        assert snapshot("processes")!=monitor_pic
        key("4")
        about=snapshot("about")
        key("q")
        wall=snapshot("wall")
        key("p")
        key("ret",4)
        command("ps -ax -o pid,rss,time,comm | grep '[p]da_home'")
        key("ctrl-tab",2)
        key("c")
        key("3")
        tasks=snapshot("tasks")
        key("x")
        snapshot("close")
        key("n")
        assert re.search(r"(?m)^\d+ .*pda_personal",command("pgrep -lf pda_personal"))
        key("ret",2)
        key("ctrl-tab",2)
        key("c")
        key("3")
        key("x")
        key("y",2)
        snapshot("closed")
        log=command("pgrep -lf pda_personal; pgrep -lf pda_home; tail -4 /var/log/pdagui.log")
        assert not re.search(r"(?m)^\d+ .*pda_personal",log) and re.search(r"(?m)^\d+ .*pda_home",log),log
        key("q")
        command("echo 2 >/var/run/pda_position")
        time.sleep(2)
        key("c")
        snapshot("portrait")
        key("2",3)
        snapshot("portrait-monitor")
        assert len({home,controls,monitor_pic,about,wall,tasks})==6
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
