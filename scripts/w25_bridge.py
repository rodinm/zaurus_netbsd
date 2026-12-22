"""Stage W25 on a W24 CF. Move the pending W24 request aside, leave W21 intact."""
import os
from pathlib import Path
import sys
import tempfile
import shutil

root=Path(__file__).resolve().parents[1]
card=Path(sys.argv[1]).resolve(strict=True)
out=root/"build/w25/C860_W100"
kernel=(out/"netbsd.w25").read_bytes()
loader=(root/"experimental/w25/zboot-cf.sh").read_bytes()
files={"netbsd.w25":kernel,"go.sh":(root/"experimental/w25/go.sh").read_bytes(),
       "zboot":loader,"w25.go":b"W25\n"}

def check(ok, msg):
    if not ok:
        raise SystemExit(msg)

check(len(kernel)<5242880 and kernel.startswith(b"\x7fELF") and
      all(key in kernel for key in (b"RETTYX_W25",b"hw.str.cf_empty",b"REMOVE CF NOW",
                                    b"hw.str.lab_request",(out/"md.img").read_bytes())),
      "Build the C860 W25 bridge first")
for name in ("netbsd.w21","netbsd.w24","zboot.bak","zbsdmod.o"):
    check((card/name).read_bytes().startswith(b"\x7fELF"),name)
for name in ("W21.OFF","NOAUTO","w23.once","w23.retry","w23.start"):
    check(not (card/name).exists(),"conflicting marker: "+name)
check((card/"zboot").read_bytes() in (loader,(root/"experimental/w24/zboot.sh").read_bytes()),
      "unknown zboot")
if len(sys.argv)==2:
    need=256*1024
    for name,data in files.items():
        path=card/name
        if name!="zboot" and path.exists():
            check(path.read_bytes()==data,"unexpected "+name)
        if not path.exists() or path.read_bytes()!=data:
            need+=len(data)
    check(shutil.disk_usage(card).free>=need,"archive an old kernel first")
    pending=card/"w24.once"
    if pending.exists():
        check(not (card/"w24.hold").exists(),"W24 hold exists")
        pending.rename(card/"w24.hold")
    for name,data in files.items():
        path=card/name
        if path.exists() and path.read_bytes()==data:
            continue
        if name=="w25.go":
            os.sync()
        with tempfile.NamedTemporaryFile(dir=card, delete=False) as tmp:
            tmp.write(data)
            tmp.flush()
            os.fsync(tmp.fileno())
        os.replace(tmp.name,path)
        check(path.read_bytes()==data,name)
    os.sync()
else:
    check(sys.argv[2:]==["--verify"],"usage: w25_bridge.py CARD [--verify]")
check(not (card/"w24.once").exists(),"W24 still armed")
for name,data in files.items():
    check((card/name).read_bytes()==data,"verify "+name)
print("Verified W25 bridge and one-shot")
