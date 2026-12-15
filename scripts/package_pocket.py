"""Run from repository root after building the image."""
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

with ZipFile("build/zaurus-pocket-maps.zip", "w", ZIP_DEFLATED) as z:
    for name in ("home", "media", "player", "library", "maps", "unix"):
        path = "usr/bin/pda_" + name
        z.write("build/rootfs/" + path, "inbox/update/" + path)
    for path in sorted(Path("apps/unix").glob("*.lua")):
        z.write(path, "inbox/update/usr/share/pocket/" + path.name)
    z.write("build/mc/libxmp-LICENSE", "inbox/update/usr/share/doc/zaurus_os/libxmp-LICENSE")
    with tempfile.TemporaryDirectory() as tmp:
        db = Path(tmp) / "Pocket.zdb"
        subprocess.run(["python3", "scripts/prepare_reference.py", "docs/Pocket.tsv",
                        db, "--reverse"], check=True)
        z.write(db, "Books/Pocket.zdb")
    z.write("docs/Start.txt", "Books/Start.txt")
    z.write("apps/unix/World.mbtiles", "Maps/World.mbtiles")
    for name in ("reference", "media", "maps"):
        z.write(f"scripts/prepare_{name}.py", f"tools/prepare_{name}.py")
    z.write("docs/GUIDE.md", "GUIDE.md")
    z.write("docs/GUIDE.en.md", "GUIDE_EN.md")
    z.write("THIRD_PARTY.md", "THIRD_PARTY.md")
    for name in ("Photos/", "Video/", "Pocket/"):
        z.writestr(name, b"")
