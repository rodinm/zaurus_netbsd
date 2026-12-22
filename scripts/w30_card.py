"""Render the W29 or W30 one-shot launcher from the existing W28 loader.
Only accept a known, completed W28 card. Keep W21 and W24 intact.
"""
from pathlib import Path
import argparse
import os
import shutil
import tempfile

root = Path(__file__).resolve().parents[1]


def check(ok, msg):
    if not ok:
        raise SystemExit(str(msg))


def place(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(f.name, path)
    check(path.read_bytes() == data, path)


def install(cf, version, verify):
    tag = f"w{version}"
    out = root / "build" / tag / "C860_W100"
    name = f"netbsd.{tag}"
    kernel = (out / name).read_bytes()
    md = (out / "md.img").read_bytes()
    check(len(md) == 1048576 and len(kernel) < 5242880 and
          kernel.startswith(b"\x7fELF") and md in kernel and
          f"RETTYX_W{version}".encode() in kernel and b"w29_resets" in kernel and
          b"W29 awake" in md and b"REMOVE CF NOW" in md and
          (b"Sharp\0" in md) == (version == 30), "Wrong kernel or RAM image")
    old = root / "experimental/w28"
    scripts = {"go.sh": (old / "go.sh").read_bytes(),
               "zboot": (old / "zboot-cf.sh").read_bytes()}
    files = {name: kernel}
    for key, data in scripts.items():
        files[key] = data.replace(b"w28", tag.encode()).replace(b"W28", tag.upper().encode())
    marker = f"{tag}.go"
    files[marker] = (tag.upper()+"\n").encode()
    for key in ("netbsd.w21", "netbsd.w24", "zboot.bak", "zbsdmod.o"):
        check((cf/key).read_bytes().startswith(b"\x7fELF"), key)
    for key in ("W21.OFF", "NOAUTO", "w23.once", "w23.retry", "w23.start",
                "w24.once", "w25.go", "w26.go", "w27.go", "w28.go", "w29.go", "w30.go"):
        if key != marker:
            check(not (cf/key).exists(), key)
    if not verify:
        for key, data in scripts.items():
            check((cf/key).read_bytes() == data, key)
        for key in (name, marker, f"{tag}.ran"):
            check(not (cf/key).exists(), key)
        prev = cf / "netbsd.w28"
        check(prev.read_bytes() == (root/"build/w28/C860_W100/netbsd.w28").read_bytes(), prev)
        keep = shutil.disk_usage(cf).free > len(kernel)+131072
        check(keep or shutil.disk_usage(cf).free + prev.stat().st_size > len(kernel)+131072,
              "CF full")
        backup = Path(tempfile.mkdtemp(prefix="backup-", dir=out.parent))
        for key in ("netbsd.w28", "zboot", "go.sh", "w28.ran", "w24.hold"):
            place(backup/key, (cf/key).read_bytes())
        print("Backup", backup)
        os.sync()
        if not keep:
            prev.unlink()
        for key, data in files.items():
            if key == marker:
                os.sync()
            place(cf/key, data)
        os.sync()
    for key, data in files.items():
        check((cf/key).read_bytes() == data, key)
    print("Verified", tag.upper(), "one-shot")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("cf", type=Path)
    parser.add_argument("--version", type=int, choices=(29, 30), default=30)
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    install(args.cf.resolve(strict=True), args.version, args.verify)
