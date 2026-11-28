"""Which build the tests check (scripts/02_create_image.sh, PROFILE=home|public).

ZAURUS_PROFILE=public (make test PROFILE=public): the image for publishing,
images/zaurus_cf_public.img from build/public/rootfs, Doom on Freedoom.
Otherwise the home build: images/zaurus_cf.img, build/rootfs, doom1.wad.
"""
import os
from pathlib import Path

PUBLIC = os.environ.get("ZAURUS_PROFILE", "") == "public"
ROOT = Path(__file__).resolve().parent.parent
IMAGE = ROOT / "images" / ("zaurus_cf_public.img" if PUBLIC else "zaurus_cf.img")
ROOTFS = ROOT / "build" / ("public/rootfs" if PUBLIC else "rootfs")
DOOM_WAD = "/games/doom/freedoom1.wad" if PUBLIC else "/games/doom/doom1.wad"
