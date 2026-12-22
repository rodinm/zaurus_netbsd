"""Replace a pending W30 one-shot with the CF checkpoint build, preserving W21."""
from pathlib import Path
from w30_card import check, place, install
import argparse
import os
import shutil
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument("cf", type=Path)
mode = parser.add_mutually_exclusive_group()
mode.add_argument("--verify", action="store_true")
mode.add_argument("--retry-r1", action="store_true")
mode.add_argument("--retry-r2", action="store_true")
args = parser.parse_args()
retry = args.retry_r1 or args.retry_r2
cf = args.cf.resolve(strict=True)
root = Path(__file__).resolve().parents[1]
out = root/"build/w30cf/C860_W100"
kernel = (out/"netbsd.w30cf").read_bytes()
md = (out/"md.img").read_bytes()
check(len(md) == 1048576 and md in kernel and len(kernel) < 5242880 and
      b"RETTYX_W30CF" in kernel and b"KEEP CF INSERTED" in md and
      b"/cf/logs/w30cf.log" in md and b"REMOVE CF" not in md, "bad W30CF")
check((cf/"logs").is_dir(), "missing logs directory")
for k in ("W21.OFF", "NOAUTO", "w24.once", "w28.go", "w29.go"):
    check(not (cf/k).exists(), k)

def render(name):
    return (root/"experimental/w28"/name).read_bytes().replace(
        b"w28", b"w30").replace(b"W28", b"W30")

launcher = render("go.sh").replace(b"Keep CF inserted until W30 says REMOVE CF NOW.",
                                   b"W30 CF AUTO. Leave CF inserted until power off.")
check(b"REMOVE CF" not in launcher, "obsolete message")
expected = {"netbsd.w30": kernel, "go.sh": launcher, "zboot": render("zboot-cf.sh"),
            "w30.go": b"W30\n"}
if not retry:
    check(not (cf/"w30.ran").exists(), "w30.ran")
if not args.verify:
    if retry:
        import hashlib
        check(not (cf/"w30.go").exists(), "already armed")
        check((cf/"w30.ran").read_bytes() == b"W30\n", "wrong marker")
        check((cf/"zboot").read_bytes() == expected["zboot"] and
              (cf/"go.sh").read_bytes() == launcher, "unknown loader")
        for key in ("netbsd.w21", "zboot.bak", "zbsdmod.o"):
            check((cf/key).read_bytes().startswith(b"\x7fELF"), key)
        digest = ("a96268d4bcd4cc9b1b9084a05c930ea83a459c3db3a706e37e8fe8ef1c961940"
                  if args.retry_r2 else
                  "cf6a4b9e979e30dfa84e6e13309c113e64d75956fe2219653c8e558bbb3c7666")
        check(hashlib.sha256((cf/"netbsd.w30").read_bytes()).hexdigest() == digest,
              "unexpected W30 CF kernel")
        check(b"w29_defaults" in kernel and b"W30 CF AUTO r3" in md, "missing r3")
        check(b"w29_base" in kernel and b"W100 veto" in md, "missing diagnostics")
    else:
        install(cf, 30, True)
    check(shutil.disk_usage(cf).free + (cf/"netbsd.w30").stat().st_size >
          len(kernel)+131072, "insufficient CF space")
    backup = Path(tempfile.mkdtemp(prefix="prior-", dir=out.parent))
    for key in expected:
        if retry and key == "w30.go":
            key = "w30.ran"
        place(backup/key, (cf/key).read_bytes())
    if retry:
        place(backup/"w30cf.log", (cf/"logs/w30cf.log").read_bytes())
    os.sync()
    print("Backup", backup, flush=True)
    # Disarm first. At any interruption the loader defaults to W21.
    (cf/("w30.ran" if retry else "w30.go")).unlink()
    os.sync()
    (cf/"netbsd.w30").unlink()
    place(cf/"netbsd.w30", kernel)
    if not retry:
        place(cf/"go.sh", launcher)
    os.sync()
    place(cf/"w30.go", expected["w30.go"])
    os.sync()
for key, data in expected.items():
    check((cf/key).read_bytes() == data, key)
print("Verified W30 CF AUTO")
