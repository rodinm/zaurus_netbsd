"""Run the installer on a disposable copy and capture Sharp's boot commands."""
from pathlib import Path
import shutil
import sys
import tempfile
import subprocess

sys.path.insert(0,"scripts")
from w32_card import install
with tempfile.TemporaryDirectory(dir="build") as d:
    cf=Path(d).resolve()
    (cf/"logs").mkdir()
    (cf/"inbox").mkdir()
    for name in ("netbsd.w21","zboot.bak","zbsdmod.o"):
        (cf/name).write_bytes(b"\x7fELF")
    (cf/"logs/w31.log").write_text("SUMMARY PASS 16/16\n")
    (cf/"logs/l2.log").write_text("L2 DONE 13/13\n")
    (cf/"w31.ran").write_text("W31\n")
    shutil.copyfile("build/w31/C860_W100/netbsd.w31",cf/"netbsd.w31")
    for name,source in (("go.sh","go.sh"),("zboot","zboot-cf.sh")):
        data=(Path("experimental/w28")/source).read_text().replace("w28","w31").replace("W28","W31")
        (cf/name).write_text(data.replace("Keep CF inserted until W31 says REMOVE CF NOW.",
                                          "W31 CF AUTO. Leave CF inserted until power off."))
    (cf/"inbox/update").mkdir()
    try:
        install(cf)
    except SystemExit as e:
        assert str(e)=="pending update"
    else:
        raise AssertionError("Accepted a pending update")
    (cf/"inbox/update").rmdir()
    install(cf)
    install(cf,True)
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    cmd=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace("/tmp/zboot-w32",str(cf/"boot"))
    def boot():
        return subprocess.check_output(["sh","-c",cmd],stdin=subprocess.DEVNULL).splitlines()
    assert boot()==[b"xboot path:/mnt/cf/netbsd.w32",b"quit"]
    assert (cf/"w32.start").read_text()=="W32\n" and not (cf/"w32.go").exists()
    (cf/"w32.start").rename(cf/"w32.used")
    assert boot()[0]==b"xboot path:/mnt/cf/netbsd.w21"
    assert not (cf/"w32.start").exists()
print("PASS W32 one shot, W21 fallback")
