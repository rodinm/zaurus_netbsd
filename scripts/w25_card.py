"""Add the RAM-based W25 test to an existing mounted FAT16 SD card."""
import hashlib
import os
from pathlib import Path
import shutil
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sd = Path(sys.argv[1]).resolve(strict=True)
out = root/"build/w25/C860_W100"
def require(ok, reason):
    if not ok:
        raise SystemExit(reason)

def digest(b):
    return hashlib.sha256(b).hexdigest()

files = {"w25.sh":(root/"experimental/w25/w25.sh").read_bytes(),
         "w25/readme.txt":(root/"experimental/w25/readme.txt").read_bytes(),
         "w25/id.txt":b"W25\n",
         "w25/netbsd.w25":(out/"netbsd.w25").read_bytes()}
kernel = files["w25/netbsd.w25"]
require(kernel.startswith(b"\x7fELF") and len(kernel)<5242880 and b"RETTYX_W25" in kernel
        and b"hw.str.lab_request" in kernel and b"W25 SD RAM" in kernel
        and (out/"md.img").read_bytes() in kernel, "Build the C860 W25 RAM kernel first")
for name, expected in [
    ("zboot","950dc236fea0c9ade6f3da1d0f7216387954001e2c949db744eb28dfd30138b7"),
    ("zbsdmod.o","0852bc8d1fcff9ac14f706f107fd604e503c5b49d322b7a38cf69e89eb7213b7")]:
    data=(root/"build/fat"/name).read_bytes()
    require(digest(data)==expected, "Unexpected Sharp boot component: "+name)
    files["w25/"+name]=data
files={("data/"+name if name.startswith("w25/") else name):data for name,data in files.items()}
require(not (sd/"data").is_symlink(),"unexpected data link")
if len(sys.argv)==3 and sys.argv[2]=="--verify":
    for name,data in files.items():
        require((sd/name).read_bytes()==data,name)
    print("Verified W25 SD kit")
    sys.exit()
require(len(sys.argv)==2 and not (sd/"w25.sh").exists() and not (sd/"data/w25").exists(),
        "Refusing to overwrite existing files")
require(shutil.disk_usage(sd).free>8*1024*1024,"Not enough free space")
with tempfile.TemporaryDirectory(dir=sd) as tmp:
    stage=Path(tmp)
    (stage/"data/w25").mkdir(parents=True)
    for name,data in files.items():
        with (stage/name).open("xb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        require((stage/name).read_bytes()==data,name)
    (sd/"data").mkdir(exist_ok=True)
    for name in ["data/w25","w25.sh"]:
        (stage/name).rename(sd/name)
os.sync()
print("Installed W25 SD kit")
