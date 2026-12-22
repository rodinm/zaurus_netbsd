"""No removable media. Execute the actual generated shell with a fake zboot."""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
from scripts import w30_card as card

with TemporaryDirectory(dir="build") as d:
    base = Path(d).resolve()
    proj = card.root
    card.root = base
    (base/"experimental").symlink_to(proj/"experimental")
    for v in (28, 29, 30):
        dest = base/f"build/w{v}"
        dest.mkdir(parents=True)
        (dest/"C860_W100").symlink_to(proj/f"build/w{v}/C860_W100")
    for v in (29, 30):
        cf = base/f"cf{v}"
        cf.mkdir()
        for key in ("netbsd.w21", "netbsd.w24", "zboot.bak", "zbsdmod.o"):
            (cf/key).write_bytes(b"\x7fELF")
        for key, src in (("go.sh", "go.sh"), ("zboot", "zboot-cf.sh")):
            (cf/key).write_bytes((proj/"experimental/w28"/src).read_bytes())
        (cf/"netbsd.w28").write_bytes((proj/"build/w28/C860_W100/netbsd.w28").read_bytes())
        (cf/"w24.hold").write_text("W24\n")
        (cf/"w28.ran").write_text("W28\n")
        (cf/"w28.go").touch()
        try:
            card.install(cf, v, False)
            raise AssertionError("overwrote pending W28")
        except SystemExit as e:
            assert str(e) == "w28.go"
        (cf/"w28.go").unlink()
        card.install(cf, v, False)
        card.install(cf, v, True)
        if v == 30:
            (cf/"logs").mkdir()
            cmd = ["python3", "scripts/w30cf_card.py", str(cf)]
            subprocess.run(cmd, check=True)
            subprocess.run(cmd+["--verify"], check=True)
            assert b"REMOVE CF" not in (cf/"go.sh").read_bytes()
        (cf/"zboot.bak").write_text("#!/bin/sh\ncat\n")
        script = (cf/"zboot").read_text().replace("cf=/mnt/cf", f"cf={cf}")
        script = script.replace(f"/tmp/zboot-w{v}", str(cf/"loader"))

        def boot():
            return subprocess.check_output(["sh", "-c", script], stdin=subprocess.DEVNULL).splitlines()

        assert boot() == [f"xboot path:/mnt/cf/netbsd.w{v}".encode(), b"quit"]
        assert (cf/f"w{v}.ran").exists() and boot()[0].endswith(b"netbsd.w21")
        assert (cf/"w24.hold").read_text() == "W24\n"
        print(f"PASS W{v} one shot and W21 fallback")
