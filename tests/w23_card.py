"""Integration check with built ARM artifacts and a disposable CF directory."""
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(dir="build") as folder:
    cf = Path(folder)
    (cf/"logs").mkdir()
    (cf/"inbox").mkdir()
    (cf/"w23.used").touch()
    (cf/"zboot").write_bytes(Path("experimental/str/zboot-w23.sh").read_bytes())
    for name in ("zboot.bak","netbsd.w21"):
        (cf/name).write_bytes(b"\x7fELF")
    report = cf/"logs/w23.log"
    cmd = [sys.executable, "scripts/w23_card.py", folder]
    arm = cmd + ["--arm", "survey"]
    rows = ["W23 matrix"]
    for i in (0,14,15,16,16,15,14,0):
        rows.append(f"# END PASS trial={i} armed=600 slept=600 wake=80000000 ADC=210->208 pct=80->75")
    report.write_text("\n".join(rows)+"\n")
    assert subprocess.run(arm, capture_output=True).returncode != 0
    assert not (cf/"w23.once").exists()
    rows.append("SUMMARY PASS plan=matrix passed=ffe01 selected=ffe01")
    text = "\n".join(rows)+"\n"
    report.write_text(text.replace("slept=600","slept=1",1))
    assert b"No ADC aggregate" in subprocess.check_output(cmd)
    report.write_text(text)
    assert subprocess.check_output(arm).count(b"sum +4")==4
    assert (cf/"logs/w23-0001.log").read_text()==text
    assert (cf/"w23.once").is_file() and (cf/"w23.plan").read_text()=="survey\n"
    assert b"W23.1" in (cf/"inbox/update/usr/bin/power_lab").read_bytes()
    assert (cf/"netbsd.w21").read_bytes()==b"\x7fELF"
    assert subprocess.run(arm,capture_output=True).returncode != 0
