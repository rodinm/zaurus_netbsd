"""Diagnostic files must not push the current boot out of FAT retention."""
from pathlib import Path
import subprocess
import tempfile

src=Path("scripts/02_create_image.sh").read_text()
a=src.index('for boot in "$logs"/')
b=src.index("\n\t  sync",a)
with tempfile.TemporaryDirectory() as work:
    root=Path(work)
    files=[root/f"scan-{i}" for i in range(25)]
    files.append(root/"0000-20261222-1122")
    for p in files:
        p.write_text("keep")
    dirs=[root/f"{i:04d}-20261222-1122" for i in range(1,23)]
    for p in dirs:
        p.mkdir()
    subprocess.run(["sh","-ec",'logs=$1; KEEP_LOGS=20; '+src[a:b],"sh",work],check=True)
    assert all(p.read_text()=="keep" for p in files)
    assert [p for p in dirs if p.exists()]==dirs[-20:]
print("PASS FAT boot log retention")
