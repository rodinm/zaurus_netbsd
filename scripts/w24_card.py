"""Stage one RAM-only CF survey. Preserve the installed W21 and W23 kernels."""
import os
import shutil
import sys
import tempfile
from pathlib import Path

base=Path(__file__).resolve().parents[1]
cf=Path(sys.argv[1]).resolve()
out=base/"build/w24/C860_W100"
kernel=(out/"netbsd.w24").read_bytes()
loader=(base/"experimental/w24/zboot.sh").read_bytes()
def check(value, why):
    if not value:
        raise SystemExit(why)

def install(path, data):
    if path.exists() and path.read_bytes()==data:
        return
    with tempfile.NamedTemporaryFile(dir=path.parent,delete=False) as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(f.name,path)
    check(path.read_bytes()==data, f"verification failed: {path}")

check(kernel.startswith(b"\x7fELF") and len(kernel)<5242880 and b"w24_cpr" in kernel
      and b"hw.str.lab_request" in kernel and (out/"md.img").read_bytes() in kernel
      and b"W24 RAM / CF survey" in kernel, "need the real W24 C860 RAM kernel")
check((cf/"zboot").read_bytes() in (loader,(base/"experimental/str/zboot-w23.sh").read_bytes()),"unrecognized loader")
for name in ("netbsd.w21","zboot.bak"):
    check((cf/name).read_bytes().startswith(b"\x7fELF"),name)
for name in ("NOAUTO","W21.OFF","w23.start","w23.retry","w23.once","w24.once",
             "inbox/update","inbox/rollback"):
    check(not (cf/name).exists(), "pending "+name)
check((cf/"logs").is_dir() and shutil.disk_usage(cf).free>len(kernel)+524288,"logs or space")
log=cf/"logs/w24.log"
if log.exists():
    check(b"SUMMARY " in log.read_bytes(),"inspect incomplete RAM test first")
    archive=next(cf/f"logs/w24-{i:04}.log" for i in range(1,10000)
                 if not (cf/f"logs/w24-{i:04}.log").exists())
    log.rename(archive)
install(cf/"netbsd.w24",kernel)
install(cf/"zboot",loader)
os.sync()
install(cf/"w24.once",b"W24\n")
os.sync()
print("Verified W24 RAM kernel, loader and one-shot")
