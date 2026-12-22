"""W27 boots from RAM with neither drive present. Simulate GPIO and RTC."""
from pathlib import Path
import subprocess
import tempfile
import time
from tests.framework import QemuVM

out=Path("build/w27/QEMU")
with tempfile.TemporaryDirectory(dir=out) as tmp:
    d=Path(tmp)
    vm=QemuVM(kernel_path=str(out/"netbsd.w27"),attach_sd=False,drive_path=str(d/"absent"))
    cmd=vm.build_cmd()
    assert "-drive" not in cmd
    cmd[cmd.index("-audiodev")+1]="wav,id=snd0,path="+tmp+"/sound.wav"
    with (out/"serial.log").open("wb") as f:
        p=subprocess.Popen(cmd+["-monitor","none"],stdout=f,stderr=f)
        try:
            for _ in range(105):
                log=(out/"serial.log").read_text(errors="replace")
                if "W27 DONE" in log or "W27 STOP" in log or "panic:" in log or p.poll()!=None: break
                time.sleep(.5)
        finally:
            p.kill()
            p.wait()
    assert "root on md0" in log and "W27 DONE 4/4" in log,log[-900:]
    assert log.index("REMOVE CF NOW") < log.index("CF empty.") < log.index("BEGIN 1/4")
    assert log.count("EMPTY 600s")==3 and "1800s  ADC 208 -> 206" in log
    assert "PHOTO NOW" in log and "SD flags=0" in log
    print("PASS diskless W27 qualification and three simulated RTC samples")
