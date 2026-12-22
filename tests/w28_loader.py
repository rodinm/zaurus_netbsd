import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory(dir="build") as tmp:
    cf=Path(tmp).resolve()
    for name in ("netbsd.w21","netbsd.w24","zboot.bak","zbsdmod.o"):
        (cf/name).write_bytes(b"\x7fELF")
    (cf/"zboot").write_bytes(Path("experimental/w27/zboot-cf.sh").read_bytes())
    (cf/"go.sh").write_bytes(Path("experimental/w27/go.sh").read_bytes())
    (cf/"netbsd.w27").write_bytes(Path("build/w27/C860_W100/netbsd.w27").read_bytes())
    (cf/"w27.ran").write_text("W27")
    (cf/"w24.hold").write_text("W24\n")
    cmd=[sys.executable,"scripts/w28_card.py",tmp]
    subprocess.run(cmd,check=True)
    subprocess.run(cmd+["--verify"],check=True)
    assert (cf/"w24.hold").read_text()=="W24\n"
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    script=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace("/tmp/zboot-w28",str(cf/"loader"))
    def boot():
        return subprocess.check_output(["sh","-c",script],stdin=subprocess.DEVNULL).splitlines()
    assert boot()==[b"xboot path:/mnt/cf/netbsd.w28",b"quit"]
    assert (cf/"w28.ran").exists() and boot()[0].endswith(b"netbsd.w21")
    (cf/"w24.hold").rename(cf/"w24.once")
    assert boot()[0].endswith(b"netbsd.w24")
    assert boot()[0].endswith(b"netbsd.w21")
