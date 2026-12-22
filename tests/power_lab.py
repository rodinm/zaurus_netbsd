"""Exercise Power Lab with simulated W20 registers on a disposable CF clone."""
import os
import re
from pathlib import Path
import time
import subprocess
import tempfile
from tests import profile
from tests.framework import QemuVM

with tempfile.TemporaryDirectory(dir=profile.IMAGE.parent) as work:
    w32=os.getenv("LAB_W32")
    scan=os.getenv("LAB_SCAN")=="1"
    fat = Path(work) / "fat"
    (fat / "logs").mkdir(parents=True)
    if w32:
        (fat/"w32.start").touch()
        if w32=="fault": (fat/"w32.fault").touch()
    panel=os.getenv("LAB_PANEL")
    batch=os.getenv("LAB_BATCH")
    if batch:
        (fat/"w23.plan").write_text(batch+"\n" if batch in ("full","sweep","matrix","survey") else "quick\n")
        (fat/"w23.start").touch()
        if batch=="resume":
            (fat/"logs/w23.log").write_text("W23 quick\nB 0\nP 0\nB 1\n")
        else: (fat/"w23.retry").touch()
    if panel: (fat/"panel22.once").write_text("panel")
    if scan: (fat/"w20.once").write_text("night\n")
    target=fat/"inbox/update/usr/bin"
    target.mkdir(parents=True)
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda/pda_home.c",
                    * (["tests/w32_inputs.c","-DW32_SIM"] if w32 else ["tests/lab_inputs.c"]),"-Wl,--wrap=sysctlbyname",
                    "-o",target/"pda_home","-lX11","-lsqlite3"], check=True)
    subprocess.run(["scripts/cross-cc.sh","-O2","-Wall","-Werror","apps/pda/power_lab.c",
                    * (["tests/w32_inputs.c","-DW32_SIM"] if w32 else ["tests/lab_inputs.c"]),"-Wl,--wrap=sysctlbyname",
                    "-o",target/"power_lab","-lX11"],check=True)
    image = Path(work) / "test.img"
    subprocess.run(["cp", "-c", profile.IMAGE, image], check=True)
    subprocess.run(["build/tools/bin/nbmakefs", "-t", "msdos", "-o",
                    "volume_label=ZAURUS,fat_type=16", "-O", "1048576",
                    "-s", "67108864", image, fat], check=True)
    pipe = work + "/monitor"
    for suffix in (".in", ".out"):
        os.mkfifo(pipe + suffix)
    monitor = os.open(pipe + ".in", os.O_RDWR | os.O_NONBLOCK)
    reader = os.open(pipe + ".out", os.O_RDWR | os.O_NONBLOCK)
    vm = QemuVM(drive_path=str(image), extra_args=["-rotate", "90", "-monitor", "pipe:" + pipe])

    def snapshot(name):
        path=profile.report_dir().resolve()/("desktop-"+name+".ppm")
        path.parent.mkdir(parents=True,exist_ok=True)
        os.write(monitor,f"screendump {path}\n".encode())
        time.sleep(1)
        assert path.stat().st_size>640*480
        print(path,flush=True)
        return path.read_bytes()

    try:
        vm.start_with_retry()
        ok,log=vm.exec_command("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done; "
            "grep pda_home $(cat /var/run/exchange.logdir)/update.txt",timeout=80)
        assert ok and "updated: /usr/bin/pda_home" in log,log
        time.sleep(2)
        def key(k,wait=.65):
            os.write(monitor,f"sendkey {k} 120\n".encode())
            time.sleep(wait)
        def command(cmd):
            ok,log=vm.exec_command(cmd,timeout=25)
            print(log,flush=True)
            assert ok
            return log
        if w32:
            for _ in range(60):
                time.sleep(2)
                log=command("tail -2 /exchange/logs/w32.log")
                if "SUMMARY" in log: break
            key("q")
            assert "w32.used" in command("ls /exchange/w32.*")
            if w32=="fault":
                assert "SUMMARY CF IO 3/52 measured_s=0" in log
            else:
                assert "SUMMARY PASS 52/52 measured_s=28800 ADC=215->214" in log
            print("PASS W32",w32)
            raise SystemExit(0)
        if batch:
            if batch=="fault": command("touch /tmp/ram-fault")
            for _ in range(65 if batch in ("full","survey","matrix") else 30):
                time.sleep(2)
                if "SUMMARY" in command("tail -1 /exchange/logs/w23.log"): break
            key("q",1)
            log=command("cat /exchange/logs/w23.log")
            assert "# POWER gate=3" in log and "# POWER gate=0" in log
            assert "w23.used" in command("ls /exchange/w23.*")
            if batch=="resume":
                assert "SUMMARY PARTIAL" in log and "# Interrupted VRAM" in log
                assert "trial=11" in log and "trial=13" not in log
            elif batch=="fault":
                assert "SUMMARY VRAM VERIFY" in log and "trial=11" not in log
            elif batch in ("matrix","survey"):
                if batch=="survey": assert "trial=13 armed=120 slept=120" in log
                assert "SUMMARY PASS" in log
                assert re.findall(r"END PASS trial=(\d+) armed=600",log)==["0","14","15","16","16","15","14","0"]
            else:
                if batch=="sweep": assert "END PASS trial=16" in log
                assert "SUMMARY PASS" in log and "trial=13 armed=120 slept=120" in log
                if batch=="full":
                    assert "# TOTAL Stress seconds=200" in log
                    assert "# TOTAL Deep ADC seconds=1200" in log
                    assert "# TOTAL Combined ADC seconds=1200" in log
            print("PASS batch",batch)
            raise SystemExit(0)
        if panel:
            if panel=="fault": command("touch /tmp/ram-fault")
            time.sleep(24)
            summary=command("cat /exchange/logs/panel22.log")
            markers=command("ls /exchange/panel22.*")
            assert "panel22.used" in markers and "panel22.once" not in markers
            snapshot("panel-"+panel)
            if panel=="fault":
                assert "END VRAM VERIFY trial=11" in summary and "trial=12" not in summary
            else:
                assert re.findall(r"END PASS trial=(\d+)",summary)==["11","12"],summary
                assert "tg=2 cold=5 vram=0 pll=96/96" in summary
            print("PASS panel auto",panel)
            raise SystemExit(0)
        if scan:
            command("ls /exchange/w20.*")
            command("touch /tmp/night-limit")
            time.sleep(38)
            summary=command("cat /exchange/logs/night-*")
            snapshot("overnight")
            assert "SUMMARY PASS 8/8 measured=28800 actual=28800" in summary,summary
            assert "W20 Night auto=1" in summary
            assert re.findall(r"HOUR (\d+)",summary)==list("12345678")
            assert re.findall(r"PASS samples=1 armed=(\d+)",summary)==["10","900","2700"]+["3600"]*7
            assert summary.count("CKEN=000010e8/00000000/000010e8")==10
            assert summary.count("Cold step=5 RAM=40080002/00040003")==10
            assert "PLL=4b008603/" not in summary
            markers=command("ls /exchange/w20.*")
            assert "w20.used" in markers and "w20.once" not in markers
            key("q",1)
            command("touch /tmp/energy-stop")
            key("s")
            snapshot("scan-confirm")
            key("y",4)
            snapshot("scan-stop")
            assert "SUMMARY STOPPED 0/4" in command("cat /exchange/logs/scan-*")
            key("l")
            command("ls /var/run/w20-standard-lid")
            key("l")
            command("test ! -e /var/run/w20-standard-lid")
            command("touch /tmp/night-low")
            key("n")
            key("y",7)
            summary=command("grep SUMMARY /exchange/logs/night-*")
            assert "SUMMARY LOW BATTERY 1/8" in summary,summary
            key("q",1)
            command("touch /tmp/energy-stop")
            key("n")
            key("y",4)
            assert "SUMMARY STOPPED 0/8" in command("grep SUMMARY /exchange/logs/night-*")
            command("touch /tmp/ram-fault")
            key("n")
            key("y",4)
            summary=command("grep SUMMARY /exchange/logs/night-*")
            assert "SUMMARY VRAM VERIFY 0/8" in summary,summary
            snapshot("night-fault")
            key("q")
            print("PASS W20 overnight, capped RTC, early wake, low battery and VRAM fault")
            raise SystemExit(0)
        key("b",3)
        command("pgrep -lf power_lab")
        start=snapshot("lab")
        # Both W14 battery readings are -1 before this first request.
        command("touch /tmp/energy-stop")
        key("9")
        key("y",4)
        snapshot("early")
        early=command("cat /exchange/logs/energy-*")
        assert "STOPPED   0/3" in early and "Extended" not in early,early
        key("4")
        for _ in range(3):
            key("7")
            key("y",4)
            snapshot("scan-stop")
            key("m")
        key("a")
        key("1")
        key("n")
        key("2")
        key("y",6)
        snapshot("result")
        key("b")
        key("3")
        key("y",6)
        key("c")
        key("1")
        key("y",31)
        for flag in ("retry","lost","slow","rescue"):
            command("touch /tmp/cf-"+flag)
            key("2" if flag=="rescue" else "1")
            key("y",5)
        command("touch /tmp/cf-reprobe")
        key("8")
        key("y",20)
        snapshot("compare")
        command("touch /tmp/cf-init")
        key("8")
        key("y",5)
        snapshot("failed")
        command("touch /tmp/cf-held")
        key("1")
        key("y",4)
        snapshot("held")
        queue=command("cat /exchange/logs/cfqueue.csv")
        assert ",1,0,20,100,write,512,0,0,idle,0,0" in queue,queue
        key("5")
        assert snapshot("results")!=start
        log=command("cat /exchange/logs/powerlab.csv")
        for item in (",A,2,1,1200,210,208,PASS",",B,3,1,3600,210,208,PASS",",C,1,10,100,210,208,PASS"):
            assert item in log,log
        assert log.count("CF RETRY")==2 and log.count("CF SLOW")==1, log
        assert "CF PRE BUSY" in log,log
        assert "CF RECOVERED" in log,log
        assert [r.split(",")[12] for r in log.splitlines() if ",4,12,0," in r and ",PASS," in r]==["1","2","0"],log
        rows=[r.split(",") for r in log.splitlines() if ",C,6," in r]
        assert [(r[12],r[7],r[17]) for r in rows]==[("1","CF REPROBE","0"),("2","PASS","0"),("1","CF NOT READY","16")],rows
        assert len(rows[-1])==24 and rows[-1][19]=="3"
        key("4")
        command("touch /tmp/energy-cap")
        key("9")
        key("y",36)
        snapshot("energy")
        full=command("cat /exchange/logs/energy-*")
        assert "PASS   3/3   Sleep 1h 21m 40s" in full,full
        assert "sleep 1200s   cycles 2" in full and "sleep 3600s   cycles 4" in full,full
        assert "Estimated drop 3.7 pp/h" in full,full
        key("4")
        for _ in range(3):
            key("d")
            key("2")
            key("y",9)
        snapshot("trials")
        assert command("tail -3 /exchange/logs/powerlab.csv").count(",C,2,2,1200,210,208,PASS,")==3
        rails=command("tail -9 /exchange/logs/rails.csv")
        assert [int(r.split(",")[2]) for r in rails.splitlines() if re.match(r"^\d+,",r)]==[1]*3+[2]*3+[3]*3,rails
        key("q")
        print("PASS Power Lab")
    finally:
        vm.stop()
        os.close(monitor)
        os.close(reader)
