"""Add Linux L2 to a returned L1 CF. Never overwrite either test log."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import tempfile
from w30_card import check, place

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument("cf",type=Path)
parser.add_argument("--verify",action="store_true")
args=parser.parse_args()
cf=args.cf.resolve(strict=True)
out=root/"build/l2cf"
src=root/"experimental/l1"
kernel=(out/"linux.l2").read_bytes()
digest=hashlib.sha256(kernel).hexdigest()
check(digest==(out/"tested.sha256").read_text().strip(),"run tests.l1_boot --l2")
check("L2 SPITZ RAM BOOT PASS" in (out/"serial.log").read_text(),"wrong test")
check((cf/"l1.ran").read_bytes()==b"L1\n","missing L1 marker")
check((cf/"logs/l1.log").read_bytes().rstrip().endswith(b"L1 DONE 4/4"),"incomplete L1")
for k in ("netbsd.w21","zboot.bak","zbsdmod.o","linux.l1"):
    check((cf/k).read_bytes().startswith(b"\x7fELF"),k)
for k in ("NOAUTO","W21.OFF","w24.once","w30.go","l1.go","l2.ran","logs/l2.log"):
    check(not (cf/k).exists(),k)
old={"zboot":(src/"zboot-cf.sh").read_bytes(),"go.sh":(src/"boot.sh").read_bytes()}
files={"linux.l2":kernel}
for name in ("go.sh","zboot"):
    files[name]=old[name].replace(b"l1",b"l2").replace(b"L1",b"L2")
files["l2.go"]=b"L2\n"
if not args.verify:
    for k in ("linux.l2","l2.go"):
        check(not (cf/k).exists(),k)
    for k,data in old.items():
        check((cf/k).read_bytes()==data,k)
    check(shutil.disk_usage(cf).free > len(kernel)+524288,"not enough room for logs")
    backup=Path(tempfile.mkdtemp(prefix="prior-",dir=out))
    for k in ("linux.l1","l1.ran","logs/l1.log","go.sh","zboot"):
        place(backup/Path(k).name,(cf/k).read_bytes())
    os.sync()
    print("L1 backup",backup,flush=True)
    for k,data in files.items():
        if k=="l2.go":
            os.sync()
        place(cf/k,data)
    os.sync()
for k,data in files.items():
    check((cf/k).read_bytes()==data,k)
print("Verified L2 CF AUTO",digest)
