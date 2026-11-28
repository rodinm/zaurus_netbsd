#!/usr/bin/env python3
"""Rename libraries in the DT_NEEDED entries of an ELF32 (little-endian)
program in place: xorg_needed.py <program> <old>=<new> ...

The new name must not be longer than the old one; it is written over the old
string in .dynstr (padded with NULs), which only those DT_NEEDED entries may
point into (checked: another entry or a symbol whose name shares the string's
bytes stops the script). Run again it changes nothing (the old names are gone).
Used by scripts/02_create_image.sh on the X server: the SL-C860 reads its
card at ~1.7 MB/s, and every library the server names is mapped and
relocated when X starts."""
import struct
import sys

DT_NEEDED, DT_SONAME, DT_RPATH, DT_RUNPATH = 1, 14, 15, 29


def main():
    path = sys.argv[1]
    renames = [arg.encode().split(b"=", 1) for arg in sys.argv[2:]]
    data = bytearray(open(path, "rb").read())
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        sys.exit(f"{path}: not a little-endian ELF32 file")
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2e)
    sections = [struct.unpack_from("<10I", data, shoff + i * shentsize) for i in range(shnum)]
    shstr_off = sections[shstrndx][4]

    def section(name):
        for s in sections:
            n = data[shstr_off + s[0]:]
            if n[:n.index(b"\0")] == name:
                return s
        sys.exit(f"{path}: no {name.decode()} section")

    dynamic, dynstr, dynsym = section(b".dynamic"), section(b".dynstr"), section(b".dynsym")
    for s in sections:
        n = data[shstr_off + s[0]:]
        if n[:n.index(b"\0")] in (b".gnu.version_r", b".gnu.version_d"):
            sys.exit(f"{path}: has symbol versions naming libraries, not handled")
    strings = []    # (offset into .dynstr, kind) of every name in use
    for i in range(dynamic[5] // 8):
        tag, val = struct.unpack_from("<iI", data, dynamic[4] + i * 8)
        if tag in (DT_NEEDED, DT_SONAME, DT_RPATH, DT_RUNPATH):
            strings.append((val, tag))
    for i in range(dynsym[5] // 16):
        strings.append((struct.unpack_from("<I", data, dynsym[4] + i * 16)[0], "symbol"))

    changed = 0
    for old, new in renames:
        if len(new) > len(old):
            sys.exit(f"{new.decode()} is longer than {old.decode()}")
        start = data.find(b"\0" + old + b"\0", dynstr[4], dynstr[4] + dynstr[5])
        if start < 0:
            continue        # renamed before, or not needed
        offset = start + 1 - dynstr[4]
        users = [s for s in strings if offset <= s[0] < offset + len(old)]
        if any(s != (offset, DT_NEEDED) for s in users):
            sys.exit(f"{old.decode()}: shared with {users}, not renamed")
        data[start + 1:start + 1 + len(old)] = new + b"\0" * (len(old) - len(new))
        print(f"{path}: needs {new.decode()} instead of {old.decode()}")
        changed += 1
    if changed:
        open(path, "wb").write(data)


if __name__ == "__main__":
    main()
