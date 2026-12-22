"""Inspect or stage a bounded Power Lab run on a mounted W21/W22/W23 CF."""
import argparse
import os
import re
from pathlib import Path
import shutil
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("card", type=Path)
parser.add_argument("--arm", choices=["quick", "day", "full", "night","sweep","matrix","survey"])
args = parser.parse_args()
card = args.card.resolve()
report = card/"logs/w23.log"

def compare(lines):
    masks = {"W23 matrix": "ffe01", "W23 survey": "ffe1f"}
    if not lines or lines[0] not in masks:
        return
    mask = masks[lines[0]]
    name = lines[0].split()[1]
    expected = f"SUMMARY PASS plan={name} passed={mask} selected={mask}"
    samples = []
    for line in lines:
        match = re.match(r"# END PASS trial=(\d+) armed=600 slept=(\d+) wake=80000000 ADC=(\d+)->(\d+) ", line)
        if match:
            trial, slept, start, end = map(int, match.groups())
            if 600 <= slept <= 605 and 195 <= start < 255 and 195 <= end < 255:
                samples.append((trial, start-end))
    if (lines[-1] != expected or [x for x,_ in samples] != [0,14,15,16,16,15,14,0]
            or any(line.startswith("# Interrupted") for line in lines)):
        print("Incomplete or interrupted comparison. No ADC aggregate.")
        return
    print("Raw ADC drop per 10 min, forward / reverse (not current)")
    for trial, label in [(0,"Deep"), (14,"Remote"), (15,"Keys"), (16,"Both")]:
        a,b = [drop for i,drop in samples if i == trial]
        print(f"{label:7} {a:+d} / {b:+d}  sum {a+b:+d}")

if report.is_file():
    lines = report.read_text(errors="replace").splitlines()
    compare(lines)
    for line in lines:
        if line.startswith(("# TOTAL", "# Interrupted", "# Dependency", "SUMMARY")):
            print(line)
    if not args.arm:
        print("Last record:", lines[-1:] or "empty")
if not args.arm:
    raise SystemExit(0)

def require(ok, message):
    if not ok:
        raise SystemExit(message)

def same(path, data):
    return path.is_file() and path.read_bytes() == data

def install(path, data):
    if same(path, data):
        return
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(data)
        tmp.flush()
        os.fsync(tmp.fileno())
    os.replace(tmp.name, path)
    require(same(path, data), f"Verification failed: {path}")

loaders = [(root/f"experimental/str/zboot-w{i}.sh").read_bytes() for i in (21,22,23)]
require(any(same(card/"zboot", data) for data in loaders), "Unexpected loader")
for name in ("netbsd.w21", "zboot.bak"):
    require((card/name).read_bytes()[:4]==b"\x7fELF", f"Missing ELF {name}")
for name in ("W21.OFF","NOAUTO","w22.once","panel22.once","w23.start","w23.retry",
             "w23.once","inbox/update","inbox/rollback","inbox/w23stage"):
    require(not (card/name).exists(), f"Existing marker or update: {name}")
require((card/"logs").is_dir() and (card/"inbox").is_dir(), "Missing exchange directories")
kernel = (root/"build/str/netbsd-ZAURUS_C860_STR_W100").read_bytes()
require(b"W23 CF attempt=" in kernel and b"dir2_sleep" in kernel, "Build W23.1 C860_W100 first")
pkg = root/"build/d32/pkg/inbox/update/usr/bin"
apps = {name:(pkg/name).read_bytes() for name in ("pda_home","pda_idle","pda-power","power_lab")}
require(b"w23.start" in apps["pda_home"] and b"POWER LAB   /   W23.1" in apps["power_lab"],
        "Build desktop32 first")
need = 1024*1024 + (0 if same(card/"netbsd.w23",kernel) else len(kernel))
require(shutil.disk_usage(card).free >= need, "Insufficient space for staging")
if report.exists():
    require(b"\nSUMMARY " in report.read_bytes(), "Inspect incomplete w23.log before rearming")
    for serial in range(1,10000):
        archive=report.with_name(f"w23-{serial:04d}.log")
        if not archive.exists():
            report.rename(archive)
            print("Archived",archive)
            break
    else:
        raise SystemExit("No free report slot")
install(card/"netbsd.w23",kernel)
install(card/"W23.txt",(root/"docs/fat/W23.txt").read_bytes())
install(card/"w23.plan",(args.arm+"\n").encode())
# w23.used is also created by revision 0. It cannot certify the UI version.
stage=card/"inbox/w23stage"
(stage/"usr/bin").mkdir(parents=True)
for name,data in apps.items():
    install(stage/"usr/bin"/name,data)
stage.rename(card/"inbox/update")
for name,data in apps.items():
    require(same(card/"inbox/update/usr/bin"/name,data),name)
install(card/"zboot",loaders[-1])
os.sync()
install(card/"w23.once",b"W23\n")
os.sync()
print("Verified and armed",args.arm)
