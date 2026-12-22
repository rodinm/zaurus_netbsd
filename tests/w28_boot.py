"""W28-W30 boot from RAM with neither drive present. Simulate GPIO and RTC."""
from pathlib import Path
import subprocess
import tempfile
import time
from tests.framework import QemuVM

def boot(version,count,samples):
    out=Path(f"build/w{version}/QEMU")
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        d=Path(tmp)
        vm=QemuVM(kernel_path=str(out/f"netbsd.w{version}"),attach_sd=False,drive_path=str(d/"absent"))
        cmd=vm.build_cmd()
        assert "-drive" not in cmd
        cmd[cmd.index("-audiodev")+1]="wav,id=snd0,path="+tmp+"/sound.wav"
        with (out/"serial.log").open("wb") as f:
            p=subprocess.Popen(cmd+["-monitor","none"],stdout=f,stderr=f)
            try:
                for _ in range(105):
                    log=(out/"serial.log").read_text(errors="replace")
                    if f"W{version} DONE" in log or f"W{version} STOP" in log or "panic:" in log or p.poll()!=None: break
                    time.sleep(.5)
            finally:
                p.kill()
                p.wait()
        assert "root on md0" in log and f"W{version} DONE {count}/{count}" in log,log[-900:]
        assert log.index("REMOVE CF NOW") < log.index("CF empty.") < log.index(f"BEGIN 1/{count}")
        assert log.count("600s trial=")==samples and "mismatches=0" in log
        assert "PHOTO NOW" in log and "SD=0" in log
        if version>=29:
            assert "W29 awake PASS" in log
            assert f"W100 resets={1 if version==29 else 7} " in log
            if version==29:
                assert "wake=00000000" in log and "BEGIN 2/" not in log
            else:
                assert log.index("W29 awake PASS")<log.index("BEGIN 2/")
                assert log.index("Sharp 10s")<log.index("Linux 10s")<log.index("Control 600s")
        print(f"PASS diskless W{version} with {samples} simulated RTC samples")

if __name__=="__main__":
    import sys
    for arg in sys.argv[1:] or ["28"]:
        v=int(arg)
        boot(v,*{28:(18,8),29:(1,0),30:(12,6)}[v])
