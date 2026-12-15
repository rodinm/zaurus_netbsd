"""Convert a DRM-free EPUB, PDF or photos into a Zaurus Library file."""
import argparse
import posixpath
import subprocess
import tempfile
import zipfile
from pathlib import Path
from urllib.parse import unquote
from xml.etree import ElementTree as ET


def epub(path):
    with zipfile.ZipFile(path) as z:
        def xml(name):
            if z.getinfo(name).file_size > 8 * 1024**2:
                raise ValueError("Oversized XML chapter")
            return ET.fromstring(z.read(name))

        pkg = xml("META-INF/container.xml").find(".//{*}rootfile").attrib["full-path"]
        doc = xml(pkg)
        items = {e.get("id"): e.get("href") for e in doc.findall(".//{*}manifest/{*}item")}
        parts = []
        size = 0
        for ref in doc.findall(".//{*}spine/{*}itemref"):
            href = unquote(items[ref.get("idref")].split("#")[0])
            chapter = xml(posixpath.normpath(posixpath.join(posixpath.dirname(pkg), href)))
            for p in chapter.findall(".//{*}body//*"):
                if p.tag.split("}")[-1] in {"p", "h1", "h2", "h3", "li", "pre"}:
                    line = " ".join("".join(p.itertext()).split())
                    size += len(line.encode()) + 1
                    if size > 4 * 1024**2:
                        raise ValueError("Split the book into smaller volumes")
                    parts.append(line)
        if not parts:
            raise ValueError("No readable paragraphs")
        return "\n".join(parts).encode()


def album(files, out):
    from PIL import Image, ImageOps

    def add(path):
        with Image.open(path) as im:
            gray = ImageOps.exif_transpose(im).convert("L")
            gray.thumbnail((480, 536), Image.Resampling.LANCZOS)
            page = Image.new("L", (480, 536), 255)
            page.paste(gray, ((480-gray.width)//2, (536-gray.height)//2))
            out.write(page.tobytes())

    out.write(b"ZPG1")
    for path in files:
        if path.suffix.lower() != ".pdf":
            add(path)
            continue
        with tempfile.TemporaryDirectory() as tmp:
            prefix = str(Path(tmp) / "page")
            subprocess.run(["pdftoppm", "-scale-to", "1072", "-gray", str(path.resolve()), prefix], check=True)
            pages = sorted(Path(tmp).glob("*.pgm"), key=lambda p: int(p.stem.split("-")[-1]))
            if not pages:
                raise ValueError("No PDF pages")
            for page in pages:
                add(page)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sources", type=Path, nargs="+")
    parser.add_argument("-o", "--output", type=Path, required=True)
    args = parser.parse_args()
    with args.output.open("xb") as out:
        try:
            if args.output.suffix.lower() == ".txt" and len(args.sources) == 1:
                out.write(epub(args.sources[0]))
            elif args.output.suffix.lower() == ".zpg":
                album(args.sources, out)
            else:
                parser.error("Use .txt for EPUB or .zpg for PDF and photos")
        except BaseException:
            args.output.unlink()
            raise
