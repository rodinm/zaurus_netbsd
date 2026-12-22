"""Test real shelf files in a disposable FAT clone, including cross-app switching."""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

from tests import profile
from tests.framework import QemuVM


def sample(fat):
    for folder in ("Books", "Photos", "Video", "music", "logs", "inbox"):
        (fat / folder).mkdir()
    with zipfile.ZipFile(fat / "Books/Reader.epub", "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("mimetype", "application/epub+zip")
        z.writestr("META-INF/container.xml", '<container><rootfiles><rootfile full-path="O/book.opf"/></rootfiles></container>')
        z.writestr("O/book.opf", '<package><metadata><title>Test</title><creator>Author</creator></metadata>'
                   '<manifest><item id="a" href="a.xhtml"/><item id="b" href="b.xhtml"/></manifest>'
                   '<spine><itemref idref="b"/><itemref idref="a"/></spine></package>')
        for name, text in (("a", "End"), ("b", "Книга на русском языке")):
            z.writestr(f"O/{name}.xhtml", "<html><body>" + f"<p>{text}</p>"*40 + "</body></html>")
    subprocess.run(["python3", "scripts/prepare_reference.py", "docs/Pocket.tsv",
                    fat / "Books/Words.zdb", "--reverse"], check=True)
    shutil.copy("build/mc/libxmp-lite-4.6.2/test/test.xm", fat / "music/test.xm")
    bmp = struct.pack("<2sIHHI",b"BM",54+64*64*3,0,0,54)
    bmp += struct.pack("<IiiHHIIiiII",40,64,64,1,24,0,64*64*3,0,0,0,0)
    (fat/"Photos/demo.bmp").write_bytes(bmp + bytes([0,0,255])*4096)
    with (fat / "Video/test.zav").open("wb") as f:
        f.write(b"ZAV1")
        for i in range(60):
            f.write((0x07e0+i).to_bytes(2, "little") * (320*240) + bytes(4410))
    subprocess.run(["scripts/cross-cc.sh", "-O2", "-o", fat / "pen", "tests/sketch_input.c", "-lX11"], check=True)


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
          "cp /exchange/pen /tmp/pen; chmod +x /tmp/pen")
    shot("home")
    shot("music", "4")
    shot("play", "f ret")
    shot("pause", "spc")
    shot("running", "ctrl-tab")
    shot("books", "l")
    shot("epub", "ret")
    guest("/tmp/pen 311 56 3 311 86 3 385 23 3")
    shot("quote")
    shot("find", "f tab r y b u f ret")
    shot("dictionary", "q down ret m u s i c ret")
    shot("reverse", "f tab v e p s r f ret")
    shot("switch", "ctrl-tab")
    shot("returned", "1")
    shot("module", "s down ret")
    shot("photos", "s 3")
    shot("full", "ret")
    shot("video", "q 4 ret")
    def pixel(name,x,y):
        raw=(report/(name+".ppm")).read_bytes().split(b"\n",3)[3]
        at=3*(640*y+x)
        return raw[at:at+3]
    assert pixel("photos",20,49)==pixel("music",20,49)
    assert pixel("full",200,160)[0]>200
    assert pixel("video",200,160)[1]>190
    assert pixel("find",12,54)!=pixel("epub",12,54)
    for name in ("dictionary","reverse"):
        # A failed lookup covers the Home and Quote buttons.
        assert pixel(name,360,10)==pixel("epub",360,10)
    assert (report/"dictionary.ppm").read_bytes() != (report/"reverse.ppm").read_bytes()

    shot("after", "q q")
    t = guest("sqlite3 /var/db/pda-media.sqlite 'select star,sec from tracks'; "
              "sqlite3 /var/db/pda-personal.sqlite 'select hex(info) from items'; ps ax|grep pda; tail -8 /var/log/pdagui.log")
    if "Книга".encode().hex().upper() not in t or "1|" not in t:
        raise RuntimeError("playlist or quote missing")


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
            print("PASS Media and Library")
        finally:
            vm.stop()
            os.close(fd)
            os.close(output)
            (report/"serial.log").write_text(vm.get_output_text())


if __name__=="__main__":
    main()
