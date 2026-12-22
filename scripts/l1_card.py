"""Install Linux L1 CF on a completed W30 r3 card. Arm only after readback."""
from pathlib import Path
import argparse
import hashlib
import os
import shutil
import tempfile
from w30_card import check, place

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument("cf", type=Path)
parser.add_argument("--verify", action="store_true")
args = parser.parse_args()
cf = args.cf.resolve(strict=True)
src = root/"experimental/l1"
out = root/"build/l1cf"
kernel = (out/"linux.l1").read_bytes()
check(kernel.startswith(b"\x7fELF") and 1048576 < len(kernel) < 5242880, "L1 ELF size")
check((out/"serial.log").stat().st_mtime_ns >= (out/"linux.l1").stat().st_mtime_ns
      and "SPITZ RAM BOOT PASS / FAT checkpoints" in (out/"serial.log").read_text(),
      "Run tests.l1_boot first")
files = {"linux.l1":kernel, "go.sh":(src/"boot.sh").read_bytes(),
         "zboot":(src/"zboot-cf.sh").read_bytes(), "l1.go":b"L1\n"}
for name in ("W21.OFF","NOAUTO","w23.once","w23.retry","w23.start","w24.once",
             "w25.go","w26.go","w27.go","w28.go","w29.go","w30.go","l1.ran"):
    check(not (cf/name).exists(), name)
for name in ("netbsd.w21","netbsd.w24","zboot.bak","zbsdmod.o"):
    check((cf/name).read_bytes().startswith(b"\x7fELF"),name)
check(b"SUMMARY PASS 12/12" in (cf/"logs/w30cf.log").read_bytes(), "unfinished W30")
if not args.verify:
    for name in ("linux.l1","l1.go","logs/l1.log"):
        check(not (cf/name).exists(),name)
    check((cf/"w30.ran").read_bytes()==b"W30\n","missing W30 marker")
    prev = cf/"netbsd.w30"
    check(hashlib.sha256(prev.read_bytes()).hexdigest() ==
          "ee0b37b93a5ab99b48c71a939f8af913a64b4e74b649eb51b5ee92eda192887d",
          "unexpected W30 kernel")
    old = root/"experimental/w28"
    for k,n in (("zboot","zboot-cf.sh"),("go.sh","go.sh")):
        data=(old/n).read_bytes().replace(b"w28",b"w30").replace(b"W28",b"W30")
        data=data.replace(b"Keep CF inserted until W30 says REMOVE CF NOW.",
                          b"W30 CF AUTO. Leave CF inserted until power off.")
        check((cf/k).read_bytes()==data,k)
    free=shutil.disk_usage(cf).free
    check(free+prev.stat().st_size > len(kernel)+262144,"CF full")
    backup=Path(tempfile.mkdtemp(prefix="w30-",dir=out))
    for key in ("netbsd.w30","w30.ran","go.sh","zboot","logs/w30cf.log"):
        place(backup/Path(key).name,(cf/key).read_bytes())
    os.sync()
    print("Verified W30 backup",backup,flush=True)
    if free <= len(kernel)+262144:
        prev.unlink()
    for name,data in files.items():
        if name=="l1.go":
            os.sync()
        place(cf/name,data)
    os.sync()
for name,data in files.items():
    check((cf/name).read_bytes()==data,name)
print("Verified Linux L1 CF one-shot",hashlib.sha256(kernel).hexdigest())
