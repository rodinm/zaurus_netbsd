"""Move the completed W31 kernel to a verified backup and arm one W32 boot."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import tempfile
from w30_card import check, place, root

def install(cf, verify=False):
    out=root/"build/w32"
    kernel=(root/"build/str/netbsd-ZAURUS_C860_STR_W100_W32").read_bytes()
    check(kernel.startswith(b"\x7fELF") and len(kernel)<5242880 and all(
        s in kernel for s in (b"RETTYX_W32CF",b"w31_cut",b"power_lab",b"wd0a")), "Wrong W32 kernel")
    src=root/"experimental/w28"
    old={}
    for k,n in (("zboot","zboot-cf.sh"),("go.sh","go.sh")):
        data=(src/n).read_bytes().replace(b"w28",b"w31").replace(b"W28",b"W31")
        old[k]=data.replace(b"Keep CF inserted until W31 says REMOVE CF NOW.",
                            b"W31 CF AUTO. Leave CF inserted until power off.")
    files={"netbsd.w32":kernel}
    for k,data in old.items():
        files[k]=data.replace(b"w31",b"w32").replace(b"W31",b"W32")
    files["zboot"]=files["zboot"].replace(b'    mv -f "$cf/w32.go"',
        b'    [ ! -e "$cf/logs/w32.log" ] || exit 1\n'
        b'    echo W32 > "$cf/w32.start" || exit 1\n    mv -f "$cf/w32.go"')
    apps={}
    for name,needle in (("pda_home",b"/exchange/w32.start"),("power_lab",b"/exchange/logs/w32.log")):
        data=(out/"bin"/name).read_bytes()
        check(data.startswith(b"\x7fELF") and needle in data and b"--night32" in data,name)
        apps[name]=data
    for k in ("netbsd.w21","zboot.bak","zbsdmod.o"):
        check((cf/k).read_bytes().startswith(b"\x7fELF"),k)
    for key in ("NOAUTO","W21.OFF","w24.once","w31.go","w32.start","w32.used","w32.ran",
                "logs/w32.log","inbox/rollback","inbox/w32stage","w23.start","w23.retry"):
        check(not (cf/key).exists(),key)
    check((cf/"w31.ran").read_bytes()==b"W31\n" and
          b"SUMMARY PASS 16/16" in (cf/"logs/w31.log").read_bytes(),"W31 incomplete")
    marker=cf/"w32.go"
    update=cf/"inbox/update"
    stage=cf/"inbox/w32stage"
    if not verify:
        check(not any(p.exists() for p in (update,marker,cf/"netbsd.w32")),"pending update")
        for k,data in old.items():
            check((cf/k).read_bytes()==data,k)
        prior=cf/"netbsd.w31"
        data=(root/"build/w31/C860_W100/netbsd.w31").read_bytes()
        check(data==prior.read_bytes() and b"RETTYX_W31CF" in data,"Unexpected W31")
        check(shutil.disk_usage(cf).free+len(data)>len(kernel)+sum(map(len,apps.values()))+1048576,
              "Insufficient room")
        backup=Path(tempfile.mkdtemp(prefix="prior-",dir=out))
        for k in (*old,"netbsd.w31","w31.ran","logs/w31.log","logs/l2.log"):
            place(backup/Path(k).name,(cf/k).read_bytes())
        os.sync()
        print("Backup",backup,flush=True)
        check((backup/prior.name).read_bytes()==prior.read_bytes()==data,"Backup mismatch")
        prior.unlink()
        try:
            (stage/"usr/bin").mkdir(parents=True)
            for k,app in apps.items():
                place(stage/"usr/bin"/k,app)
            for k,payload in files.items():
                place(cf/k,payload)
            stage.rename(update)
            os.sync()
            place(marker,b"W32\n")
            os.sync()
        except Exception:
            if marker.exists(): marker.unlink()
            for k,payload in old.items(): place(cf/k,payload)
            new=cf/"netbsd.w32"
            if new.is_file() and new.read_bytes()==kernel: new.unlink()
            place(prior,data)
            if update.exists(): update.rename(stage)
            os.sync()
            raise
    for k,payload in files.items():
        check((cf/k).read_bytes()==payload,k)
    for k,app in apps.items():
        check((update/"usr/bin"/k).read_bytes()==app,k)
    check(marker.read_bytes()==b"W32\n","missing marker")
    print("Verified W32",hashlib.sha256(kernel).hexdigest())

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("cf",type=Path)
    parser.add_argument("--verify",action="store_true")
    args=parser.parse_args()
    install(args.cf.resolve(strict=True),args.verify)
