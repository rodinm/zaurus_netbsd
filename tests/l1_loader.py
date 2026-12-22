"""Exercise L1 one-shot on a temporary copy of a returned W30 card."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

source=Path(sys.argv[1])
with tempfile.TemporaryDirectory(dir="build") as d:
    cf=Path(d).resolve()
    (cf/"logs").mkdir()
    for name in ("zboot","zboot.bak","zbsdmod.o","go.sh","w30.ran","netbsd.w30",
                 "netbsd.w21","netbsd.w24","w24.hold","logs/w30cf.log"):
        shutil.copyfile(source/name,cf/name)
    cmd=[sys.executable,"scripts/l1_card.py",d]
    (cf/"w30.go").touch()
    assert subprocess.run(cmd,capture_output=True).returncode
    (cf/"w30.go").unlink()
    subprocess.run(cmd,check=True)
    subprocess.run(cmd+["--verify"],check=True)
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    loader=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace(
        "/tmp/zboot-l1",str(cf/"loader"))
    def boot():
        return subprocess.check_output(["sh","-c",loader],stdin=subprocess.DEVNULL).splitlines()
    assert boot()==[b"xboot path:/mnt/cf/linux.l1",b"quit"]
    assert (cf/"l1.ran").read_bytes()==b"L1\n" and not (cf/"l1.go").exists()
    assert boot()[0]==b"xboot path:/mnt/cf/netbsd.w21"
    for name in ("netbsd.w21","netbsd.w24","w24.hold","logs/w30cf.log"):
        assert (source/name).read_bytes()==(cf/name).read_bytes()
print("PASS L1 one-shot, default W21 and retained W30 results")
