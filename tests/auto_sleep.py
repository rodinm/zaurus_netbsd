"""Run the idle daemon on spitz, with a test-only input adapter on FAT."""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path
from tests.framework import QemuVM
from tests import profile
from tests.str import KERNEL, check

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as tmp:
    daily=os.getenv("TEST_STR_VERSION")=="33"
    fat = Path(tmp)/"fat"
    (fat/"logs").mkdir(parents=True)
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","tests/w100_flip.c",
                    "-o",fat/"pages"],check=True)
    if daily:
        target=fat/"inbox/update/usr/bin"
        target.mkdir(parents=True)
        (fat/"w33.try").write_text("W33")
        subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda/pda_home.c",
            "tests/str_inputs.c","-DW33_TEST","-Wl,--wrap=sysctlbyname","-lX11","-lsqlite3",
            "-o",target/"pda_home"],check=True)
    shutil.copyfile("apps/tools/pda-power",fat/"report")
    image = Path(tmp)/"auto.img"
    subprocess.run(["cp","-c",profile.IMAGE,image],check=True)
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda_idle/pda_idle.c",
                    "tests/str_inputs.c",*(["-DW33_TEST"] if daily else []),"-Wl,--wrap=sysctlbyname","-lXss","-lXext","-lX11",
                    "-o",fat/"idle"],check=True)
    subprocess.run(["build/tools/bin/nbmakefs","-t","msdos","-o","volume_label=ZAURUS,fat_type=16",
                    "-O","1048576","-s","67108864",image,fat],check=True)
    vm = QemuVM(kernel_path=str(KERNEL.resolve()),drive_path=str(image))
    def run(cmd,cycles):
        ok,log=vm.exec_command(cmd+'; echo count=$(sysctl -n hw.str.cycles); tail -5 /tmp/idle.log',timeout=55)
        print(log,flush=True)
        check(ok and f"count={cycles}" in log and "panic:" not in log,log)
    try:
        vm.start()
        check(vm.wait_for_pattern(vm.BOOT_DONE_PATTERN,timeout=90)[0],"boot")
        run("""until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done
pkill -TERM -x '(.*/)?pda_idle'; cp /exchange/idle /tmp/idle; chmod +x /tmp/idle
echo 3 >/tmp/test-ac; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 3
echo 1 >/tmp/test-key; sleep 4""".replace("\n","; "),0)
        if daily:
            # A complete lid cycle between polls leaves position == open.
            ok,log=vm.exec_command("echo 1 >/tmp/test-reopens; sleep 4; cat /tmp/idle.log")
            check(ok and log.count("lid reopen=1 missed=1")==1,log)
            print("PASS missed lid cycle, exactly one repaint request",flush=True)
        run("echo 0 >/tmp/test-ac; touch /tmp/test-rtc; echo 2 >/tmp/test-key; sleep 13",2)
        run("kill -TERM $pid; sleep 2; echo 3 >/var/run/pda_position; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 12",3)
        run("sleep 4; echo 0 >/var/run/pda_position; sleep 3; kill -TERM $pid",3)
        run("cp /bin/sleep /tmp/pda_player; /tmp/pda_player 25 & music=$!; "
            "echo 3 >/var/run/pda_position; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 9",3)
        run("kill -TERM $pid $music; echo 0 >/var/run/pda_position; sleep 2; "
            "echo sleep_after=60 >/etc/pda_idle.conf; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 20",4)
        ok,log=vm.exec_command("kill -TERM $pid; cp /exchange/pages /tmp/pages; chmod +x /tmp/pages; "
            "/tmp/pages && echo QVGA_OK; sh /exchange/report sleep; sh /exchange/report",timeout=30)
        print(log,flush=True)
        if daily:
            for marker in ("\nQVGA_OK",",Power,610,00000001,2,",",Lid,600,00000001,1,",
                           ",Idle,600,00000001,1,","Auto STR 3 sessions"):
                check(ok and marker in log,log)
            ok,log=vm.exec_command("ls /exchange/w33.ok; test ! -e /var/db/pda-resume-once && echo NO_SHUTDOWN")
            check(ok and "/exchange/w33.ok" in log and "NO_SHUTDOWN" in log,log)
            print("PASS W33 desktop, lid, Power, RTC, music interlock and idle")
            raise SystemExit(0)
        for marker in ("\nQVGA_OK",",Power,4500,00000001,2,",",Lid,900,00000001,1,",
                       ",Idle,900,00000001,1,","Auto STR 3 sessions","Total 1h 45m 00s"):
            check(ok and marker in log,log)
        print("PASS power interlock, short Power, RTC re-entry, lid, music and inactivity")
    finally:
        vm.stop()
