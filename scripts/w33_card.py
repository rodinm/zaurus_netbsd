"""Upgrade the completed W32 card. Never write the NetBSD partition from macOS."""
import argparse
import hashlib
import os
import shutil
import tempfile
from pathlib import Path
from w30_card import root, check, place

def desktop_update():
    pkg=root/"build/d32/pkg/inbox/update"
    names=("pda_home pda_idle pda_files pda_settings pda_games pda_personal "
           "pda_draw pda_library pda_maps pda_unix pda_media power_lab rettyx-term "
           "pda-power pda-term pda-shell").split()
    apps={f"usr/bin/{k}": (pkg/"usr/bin"/k).read_bytes() for k in names}
    for k in ("etc/rc.d/exchange","etc/pda-tmux.conf","etc/pda-ksh",
              "usr/share/pocket/unix.lua","usr/share/pocket/zaurus.lua"):
        apps[k]=(pkg/k).read_bytes()
    for k in names:
        if k.startswith("pda_") or k in ("rettyx-term","power_lab"):
            check(apps["usr/bin/"+k].startswith(b"\x7fELF"), k)
    check(b"reopens" in apps["usr/bin/pda_idle"],"Missing lid refresh")
    check(b"PDA_MINIMIZE" in apps["usr/bin/rettyx-term"],"Missing tab controls")
    return apps

def install(cf, verify=False):
    out=root/"build/w33"
    kernel=(root/"build/str/netbsd-ZAURUS_C860_STR_W100_W33").read_bytes()
    check(kernel.startswith(b"\x7fELF") and len(kernel)<5242880 and all(
        x in kernel for x in (b"RETTYX_W33",b"wd0a",b"deep_verified",b"w31_cut")), "Wrong kernel")
    files={"netbsd.w33":kernel,"go.sh":(root/"experimental/str/go-w33.sh").read_bytes(),
           "zboot":(root/"experimental/str/zboot-w33.sh").read_bytes()}
    apps=desktop_update()
    for key in ("pda_home","pda_files"):
        check(b"PDA_MINIMIZE" in apps["usr/bin/"+key],key)
    for key in ("pda_home","pda_idle"):
        check(apps["usr/bin/"+key].startswith(b"\x7fELF") and b"pda-w33-minutes" in apps["usr/bin/"+key],key)
    check(b"w33.ok" in apps["usr/bin/pda_home"] and b"W33 Stable" in apps["usr/bin/pda-power"],"Desktop mismatch")
    for key in ("netbsd.w21","zboot.bak","zbsdmod.o"):
        check((cf/key).read_bytes().startswith(b"\x7fELF"),key)
    for key in ("NOAUTO","W21.OFF","W33.OFF","w32.start","w32.go","w33.try","w33.ok",
                "inbox/rollback","inbox/w33stage"):
        check(not (cf/key).exists(),key)
    check(b"SUMMARY PASS 52/52" in (cf/"logs/w32.log").read_bytes(),"W32 incomplete")
    stage=cf/"inbox/w33stage"
    update=cf/"inbox/update"
    marker=cf/"w33.go"
    if not verify:
        check(not any(p.exists() for p in (update,marker,cf/"netbsd.w33")),"pending update")
        prior=cf/"netbsd.w32"
        old={k:(cf/k).read_bytes() for k in ("go.sh","zboot")}
        for key,digest in (("go.sh","b753a7efeb0e4b503171b5e9445d831b8057f2ce733d798ad1941fd4beb1677f"),
                           ("zboot","98a92f7c9de90c82dab2f600225d8aeacfa1b8cfa347ed4747d2bd6a09fcae0f")):
            check(hashlib.sha256(old[key]).hexdigest()==digest,"Unexpected "+key)
        data=prior.read_bytes()
        check(data==(root/"build/str/netbsd-ZAURUS_C860_STR_W100_W32").read_bytes()
              and b"RETTYX_W32CF" in data,"Unexpected W32")
        check(shutil.disk_usage(cf).free+len(data)>sum(map(len,files.values()))+
              sum(map(len,apps.values()))+524288,"Low space")
        backup=Path(tempfile.mkdtemp(prefix="prior-",dir=out))
        for k in (*old,prior.name,"logs/w32.log","netbsd.w21"):
            place(backup/Path(k).name,(cf/k).read_bytes())
        os.sync()
        print("Backup",backup,flush=True)
        check((backup/prior.name).read_bytes()==prior.read_bytes()==data,"Backup mismatch")
        prior.unlink()
        try:
            (stage/"usr/bin").mkdir(parents=True)
            for key,app in apps.items():
                (stage/key).parent.mkdir(exist_ok=True,parents=True)
                place(stage/key,app)
            for key,payload in files.items():
                place(cf/key,payload)
            stage.rename(update)
            os.sync()
            place(marker,b"W33\n")
            os.sync()
        except Exception:
            if marker.exists(): marker.unlink()
            for key,payload in old.items(): place(cf/key,payload)
            new=cf/"netbsd.w33"
            if new.is_file() and new.read_bytes()==kernel: new.unlink()
            place(prior,data)
            if update.exists(): update.rename(stage)
            os.sync()
            raise
    for key,payload in files.items():
        check((cf/key).read_bytes()==payload,key)
    for key,app in apps.items():
        check((update/key).read_bytes()==app,key)
    check(marker.read_bytes()==b"W33\n","Missing W33 marker")
    print("Verified W33",hashlib.sha256(kernel).hexdigest())

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("cf",type=Path)
    parser.add_argument("--verify",action="store_true")
    args=parser.parse_args()
    install(args.cf.resolve(strict=True),args.verify)
