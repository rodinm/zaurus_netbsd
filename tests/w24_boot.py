"""Boot the W24 RAM init, simulated STR and a temporary snapshot of the CF."""
from pathlib import Path
import subprocess
import tempfile
import time
from tests.framework import QemuVM

out=Path("build/w24/QEMU")
with tempfile.TemporaryDirectory(dir=out) as tmp:
    vm=QemuVM(kernel_path=str(out/"netbsd.w24"),attach_sd=False)
    cmd=vm.build_cmd()
    assert any("snapshot=on" in s for s in cmd)
    cmd[cmd.index("-audiodev")+1]="wav,id=snd0,path="+tmp+"/sound.wav"
    with (out/"serial.log").open("wb") as f:
        p=subprocess.Popen(cmd+["-monitor","none"],stdout=f,stderr=f)
        try:
            for _ in range(90):
                log=(out/"serial.log").read_text(errors="replace")
                if "W24 DONE" in log or "W24 STOP" in log or "panic:" in log or p.poll()!=None: break
                time.sleep(.5)
        finally:
            p.kill()
            p.wait()
    assert "root on md0" in log and "W24 DONE 5/5" in log and log.count("PASS ")==10,log[-900:]
    print("PASS: RAM root and ten simulated cycles with FAT checkpoints")
