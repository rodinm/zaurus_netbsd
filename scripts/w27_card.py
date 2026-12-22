"""Upgrade a W26 CF, preserving the previous kernel on the host."""
from pathlib import Path
import os
import shutil
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
if len(sys.argv) not in (2,3) or sys.argv[2:] not in ([],["--verify"]):
    raise SystemExit("usage: w27_card.py CF [--verify]")
cf=Path(sys.argv[1]).resolve(strict=True)
out=root/"build/w27/C860_W100"
src=root/"experimental/w27"
kernel=(out/"netbsd.w27").read_bytes()
files={cf/"netbsd.w27":kernel,
       cf/"go.sh":(src/"go.sh").read_bytes(),cf/"zboot":(src/"zboot-cf.sh").read_bytes(),
       cf/"w27.go":b"W27\n"}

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

check(len(kernel)<5242880 and kernel.startswith(b"\x7fELF") and
      all(k in kernel for k in (b"RETTYX_W27",b"sd_control",b"REMOVE CF NOW",
                                b"PHOTO NOW",(out/"md.img").read_bytes())),"bad W27")
for name in ("netbsd.w21","netbsd.w24","zboot.bak","zbsdmod.o"):
    check((cf/name).read_bytes().startswith(b"\x7fELF"),name)
for name in ("W21.OFF","NOAUTO","w23.once","w23.retry","w23.start","w24.once","w25.go","w26.go"):
    check(not (cf/name).exists(),name)
if len(sys.argv)==2:
    for path in files:
        if path.name in ("go.sh","zboot"):
            old="zboot-cf.sh" if path.name=="zboot" else path.name
            check(path.read_bytes()==(root/"experimental/w26"/old).read_bytes(),path)
        else:
            check(not path.exists(),path)
    prev=cf/"netbsd.w26"
    check(prev.read_bytes()==(root/"build/w26/C860_W100/netbsd.w26").read_bytes(),prev)
    check(shutil.disk_usage(cf).free+prev.stat().st_size>len(kernel)+131072,"CF full")
    backup=Path(tempfile.mkdtemp(prefix="backup-",dir=out.parent))
    for path in (prev,cf/"zboot",cf/"go.sh",cf/"w26.ran",cf/"w24.hold"):
        dest=backup/path.name
        shutil.copyfile(path,dest)
        check(dest.read_bytes()==path.read_bytes(),dest)
    print("Backup",backup)
    os.sync()
    for path,data in files.items():
        if path.name=="netbsd.w27":
            prev.unlink()
        if path.name=="w27.go":
            os.sync()
        place(path,data)
    os.sync()
for path,data in files.items():
    check(path.read_bytes()==data,path)
print("Verified W27, kernel and one-shot")
