"""Exercise Desktop 3.2 on a private CF clone."""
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
    subprocess.run(["scripts/build_desktop32.sh"],check=True)
    shutil.copytree("build/d32/pkg/inbox/update",fat/"inbox/update",dirs_exist_ok=True)
    (fat/"Books").mkdir()
    (fat/"Books/night.txt").write_text("reTTYx reader test\nHello Zaurus!")
    (fat/"Documents").mkdir()
    (fat/"Documents/night.log").write_text("Sleep report")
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
        key("e")
        snapshot("choose")
        key("down")
        key("ret")
        assert "1 0 2 3" in command("cat /var/db/pda-desktop")
        key("s")
        for letter in "night": key(letter,.25)
        snapshot("find")
        key("ret",3)
        snapshot("reader")
        assert "/exchange/Books/night.txt" in command("cat /tmp/pda-state/documents")
        key("ctrl-tab",1)
        snapshot("preview")
        key("s")
        snapshot("recent")
        key("ctrl-q")
        key("q")
        key("3",4)
        snapshot("terminal")
        assert "Pocket UNIX" in command("tmux -L pda capture-pane -p")
        key("ctrl-tab",1)
        snapshot("windows")
        key("c")
        key("3")
        live=snapshot("sessions")
        key("s",2)
        assert snapshot("saved")!=live
        assert "2 15" in command("cat /var/db/pda-workspace")
        key("l")
        key("down")
        key("x")
        key("y",2)
        assert not any(row[:1].isdigit() for row in command("pgrep -lf pda_library").splitlines())
        # Library handles RETTYX_CLOSE itself. Reopen Sessions from Running.
        key("c")
        key("3")
        key("r")
        key("down")
        key("ret",3)
        assert any(row[:1].isdigit() for row in command("pgrep -lf pda_library").splitlines())
        key("ctrl-tab",1)
        key("c")
        key("5")
        power_center=snapshot("energy")
        before=command("grep '^battery_eco' /etc/pda_idle.conf")
        key("right",2)
        after=command("grep '^battery_eco' /etc/pda_idle.conf")
        assert [s for s in before.splitlines() if s.startswith("battery_eco")] != [
            s for s in after.splitlines() if s.startswith("battery_eco")]
        assert snapshot("profile")!=power_center
        key("left")
        key("q")
        key("q")
        command("touch /var/run/pda-transfer-done")
        time.sleep(2)
        snapshot("notice")
        key("6")
        power=snapshot("power")
        key("y",.6)
        assert snapshot("shutdown") not in (home,power)
        print("PASS Desktop 3.2",flush=True)
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
