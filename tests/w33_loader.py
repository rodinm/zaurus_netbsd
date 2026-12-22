"""Run the installer on a disposable copy and capture Sharp's boot commands."""
from pathlib import Path
import shutil
import sys
import tempfile
import subprocess

sys.path.insert(0,"scripts")
from w32_card import install
from w33_card import install as upgrade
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
    (cf/"w32.go").rename(cf/"w32.ran")
    (cf/"logs/w32.log").write_text("SUMMARY PASS 52/52\n")
    update=cf/"inbox/update"
    update.rename(cf/"inbox/previous")
    upgrade(cf)
    upgrade(cf,True)
    (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
    cmd=(cf/"zboot").read_text().replace("cf=/mnt/cf",f"cf={cf}").replace("/tmp/zboot-w33",str(cf/"boot"))
    def boot():
        lines=subprocess.check_output(["sh","-c",cmd],stdin=subprocess.DEVNULL).splitlines()
        return lines[0].decode().split(".")[-1]
    assert boot()=="w33" and (cf/"w33.try").exists()
    assert boot()=="w21"
    (cf/"w33.try").rename(cf/"w33.ok")
    assert boot()=="w33" and boot()=="w33"
    (cf/"W33.OFF").touch()
    assert boot()=="w21"
    assert not (cf/"w32.start").exists()
print("PASS W33 first attempt, fallback, persistent boot, manual W21")
