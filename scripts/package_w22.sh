#!/bin/sh
# Stage only after building C860_W100 and desktop32. Never touch a device.
set -eu
cd "$(dirname "$0")/.."
kernel=build/str/netbsd-ZAURUS_C860_STR_W100
build/tools/bin/arm--netbsdelf-eabi-nm "$kernel" | grep -q ' b tg_step$'
mkdir -p build/w22
python3 - <<'PY'
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from hashlib import sha256
files = {
    "netbsd.w22": "build/str/netbsd-ZAURUS_C860_STR_W100",
    "zboot": "experimental/str/zboot-w22.sh",
    "W22.txt": "docs/fat/W22.txt",
}
for binary in ("pda_home", "pda_idle", "power_lab", "pda-power"):
    name = "inbox/update/usr/bin/" + binary
    files[name] = "build/d32/pkg/" + name
assert b"panel22.once" in Path(files["inbox/update/usr/bin/pda_home"]).read_bytes()
assert b"POWER LAB   /   W22.2" in Path(files["inbox/update/usr/bin/power_lab"]).read_bytes()
out = Path("build/w22/rettyx-z860-w22.zip")
with ZipFile(out, "w", ZIP_DEFLATED) as z:
    for name, path in files.items():
        z.write(path, name)
    z.writestr("panel22.once", "panel\n")
    z.writestr("w22.once", "W22 automatic panel test\n")
with ZipFile(out) as z:
    assert z.testzip() is None
    for name, path in files.items():
        assert z.read(name) == Path(path).read_bytes()
print(sha256(out.read_bytes()).hexdigest(), out)
PY
