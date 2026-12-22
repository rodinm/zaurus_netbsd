"""Install one W31 boot on the completed L2 card. Archive only matching Linux builds."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import tempfile
from w30_card import check, place, root

parser=argparse.ArgumentParser()
parser.add_argument("cf",type=Path)
parser.add_argument("--verify",action="store_true")
args=parser.parse_args()
cf=args.cf.resolve(strict=True)
out=root/"build/w31"
hw=out/"C860_W100"
kernel=(hw/"netbsd.w31").read_bytes()
md=(hw/"md.img").read_bytes()
check(kernel.startswith(b"\x7fELF") and len(kernel)<5242880 and
      b"RETTYX_W31CF" in kernel and b"w31_cut" in kernel and
      len(md)==1048576 and md in kernel and b"/cf/logs/w31.log" in md and
      b"REMOVE CF" not in md and b"W31 CF AUTO" in md,"Wrong W31 RAM kernel")
for key in ("netbsd.w21","zboot.bak","zbsdmod.o"):
    check((cf/key).read_bytes().startswith(b"\x7fELF"),key)
for key in ("NOAUTO","W21.OFF","w24.once","l1.go","l2.go","w30.go","w31.ran","logs/w31.log"):
    check(not (cf/key).exists(),key)
check((cf/"l2.ran").read_bytes()==b"L2\n","L2 marker")
check((cf/"logs/l2.log").read_bytes().rstrip().endswith(b"L2 DONE 13/13"),"incomplete L2")
files={"netbsd.w31":kernel}
prior={}
for key,old,new in (("go.sh","boot.sh","go.sh"),("zboot","zboot-cf.sh","zboot-cf.sh")):
    prior[key]=(root/"experimental/l1"/old).read_bytes().replace(b"l1",b"l2").replace(b"L1",b"L2")
    data=(root/"experimental/w28"/new).read_bytes().replace(b"w28",b"w31").replace(b"W28",b"W31")
    files[key]=data.replace(b"Keep CF inserted until W31 says REMOVE CF NOW.",
                            b"W31 CF AUTO. Leave CF inserted until power off.")
    check(b"REMOVE CF" not in files[key],key)
files["w31.go"]=b"W31\n"
if not args.verify:
    for key in ("netbsd.w31","w31.go"):
        check(not (cf/key).exists(),key)
    for key,data in prior.items():
        check((cf/key).read_bytes()==data,key)
    archive={}
    free=shutil.disk_usage(cf).free
    for tag in ("l1","l2"):
        if free>=len(kernel)+512*1024:
            break
        key="linux."+tag
        data=(root/"build"/(tag+"cf")/key).read_bytes()
        check(data.startswith(b"\x7fELF") and (cf/key).read_bytes()==data,key)
        archive[key]=data
        free+=len(data)
    check(free>=len(kernel)+512*1024,"Insufficient room")
    backup=Path(tempfile.mkdtemp(prefix="prior-",dir=out))
    for key in [*prior,*archive,"logs/l1.log","logs/l2.log","l2.ran"]:
        place(backup/Path(key).name,(cf/key).read_bytes())
    os.sync()
    print("Backup",backup,flush=True)
    for key,data in archive.items():
        check((backup/key).read_bytes()==data==(cf/key).read_bytes(),key)
    for key in archive:
        (cf/key).unlink()
    try:
        for key,data in files.items():
            if key=="w31.go":
                os.sync()
            place(cf/key,data)
        os.sync()
    except Exception:
        for key in ("w31.go","netbsd.w31"):
            if (cf/key).exists() and (cf/key).read_bytes()==files[key]:
                (cf/key).unlink()
        for key,data in {**archive,**prior}.items():
            if not (cf/key).exists() or (cf/key).read_bytes()!=data:
                place(cf/key,data)
        os.sync()
        raise
for key,data in files.items():
    check((cf/key).read_bytes()==data,key)
print("Verified W31 CF AUTO",hashlib.sha256(kernel).hexdigest())
