"""Measure launcher to first X flush and shell startup on a private CF clone."""
import os
import re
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
    # Instrument only the temporary binaries on the disposable overlay.
    for name,before,after in [
        ("pda_home","    if (action < 5) {",'    stamp("start");\n    if (action < 5) {'),
        ("pda_files","    XFlush(g_dpy);\n}",'    XSync(g_dpy,False); stamp("files");\n}')]:
        src=Path("apps/pda",name+".c").read_text()
        assert src.count(before)==1
        src=src.replace(before,after,1)
        source=Path(work)/(name+".c")
        source.write_text(src)
        subprocess.run(["scripts/cross-cc.sh","-O2","-Iapps/pda","-include","tests/launch_stamp.h",
                        str(source),"-o",target/name,"-lX11","-lsqlite3"],check=True)
    subprocess.run(["scripts/build_terminal.sh"], check=True)
    shutil.copyfile("build/native/rettyx-term",target/"rettyx-term")
    marker=Path(work)/"stamp.c"
    marker.write_text('int main(void){ stamp("shell"); return 0; }')
    subprocess.run(["scripts/cross-cc.sh","-O2","-include","tests/launch_stamp.h",
                    str(marker),"-o",target/"stamp"],check=True)
    etc=fat/"inbox/update/etc"
    etc.mkdir()
    for name in ["pda-term","pda-shell"]:
        shutil.copyfile(Path("apps/pda",name),target/name)
    shutil.copyfile("apps/pda/pda-tmux.conf",etc/"pda-tmux.conf")
    (etc/"pda-ksh").write_text(Path("apps/pda/pda-ksh").read_text()+"\n/usr/bin/stamp\n")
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

    def key(k, delay):
        os.write(monitor,f"sendkey {k} 100\n".encode())
        time.sleep(delay)

    try:
        vm.start_with_retry()
        ok,log=vm.exec_command("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
            "cat $(cat /var/run/exchange.logdir)/update.txt",timeout=80)
        print(log,flush=True)
        assert ok and "updated: /usr/bin/pda_home" in log,log
        time.sleep(2)
        for _ in range(3):
            key("2",3)
            key("q",2)
            key("3",5)
            for k in ("e","x","i","t","ret"): key(k,.3)
            time.sleep(2)
        ok,log=vm.exec_command("cat /tmp/launch.log; tail -4 /var/log/pdagui.log",timeout=25)
        print(log,flush=True)
        marks=re.findall(r"^(start|files|shell) (\d+)$",log,re.M)
        assert ok and [name for name,_ in marks]==["start","files","start","shell"]*3,marks
        for name in ("files","shell"):
            print(name,"ms",[int(t)-int(marks[i-1][1])
                  for i,(what,t) in enumerate(marks) if what==name],flush=True)
        key("3",5)
        key("ctrl-t",3)
        pic=profile.report_dir().resolve()/"terminal.ppm"
        os.write(monitor,f"screendump {pic}\n".encode())
        time.sleep(1)
        print(pic,flush=True)
        ok,log=vm.exec_command("pgrep -lf rettyx-term; tmux -L pda list-windows; tmux -L pda capture-pane -p",timeout=20)
        print(log,flush=True)
        assert ok and "/usr/bin/rettyx-term" in log and "2: ksh" in log and "Complete" in log and "zaurus:" in log,log
        key("ctrl-p",1)
        for k in ("e","c","h","o","spc","u","s","tab","ret"):
            key(k,.24)
        ok,log=vm.exec_command("tmux -L pda capture-pane -p",timeout=20)
        print(log,flush=True)
        assert ok and "echo usr/" in log,log
        key("ctrl-tab",2)
        key("1",2)
        key("ctrl-n",1)
        ok,log=vm.exec_command("tmux -L pda list-windows",timeout=20)
        assert ok and "2: ksh*" in log,log
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
