"""Build an offline Library index from UTF-8 TSV or a MediaWiki pages XML dump."""
import argparse
import bz2
from pathlib import Path
import re
import sqlite3
from xml.etree import ElementTree as ET


def wiki(path):
    opener = bz2.open if path.suffix == ".bz2" else open
    with opener(path, "rb") as f:
        events = ET.iterparse(f, events=("start", "end"))
        _, root = next(events)
        for event, page in events:
            if event != "end" or page.tag.split("}")[-1] != "page":
                continue
            if page.findtext("{*}ns") == "0" and page.find("{*}redirect") is None:
                title = page.findtext("{*}title", "")
                body = page.findtext("{*}revision/{*}text", "")
                # Plain introductory paragraphs. This is not a wikitext renderer.
                body = body[:65536].split("\n==", 1)[0]
                body = re.sub(r"<ref\b[^>]*>.*?</ref>|<[^>]+>", "", body, flags=re.S)
                for _ in range(4):
                    body = re.sub(r"\{\{[^{}]*\}\}", "", body)
                body = re.sub(r"\[\[(?:[^\]|]*\|)?([^\]]+)\]\]", r"\1", body)
                yield title, body.replace("''", "").strip()
            page.clear()
            root.clear()


def rows(path, reverse):
    if path.suffix != ".tsv":
        yield from wiki(path)
        return
    with path.open(encoding="utf-8-sig") as f:
        for line in f:
            if "\t" in line:
                key, value = line.strip().split("\t", 1) if "\t" in line.strip() else ("", "")
                yield key, value
                if reverse:
                    for word in value.split(","):
                        yield word.strip(), key


def build(source, target, reverse=False, limit=0):
    target.touch(exist_ok=False)
    try:
        db = sqlite3.connect(target)
        try:
            db.execute("CREATE TABLE entries(k TEXT PRIMARY KEY, title TEXT, body TEXT) WITHOUT ROWID")
            count = 0
            with db:
                for key, value in rows(source, reverse):
                    if not key or not value:
                        continue
                    normalized = key.lower().replace("ё", "е")
                    db.execute("INSERT OR IGNORE INTO entries VALUES(?,?,?)", (normalized, key, value))
                    count += 1
                    if limit and count >= limit:
                        break
                if not count:
                    raise ValueError("Empty reference")
        finally:
            db.close()
    except BaseException:
        target.unlink()
        raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--reverse", action="store_true", help="also index comma-separated TSV translations")
    parser.add_argument("--limit", type=int, default=0)
    args = parser.parse_args()
    build(args.input, args.output, args.reverse, args.limit)
