"""Run the idle daemon on spitz, with a test-only input adapter on FAT."""
import subprocess
import tempfile
from pathlib import Path
from tests.framework import QemuVM
from tests import profile
from tests.str import KERNEL, check

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as tmp:
    fat = Path(tmp)/"fat"
    (fat/"logs").mkdir(parents=True)
    image = Path(tmp)/"auto.img"
    subprocess.run(["cp","-c",profile.IMAGE,image],check=True)
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda_idle/pda_idle.c",
                    "tests/str_inputs.c","-Wl,--wrap=sysctlbyname","-lXss","-lXext","-lX11",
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
        run("echo 0 >/tmp/test-ac; touch /tmp/test-rtc; echo 2 >/tmp/test-key; sleep 13",2)
        run("kill -TERM $pid; sleep 2; echo 3 >/var/run/pda_position; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 12",3)
        run("sleep 4; echo 0 >/var/run/pda_position; sleep 3; kill -TERM $pid",3)
        run("cp /bin/sleep /tmp/pda_player; /tmp/pda_player 25 & music=$!; "
            "echo 3 >/var/run/pda_position; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 9",3)
        run("kill -TERM $pid $music; echo 0 >/var/run/pda_position; sleep 2; "
            "echo sleep_after=60 >/etc/pda_idle.conf; DISPLAY=:0 /tmp/idle >/tmp/idle.log 2>&1 & pid=$!; sleep 20",4)
        print("PASS power interlock, short Power, RTC re-entry, lid, music and inactivity")
    finally:
        vm.stop()
