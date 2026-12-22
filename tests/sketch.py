"""Run from the project root with python3 -m tests.sketch [home-image]."""
import shutil
import re
import subprocess
import sys
import tempfile
from pathlib import Path

from tests import profile
from tests.framework import QemuVM


def exercise(vm):
    def run(cmd):
        ok, text = vm.exec_command(cmd, timeout=45)
        print(text, flush=True)
        if not ok:
            raise RuntimeError(text)
        return text

    run("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
        "cp /exchange/pen /tmp/pen; chmod +x /tmp/pen")
    run("/tmp/pen 192 460 3 397 330 3; sleep 1")
    run("/tmp/pen 96 20 3 100 200 1 200 200 0 300 200 2 510 20 3")
    run("/tmp/pen 350 20 3 200 200 3 510 20 3 390 20 3 510 20 3 450 20 3 510 20 3 606 20 3")
    # Palette index at (200, 200) on the bottom-up BMP after each operation.
    out = run("cd /exchange/Sketches; for f in *.BMP; do "
              "od -An -tu1 -j 148114 -N 1 $f; done")
    pixels = [int(n) for n in re.findall(r"(?m)^ *(\d+) *$", out)]
    if pixels != [2, 0, 2, 0]:
        raise RuntimeError(f"draw/erase/undo/clear produced {pixels}")
    run("sleep 1; /tmp/pen 192 460 3 397 330 3; sleep 1; /tmp/pen 400 454 3 320 454 3 120 170 3 510 455 3 100 110 3 607 22 3")
    out = run("sqlite3 /var/db/pda-pen.sqlite 'select width,num,style,length(preview) from pages order by num'")
    if "640|1|1|9216" not in out or "640|2|1|9216" not in out:
        raise RuntimeError("notebook page persistence")
    run("sleep 1; /tmp/pen 192 460 3 551 330 3; sleep 1; /tmp/pen 100 116 3 500 180 3 321 455 3 235 455 3 590 455 3")
    out = run("sqlite3 /var/db/pda-library.sqlite 'select pos,mark,scale from reading'")
    if not re.search(r"(?m)^[1-9]\d*\|[1-9]\d*\|2$",out):
        raise RuntimeError("missing reading position or bookmark")
    run("/tmp/pen 610 22 3; sleep 1")
    out = run("cmp INK0001.BMP INK0003.BMP && echo UNDO_OK; echo 2 >/var/run/pda_position; sleep 2")
    if not re.search(r"(?m)^UNDO_OK$", out):
        raise RuntimeError("undo did not restore the page")
    run("/tmp/pen 620 335 3 520 357 3; sleep 1")
    out = run("/tmp/pen 200 300 1 240 300 2 23 122 3; wc -c < INK0005.BMP")
    if not re.search(r"(?m)^ *261194 *$", out):
        raise RuntimeError("missing portrait BMP")


def main():
    source = Path(sys.argv[1] if len(sys.argv) > 1 else profile.IMAGE)
    kernel = Path("build/str/netbsd-ZAURUS_QEMU_STR")
    if not kernel.is_file():
        raise RuntimeError("run make kernels-str first")
    with tempfile.TemporaryDirectory(dir=source.parent) as tmp:
        image = Path(tmp) / "test.img"
        fat = Path(tmp) / "fat"
        (fat / "inbox").mkdir(parents=True)
        (fat / "logs").mkdir()
        (fat / "Books").mkdir()
        shutil.copy("docs/FirstBook.fb2", fat / "Books")
        subprocess.run(["scripts/cross-cc.sh", "-O2", "-o", fat / "pen",
                        "tests/sketch_input.c", "-lX11"], check=True)
        subprocess.run(["cp", "-c", source, image], check=True)
        subprocess.run(["build/tools/bin/nbmakefs", "-t", "msdos", "-o",
                        "volume_label=ZAURUS,fat_type=16", "-O", "1048576",
                        "-s", "67108864", image, fat], check=True)
        vm = QemuVM(drive_path=str(image), kernel_path=str(kernel))
        try:
            vm.start()
            if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=75)[0]:
                raise RuntimeError("boot timeout")
            exercise(vm)
            print("PASS Pen and Library")
        finally:
            vm.stop()


if __name__ == "__main__":
    main()
