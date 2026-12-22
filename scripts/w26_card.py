"""Upgrade a W25.1 bridge pair, preserving the previous kernel on the host."""
from pathlib import Path
import os
import shutil
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
if len(sys.argv) not in (3,4) or sys.argv[3:] not in ([],["--verify"]):
    raise SystemExit("usage: w26_card.py CF SD [--verify]")
cf,sd=(Path(v).resolve(strict=True) for v in sys.argv[1:3])
out=root/"build/w26/C860_W100"
src=root/"experimental/w26"
kernel=(out/"netbsd.w26").read_bytes()
files={sd/"data/w26/id.txt":b"W26\n",cf/"netbsd.w26":kernel,
       cf/"go.sh":(src/"go.sh").read_bytes(),cf/"zboot":(src/"zboot-cf.sh").read_bytes(),
       cf/"w26.go":b"W26\n"}

def check(ok,msg):
    if not ok:
        raise SystemExit(str(msg))

def place(path,data):
    with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(f.name,path)
    check(path.read_bytes()==data,path)

check(cf!=sd and (sd/"data/w25/id.txt").read_bytes()==b"W25\n","expected W25 SD")
check(len(kernel)<5242880 and kernel.startswith(b"\x7fELF") and
      all(k in kernel for k in (b"RETTYX_W26",b"sd_control",b"REMOVE SD NOW",
                                b"INSERT SD NOW",(out/"md.img").read_bytes())),"bad W26")
for name in ("netbsd.w21","netbsd.w24","zboot.bak","zbsdmod.o"):
    check((cf/name).read_bytes().startswith(b"\x7fELF"),name)
for name in ("W21.OFF","NOAUTO","w23.once","w23.retry","w23.start","w24.once","w25.go"):
    check(not (cf/name).exists(),name)
if len(sys.argv)==3:
    for path in files:
        if path.name in ("go.sh","zboot"):
            old="zboot-cf.sh" if path.name=="zboot" else path.name
            check(path.read_bytes()==(root/"experimental/w25"/old).read_bytes(),path)
        else:
            check(not path.exists(),path)
    prev=cf/"netbsd.w25"
    check(prev.read_bytes()==(root/"build/w25/C860_W100/netbsd.w25").read_bytes(),prev)
    check(shutil.disk_usage(cf).free+prev.stat().st_size>len(kernel)+131072,"CF full")
    check(shutil.disk_usage(sd).free>262144,"SD full")
    backup=Path(tempfile.mkdtemp(prefix="backup-",dir=out.parent))
    for path in (prev,cf/"zboot",cf/"go.sh",cf/"w25.ran",cf/"w24.hold",sd/"data/w25/test.log"):
        dest=backup/path.name
        shutil.copyfile(path,dest)
        check(dest.read_bytes()==path.read_bytes(),dest)
    print("Backup",backup)
    os.sync()
    (sd/"data/w26").mkdir(exist_ok=True)
    for path,data in files.items():
        if path.name=="netbsd.w26":
            prev.unlink()
        if path.name=="w26.go":
            os.sync()
        place(path,data)
    os.sync()
for path,data in files.items():
    check(path.read_bytes()==data,path)
print("Verified W26, SD marker and one-shot")
