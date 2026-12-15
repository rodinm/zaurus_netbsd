"""ARM replay of two QVGA pages in RAM. No access to display registers."""
from pathlib import Path
import shutil
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    fat = Path(work) / "fat"
    (fat / "logs").mkdir(parents=True)
    shutil.copyfile("build/w100/pages-arm", fat / "pages")
    image = Path(work) / "test.img"
    subprocess.run(["cp", "-c", profile.IMAGE, image], check=True)
    subprocess.run(["build/tools/bin/nbmakefs", "-t", "msdos", "-o",
                    "volume_label=ZAURUS,fat_type=16", "-O", "1048576",
                    "-s", "67108864", image, fat], check=True)
    vm = QemuVM(drive_path=str(image))
    try:
        vm.start_with_retry()
        ok, log = vm.exec_command(
            "cp /exchange/pages /tmp/pages && chmod +x /tmp/pages && /tmp/pages",
            timeout=60)
        print(log)
        if not ok or "PAGES_OK" not in log:
            raise RuntimeError("ARM page replay failed")
    finally:
        vm.stop()
