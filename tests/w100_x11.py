"""Three standalone Xorg runs on a disposable spitz snapshot."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as tmp:
    fat = Path(tmp)/"fat"
    (fat/"logs").mkdir(parents=True)
    for name in ("mock.so","reject.so","wsfb_drv.so","xcheck"):
        shutil.copyfile("build/w100/"+name, fat/name)
    image = Path(tmp)/"x.img"
    subprocess.run(["cp","-c",profile.IMAGE,image],check=True)
    subprocess.run(["build/tools/bin/nbmakefs","-t","msdos","-o",
                    "volume_label=ZAURUS,fat_type=16","-O","1048576",
                    "-s","67108864",image,fat],check=True)
    vm=QemuVM(drive_path=str(image))
    def guest(cmd, timeout=45):
        ok,log=vm.exec_command(cmd,timeout=timeout)
        print(log,flush=True)
        if not ok: raise RuntimeError("guest timeout")
        return log
    try:
        vm.start_with_retry()
        guest("sleep 5; /etc/rc.d/pdagui onestop; sleep 3; mkdir -p /tmp/mod/drivers; "
              "cp /exchange/xcheck /tmp/xcheck; chmod +x /tmp/xcheck; "
              "sed '/Driver.*\"wsfb\"/a\\\n Option \"ShadowFB\" \"false\"\n' /etc/X11/xorg.conf.c860 >/etc/X11/xtest.conf")
        for module in ('mock.so','reject.so','wsfb_drv.so'):
            log=guest(f"cp /exchange/{module} /tmp/mod/drivers/wsfb_drv.so; "
                      "/usr/X11R7/bin/Xorg :1 -config /etc/X11/xtest.conf -nocursor -noreset "
                      "-modulepath /tmp/mod,/usr/X11R7/lib/modules >/tmp/xout 2>&1 & xp=$!; "
                      "sleep 7; DISPLAY=:1 /tmp/xcheck; kill $xp; wait $xp; "
                      "tail -8 /tmp/xout; grep -E 'W100|EXA|\\(EE\\)|wsfb_drv' /var/log/Xorg.1.log")
            if 'PIXELS_OK' not in log: raise RuntimeError("pixel mismatch or X failure")
            if module=='mock.so' and not re.search(r'fills=[1-9]\d* copies=[1-9]',log):
                raise RuntimeError("EXA hooks not exercised")
            if 'Server terminated successfully' not in log:
                raise RuntimeError("unclean Xorg shutdown")
            if module=='reject.so' and log.count('disabled after ioctl error')!=1:
                raise RuntimeError("expected one driver rejection")
            if module=='wsfb_drv.so' and 'W100 unavailable' not in log:
                raise RuntimeError("missing spitz fallback")
    finally:
        vm.stop()
