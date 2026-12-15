"""Exercise Pocket Unix and raster maps on a disposable card."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import zipfile

from tests import profile
from tests.framework import QemuVM


def sample(fat):
    with zipfile.ZipFile("build/zaurus-pocket-maps.zip") as z:
        z.extractall(fat)
    (fat/"logs").mkdir()
    (fat/"Maps/demo.gpx").write_text('<gpx><trk><trkseg><trkpt lat="45" lon="10"/><trkpt lat="60" lon="30"/></trkseg></trk></gpx>')


def exercise(vm, fd, report, output):
    def guest(cmd):
        ok, text = vm.exec_command(cmd, timeout=40)
        print(text, flush=True)
        if not ok:
            raise RuntimeError(cmd)
        return text

    def shot(name, keys=""):
        try:
            while os.read(output,65536):
                pass
        except BlockingIOError:
            pass
        for key in keys.split():
            os.write(fd, f"sendkey {key} 100\n".encode())
            time.sleep(.48)
        time.sleep(.75)
        os.write(fd, f"screendump {report}/{name}.ppm\n".encode())
        time.sleep(.4)
        assert (report / (name+".ppm")).stat().st_size > 900000

    guest("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
          "ls -l /usr/share/pocket; cat /exchange/logs/*/update.txt; lua -e 'assert(loadfile([[/usr/share/pocket/unix.lua]]))'")
    shot("home")
    shot("unix", "u")
    shot("monitor", "2")
    shot("edit", "q 1 ret")
    shot("sdk", "ctrl-r y")
    shot("click", "2")
    shot("back", "q ret")
    shot("desktop", "ctrl-tab")
    shot("maps", "m")
    shot("track", "m down ret i p")
    shot("pins", "b")
    t = guest("ls /root/Pocket; sqlite3 /var/db/pda-maps.sqlite 'select count(*) from pins'; ps ax|grep pda; tail -12 /var/log/pdagui.log")
    assert "Hello.lua" in t and "1" in t.splitlines() and "Pocket:" not in t
    assert "pda_maps " in t and "pda_unix " in t
    def pixels(name):
        return (report/(name+".ppm")).read_bytes().split(b"255\n",1)[1]
    assert pixels("sdk") != pixels("click")
    assert pixels("maps") != pixels("track")
    assert pixels("track").count(bytes.fromhex("b01c78")) > 20


def main():
    source = Path(sys.argv[1]) if len(sys.argv)>1 else profile.IMAGE
    report = profile.report_dir()
    print(report, flush=True)
    with tempfile.TemporaryDirectory(dir=source.parent) as tmp, tempfile.TemporaryDirectory(dir="/tmp") as pipes:
        fat = Path(tmp)/"fat"
        fat.mkdir()
        sample(fat)
        image = Path(tmp)/"test.img"
        subprocess.run(["cp", "-c", source, image], check=True)
        subprocess.run(["build/tools/bin/nbmakefs", "-t", "msdos", "-o", "volume_label=ZAURUS,fat_type=16",
                        "-O", "1048576", "-s", "67108864", image, fat], check=True)
        pipe = Path(pipes)/"monitor"
        for suffix in (".in", ".out"):
            os.mkfifo(str(pipe)+suffix)
        fd = os.open(str(pipe)+".in", os.O_RDWR | os.O_NONBLOCK)
        output = os.open(str(pipe)+".out", os.O_RDWR | os.O_NONBLOCK)
        vm = QemuVM(drive_path=str(image), extra_args=["-rotate","90","-monitor",f"pipe:{pipe}"])
        try:
            vm.start()
            if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN,timeout=90)[0]:
                raise RuntimeError("boot timeout")
            exercise(vm, fd, report, output)
            print("PASS Pocket and Maps")
        finally:
            vm.stop()
            os.close(fd)
            os.close(output)
            (report/"serial.log").write_text(vm.get_output_text())


if __name__=="__main__":
    main()
