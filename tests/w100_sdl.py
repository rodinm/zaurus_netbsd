"""Run the ARM presenter model and the isolated SDL libraries on spitz."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    fat = Path(work)/"fat"
    (fat/"logs").mkdir(parents=True)
    shutil.copyfile("build/w100/sdl-model", fat/"model")
    shutil.copyfile("build/w100/sdl/usr/pkg/lib/libSDL-1.2.so.11", fat/"trial.so")
    shutil.copyfile("build/w100/sdl/usr/pkg/lib/libSDL2-2.0.so.3000", fat/"trial2.so")
    image = Path(work)/"test.img"
    subprocess.run(["cp","-c",profile.IMAGE,image],check=True)
    subprocess.run(["build/tools/bin/nbmakefs","-t","msdos","-o",
                    "volume_label=ZAURUS,fat_type=16","-O","1048576",
                    "-s","67108864",image,fat],check=True)
    vm=QemuVM(drive_path=str(image))
    def run(cmd):
        ok,log=vm.exec_command(cmd,timeout=90)
        print(log,flush=True)
        if not ok: raise RuntimeError("guest command timeout")
        return log
    try:
        vm.start_with_retry()
        log=run("cp /exchange/model /tmp/model && chmod +x /tmp/model && /tmp/model")
        if "PRESENTER_OK" not in log: raise RuntimeError("presenter mismatch")
        run("cp /exchange/trial.so /tmp/libSDL-1.2.so.11; "
            "cp /exchange/trial2.so /tmp/libSDL2-2.0.so.3000; "
            "export ZAURUS_VIDEO=Smooth; export DISPLAY=:0 SDL_VIDEODRIVER=x11 SDL_ZAURUS_W100=1; "
            "export LD_LIBRARY_PATH=/tmp:/usr/pkg/lib:/usr/X11R7/lib; "
            "until [ -S /tmp/.X11-unix/X0 ]; do sleep 1; done")
        if "/tmp/libSDL-1.2.so.11" not in run("ldd /usr/pkg/bin/sdl12-selftest"):
            raise RuntimeError("wrong library")
        if "/tmp/libSDL2-2.0.so.3000" not in run("ldd /usr/pkg/bin/sdl2-selftest"):
            raise RuntimeError("wrong SDL2 library")
        log=run("sdl2-selftest 2>&1")
        if "SDL2 OK video=x11 640x480 audio=netbsd" not in log or "SDL W100 fills=" in log:
            raise RuntimeError("SDL2 fallback failed")
        for force in (False,True):
            log=run(("SDL_ZAURUS_DIRECTFB=force sdl12-selftest full 320x240" if force
                     else "sdl12-selftest")+" 2>&1")
            if "SDL1.2 OK video=x11" not in log or "audio=netbsd" not in log:
                raise RuntimeError("SDL smoke test failed")
            if "SDL W100 fills=" in log:
                raise RuntimeError("W100 incorrectly enabled on spitz")
            direct=re.search(r"SDL: ([0-9]+) updates straight into the frame buffer",log)
            if bool(direct)!=force or (direct and int(direct[1])<6):
                raise RuntimeError("unexpected direct output mode")
    finally:
        vm.stop()
