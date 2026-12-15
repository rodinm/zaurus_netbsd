"""Which build the tests check (scripts/02_create_image.sh, PROFILE=home|public).

ZAURUS_PROFILE=public (make test PROFILE=public): the image for publishing,
images/zaurus_cf_public.img from build/public/rootfs, Doom on Freedoom.
Otherwise the home build: images/zaurus_cf.img, build/rootfs, doom1.wad.
"""
import os
import tempfile
from functools import lru_cache
from pathlib import Path

PUBLIC = os.environ.get("ZAURUS_PROFILE", "") == "public"
ROOT = Path(__file__).resolve().parent.parent
IMAGE = ROOT / "images" / ("zaurus_cf_public.img" if PUBLIC else "zaurus_cf.img")
ROOTFS = ROOT / "build" / ("public/rootfs" if PUBLIC else "rootfs")
DOOM_WAD = "/games/doom/freedoom1.wad" if PUBLIC else "/games/doom/doom1.wad"


@lru_cache(maxsize=1)
def report_dir():
    """One directory per invocation, shared by the runner and its validators."""
    parent = ROOT / "build/test_reports" / ("public" if PUBLIC else "home")
    parent.mkdir(parents=True, exist_ok=True)
    return Path(tempfile.mkdtemp(prefix="run-", dir=parent))
