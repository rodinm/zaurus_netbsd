"""Boot W25 with only a disposable MBR/FAT16 SD and simulated STR."""
from pathlib import Path
import struct
import subprocess
import tempfile
import time
from tests.framework import QemuVM

out=Path("build/w25/QEMU")
with tempfile.TemporaryDirectory(dir=out) as tmp:
    d=Path(tmp)
    (d/"fat/data/w25").mkdir(parents=True)
    (d/"fat/data/w25/id.txt").write_text("W25\n")
    sd=d/"sd.img"
    with sd.open("wb") as f:
        f.truncate(64<<20)
        f.seek(446)
        f.write(struct.pack("<B3sB3sII",0,b"\0"*3,6,b"\0"*3,2048,63*2048))
        f.seek(510)
        f.write(b"\x55\xaa")
    subprocess.run(["build/tools/bin/nbmakefs","-t","msdos","-o","fat_type=16","-O","1048576",
                    "-s",str(63<<20),sd,d/"fat"],check=True)
    vm=QemuVM(kernel_path=str(out/"netbsd.w25"),attach_sd=False,drive_path=str(sd),drive_interface="sd")
    cmd=vm.build_cmd()
    assert any("if=sd" in s and "snapshot=on" in s for s in cmd)
    cmd[cmd.index("-audiodev")+1]="wav,id=snd0,path="+tmp+"/sound.wav"
    with (out/"serial.log").open("wb") as f:
        p=subprocess.Popen(cmd+["-monitor","none"],stdout=f,stderr=f)
        try:
            for _ in range(105):
                log=(out/"serial.log").read_text(errors="replace")
                if "W25 DONE" in log or "W25 STOP" in log or "panic:" in log or p.poll()!=None: break
                time.sleep(.5)
        finally:
            p.kill()
            p.wait()
    assert "root on md0" in log and "W25 DONE 3/3" in log and log.count("PASS SD ")==3,log[-900:]
    assert log.index("REMOVE CF NOW") < log.index("CF empty.") < log.index("BEGIN 1/3")
    print("PASS: RAM root and three simulated sleeps with SD checkpoints")
