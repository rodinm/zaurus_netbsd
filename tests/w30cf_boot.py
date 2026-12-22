"""Boot the W30 CF RAM init, simulated STR and a temporary snapshot of the CF."""
from pathlib import Path
import subprocess
import tempfile
import time
from tests.framework import QemuVM

import sys
veto="--veto" in sys.argv
w31="--w31" in sys.argv
tag="w31" if w31 else "w30cf"
label="W31 CF" if w31 else "W30 CF"
steps=16 if w31 else 12
lost="--lost" in sys.argv
out=Path("build")/tag/("QEMU_LOST" if lost else "QEMU_VETO" if veto else "QEMU")
with tempfile.TemporaryDirectory(dir=out) as tmp:
    vm=QemuVM(kernel_path=str(out/("netbsd."+tag)),attach_sd=False)
    cmd=vm.build_cmd()
    assert any("snapshot=on" in s for s in cmd)
    cmd[cmd.index("-audiodev")+1]="wav,id=snd0,path="+tmp+"/sound.wav"
    with (out/"serial.log").open("wb") as f:
        p=subprocess.Popen(cmd+["-monitor","none"],stdout=f,stderr=f)
        try:
            for _ in range(90):
                log=(out/"serial.log").read_text(errors="replace")
                if label+" DONE" in log or label+" STOP" in log or "panic:" in log or p.poll()!=None: break
                time.sleep(.5)
        finally:
            p.kill()
            p.wait()
    if lost:
        assert "CF restore failed" in log and "Log incomplete" in log and "Saved logs/" not in log
        assert "W31 CF STOP 3/16" in log and "BEGIN 5/" not in log
        print("PASS: no further checkpoints after CF failure")
        sys.exit(0)
    assert "root on md0" in log and f"Saved logs/{tag}.log" in log and "REMOVE CF" not in log,log[-900:]
    if veto:
        assert f"{label} STOP 0/{steps}" in log and "BEGIN 2/" not in log
        assert "W100 veto 1000 CFG_BASE" in log and "CFG=00" in log
        print("PASS: veto before reset and saved W100 diagnostics")
    else:
        assert f"{label} DONE {steps}/{steps}" in log,log[-900:]
        if w31: assert "measured_s=7200 ADC=208->206 drop=2" in log
        print(f"PASS: RAM root and {steps} simulated steps with FAT checkpoints")
