"""Verify the ARM binary and the refusal paths on spitz. No W100 emulation."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    fat = Path(work) / "fat"
    (fat / "logs").mkdir(parents=True)
    shutil.copyfile("build/w100/w100bench", fat / "w100bench")
    image = Path(work) / "test.img"
    subprocess.run(["cp", "-c", profile.IMAGE, image], check=True)
    subprocess.run(["build/tools/bin/nbmakefs", "-t", "msdos", "-o",
                    "volume_label=ZAURUS,fat_type=16", "-O", "1048576",
                    "-s", "67108864", image, fat], check=True)
    vm = QemuVM(drive_path=str(image))
    try:
        vm.start()
        if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=90)[0]:
            raise RuntimeError("boot timeout")
        ok, log = vm.exec_command(
            "cp /exchange/w100bench /tmp/wb && chmod +x /tmp/wb && /tmp/wb --ram && "
            "! /tmp/wb --probe && ! /tmp/wb --cpu && ! /tmp/wb --2d && echo W100'_OK'", timeout=30)
        print(log)
        if not (ok and 'W100_OK' in log and 'PASS, scratch restored' in log
                and log.count('No C860 W100 detected') == 3):
            raise RuntimeError("W100 self-test failed")
    finally:
        vm.stop()
