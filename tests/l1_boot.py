"""Validate zbsdmod load addresses and boot the actual ARM ELF on Spitz."""
import os
import hashlib
import sys
from pathlib import Path
import struct
import tempfile
import subprocess
import time

lab="l2" if "--l2" in sys.argv else "l1"
d=Path("build")/(lab+"cf")
kernel=d/("linux."+lab)
data = kernel.read_bytes()
assert data[:6] == b"\x7fELF\x01\x01" and len(data)<5242880
assert struct.unpack_from("<HH",data,16)==(2,40)
entry,phoff=struct.unpack_from("<II",data,24)
assert struct.unpack_from("<HH",data,42)==(32,1)
kind,offset,va,pa,size,mem,flags,align=struct.unpack_from("<8I",data,phoff)
assert kind==1 and entry==pa==va-0x20000000==0xa1000000
assert offset+size<=len(data) and size==mem and pa+mem<0xa4000000
assert struct.unpack_from("<I",data,offset+4096+36)[0]==0x016f2818
qemu=os.environ.get("QEMU","tools/qemu-8.2.2/build/qemu-system-arm")
cmd=[qemu,"-M","spitz","-m","64M","-kernel",str(kernel),"-drive","if=ide,file=images/zaurus_cf.img,format=raw,snapshot=on","-display","none",
     "-monitor","none","-serial","stdio","-no-reboot","-audio","none"]
log=d/"serial.log"
with log.open("wb") as f:
    p=subprocess.Popen(cmd,stdout=f,stderr=f)
    try:
        for _ in range(240):
            text=log.read_text(errors="replace")
            if "SPITZ RAM BOOT PASS" in text or "panic" in text.lower() or p.poll()!=None: break
            time.sleep(.25)
    finally:
        p.kill()
        p.wait()
text=log.read_text(errors="replace")
assert lab.upper()+" SPITZ RAM BOOT PASS / FAT checkpoints" in text and "Kernel panic" not in text,text[-1100:]
if lab=="l2":
    rows=[line for line in text.splitlines() if line.startswith("BEGIN ")]
    assert rows==[f"BEGIN {i}/13 {10 if i==1 else 600}s" for i in range(1,14)],rows
    print("PASS L2 probe and 12 x 600s, simulated with FAT checkpoints")
print("PASS zbsdmod layout, zImage, Linux RAM init on Spitz")

# On Connex the CPU exercises the Husky entry but no W100 exists.
# Tosa has reset on GPIO19, which conflicts with the C860 panel select.
with tempfile.NamedTemporaryFile(dir=d) as flash:
    flash.truncate(16<<20)
    cmd=[qemu,"-M","connex","-drive",f"if=pflash,file={flash.name},format=raw,snapshot=on",
         "-device",f"loader,file={kernel},cpu-num=0","-display","none",
         "-monitor","none","-serial","stdio","-no-reboot","-audio","none"]
    log=d/"connex.log"
    with log.open("wb") as f:
        p=subprocess.Popen(cmd,stdout=f,stderr=f)
        try:
            for _ in range(320):
                text=log.read_text(errors="replace")
                if lab.upper()+" STOP" in text or "panic" in text.lower() or p.poll()!=None: break
                time.sleep(.25)
        finally:
            p.kill()
            p.wait()
    text=log.read_text(errors="replace")
    assert "No framebuffer" in text and lab.upper()+" STOP" in text and "REMOVE CF" not in text,text[-1100:]
    assert "out of range" not in text
    print("PASS PXA255 RAM init and veto without framebuffer")

(d/"tested.sha256").write_text(hashlib.sha256(data).hexdigest()+"\n")
