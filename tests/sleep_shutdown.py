"""Simulated W21 RTC, APM, lid and shutdown. Real spitz STR and desktop."""
from tests.str import KERNEL
import os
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
    daily=os.getenv("TEST_STR_VERSION")=="33"
    if not daily:
        subprocess.run(["scripts/build_desktop32.sh"],check=True)
    shutil.copytree("build/d32/pkg/inbox/update",fat/"inbox/update",dirs_exist_ok=True)
    if daily:
        subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda/pda_home.c",
            "tests/str_inputs.c","-DW21_TEST=33","-Wl,--wrap=sysctlbyname","-lX11","-lsqlite3",
            "-o",target/"pda_home"],check=True)
    (fat/"Books").mkdir()
    (fat/"Books/night.txt").write_text("reTTYx reader test\nHello Zaurus!")
    (fat/"Documents").mkdir()
    (fat/"Documents/night.log").write_text("Sleep report")
    # Test-only adapter. Never install this binary in the update.
    source=Path("apps/pda_idle/pda_idle.c").read_text()
    source=source.replace('desktop_poweroff(msg);','FILE *f=fopen("/tmp/off","w"); if (f) { fputs(msg,f); fputc(10,f); fclose(f); } exit(0);')
    source=source.replace("on_battery = power_state(&empty)==0 && percent>=0;","on_battery = 1;")
    source=source.replace("if (power_state(&empty)!=0 || percent<0) on_battery=0;", "empty=0;")
    source=source.replace("can_sleep() && power_state(&empty)==0","can_sleep()")
    (Path(work)/"idle.c").write_text(source)
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","-Iapps/pda_idle",
                    Path(work)/"idle.c","tests/str_inputs.c","-DW21_TEST="+os.getenv("TEST_STR_VERSION","22"),"-Wl,--wrap=sysctlbyname",
                    "-lXss","-lXext","-lX11","-o",fat/"idle"],check=True)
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
    vm = QemuVM(kernel_path=str(KERNEL.resolve()),drive_path=str(image), extra_args=["-rotate", "90", "-monitor", "pipe:" + pipe])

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
            ok,log=vm.exec_command(cmd,timeout=48)
            print(log,flush=True)
            assert ok
            return log
        key("c")
        key("5")
        snapshot("w21-timer")
        path="/var/db/pda-w33-minutes" if daily else "/var/db/pda-sleep-minutes"
        for delay in ([15,30,60,120,0,15,30] if daily else [60,120,0,15,30]):
            key("t")
            assert str(delay) in command("cat "+path).splitlines()
        key("q")
        key("3",4)
        key("ctrl-tab",1)
        key("s")
        for letter in "night": key(letter,.25)
        key("ret",3)
        assert "15 2" in command("cat /tmp/pda-state/live")
        command("pkill -TERM -x '(.*/)?pda_idle'; cp /exchange/idle /tmp/idle; chmod +x /tmp/idle; echo 3 >/var/run/pda_position; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!")
        log=command("i=0; until test -f /tmp/off || test $i -gt 35; do i=$((i+1)); sleep 1; done; tail -18 /tmp/idle.log; cat /tmp/pda-state/sleep.csv /var/db/pda-after-sleep /tmp/off")
        assert (",Lid,1800,80000000,4," if daily else ",Lid,1800,80000000,3,") in log and "sleep timer" in log
        assert "/exchange/Books/night.txt" in log
        command("echo 0 >/var/run/pda_position; pkill -TERM -x '(.*/)?pda_library'; pkill -TERM -x '(.*/)?rettyx-term'; pkill -TERM -x '(.*/)?pda_home'; sleep 3; pkill -TERM -x '(.*/)?xterm'; sleep 4; pgrep -lf 'pda_home|term|pda_library'")
        snapshot("w21-restore")
        assert "OFFERED" in command("test ! -f /var/db/pda-resume-once && echo OFFERED").splitlines()
        key("ret",3)
        snapshot("w21-reader")
        assert any(row[:1].isdigit() for row in command("pgrep -lf pda_library").splitlines())
        print("PASS sleep timer and session",flush=True)
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
