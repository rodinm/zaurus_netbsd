"""Exercise the low-space L2 migration and boot commands on a temporary copy."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0,"scripts")
with tempfile.TemporaryDirectory(dir="build") as d:
    cf=Path(d).resolve()
    (cf/"logs").mkdir()
    for k in ("zboot.bak","zbsdmod.o","netbsd.w21"):
        (cf/k).write_bytes(b"\x7fELF")
    for tag in ("l1","l2"):
        key="linux."+tag
        (cf/key).write_bytes((Path("build")/(tag+"cf")/key).read_bytes())
    (cf/"l2.ran").write_bytes(b"L2\n")
    (cf/"logs/l1.log").write_bytes(b"L1 DONE 4/4\n")
    (cf/"logs/l2.log").write_bytes(b"L2 DONE 13/13\n")
    for k,n in (("zboot","zboot-cf.sh"),("go.sh","boot.sh")):
        data=(Path("experimental/l1")/n).read_bytes()
        (cf/k).write_bytes(data.replace(b"l1",b"l2").replace(b"L1",b"L2"))
    cmd=[sys.executable,"scripts/w31_card.py",d]
    (cf/"l1.go").touch()
    assert subprocess.run(cmd,capture_output=True).returncode
    (cf/"l1.go").unlink()
    with patch("shutil.disk_usage") as usage, patch.object(sys,"argv",cmd[1:]):
        usage.return_value.free=1490*1024
        runpy.run_path(cmd[1])
    assert not (cf/"linux.l1").exists() and not (cf/"linux.l2").exists()
    subprocess.run(cmd+["--verify"],check=True)
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    shell=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace(
        "/tmp/zboot-w31",str(cf/"loader"))
    def boot():
        return subprocess.check_output(["sh","-c",shell],stdin=subprocess.DEVNULL).splitlines()
    assert boot()==[b"xboot path:/mnt/cf/netbsd.w31",b"quit"]
    assert (cf/"w31.ran").read_bytes()==b"W31\n" and not (cf/"w31.go").exists()
    assert boot()[0]==b"xboot path:/mnt/cf/netbsd.w21"
    assert (cf/"logs/l2.log").read_bytes()==b"L2 DONE 13/13\n"
print("PASS W31 one shot, W21 fallback, L2 log retained")
