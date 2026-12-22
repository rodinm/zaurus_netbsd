"""Test against copies only. Use a mock zboot to inspect the boot commands."""
import subprocess
import sys
import tempfile
from pathlib import Path

with tempfile.TemporaryDirectory(dir="build") as d:
    cf=Path(d).resolve()
    (cf/"logs").mkdir()
    for k in ("linux.l1","zboot.bak","zbsdmod.o","netbsd.w21"):
        (cf/k).write_bytes(b"\x7fELF")
    (cf/"l1.ran").write_bytes(b"L1\n")
    (cf/"logs/l1.log").write_bytes(b"L1 DONE 4/4\n")
    for k,n in (("zboot","zboot-cf.sh"),("go.sh","boot.sh")):
        (cf/k).write_bytes((Path("experimental/l1")/n).read_bytes())
    cmd=[sys.executable,"scripts/l2_card.py",d]
    (cf/"l1.go").touch()
    assert subprocess.run(cmd,capture_output=True).returncode
    (cf/"l1.go").unlink()
    subprocess.run(cmd,check=True)
    subprocess.run(cmd+["--verify"],check=True)
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    shell=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace(
        "/tmp/zboot-l2",str(cf/"loader"))
    def boot():
        return subprocess.check_output(["sh","-c",shell],stdin=subprocess.DEVNULL).splitlines()
    assert boot()==[b"xboot path:/mnt/cf/linux.l2",b"quit"]
    assert (cf/"l2.ran").read_bytes()==b"L2\n" and not (cf/"l2.go").exists()
    assert boot()[0]==b"xboot path:/mnt/cf/netbsd.w21"
    assert (cf/"logs/l1.log").read_bytes()==b"L1 DONE 4/4\n"
print("PASS L2 one shot, W21 fallback, L1 log retained")
