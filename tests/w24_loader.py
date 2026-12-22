from pathlib import Path
import tempfile
import subprocess
import sys

with tempfile.TemporaryDirectory(dir="build") as folder:
    cf=Path(folder).resolve()
    (cf/"logs").mkdir()
    (cf/"zboot").write_bytes(Path("experimental/str/zboot-w23.sh").read_bytes())
    for name in ("netbsd.w21","zboot.bak"):
        (cf/name).write_bytes(b"\x7fELF")
    cmd=[sys.executable,"scripts/w24_card.py",folder]
    subprocess.run(cmd,check=True)
    assert subprocess.run(cmd,capture_output=True).returncode
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    script=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace("/tmp/zboot-w24",str(cf/"testloader"))
    def boot():
        return subprocess.check_output(["sh","-c",script],stdin=subprocess.DEVNULL).splitlines()
    assert boot()[0].endswith(b"netbsd.w24")
    assert boot()[0].endswith(b"netbsd.w21")
    (cf/"w24.once").touch()
    (cf/"logs/w24.log").write_text("interrupted")
    assert boot()[0].endswith(b"netbsd.w21")
    (cf/"W21.OFF").touch()
    assert not boot()
