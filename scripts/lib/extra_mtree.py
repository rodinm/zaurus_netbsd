#!/usr/bin/env python3
"""scripts/lib/extra_mtree.py — mtree entries (root:wheel) for files that are in
the rootfs but not in the NetBSD set specs: our programs, rc.d scripts, /games,
/netbsd, ... Without them makefs takes the owner from the build host (uid 501).

Usage: extra_mtree.py <rootfs> <spec>   -> prints entries to append to <spec>
"""
import os, stat, sys

rootfs, spec = sys.argv[1], sys.argv[2]
known = set()
with open(spec) as f:
    for line in f:
        if line.startswith("."):
            known.add(line.split()[0])

def esc(path):
    # mtree(5) escapes unusual characters as octal
    return "".join(c if c.isalnum() or c in "._-/+,@" else "\\%03o" % ord(c) for c in path)

out = []
for dirpath, dirnames, filenames in os.walk(rootfs):
    dirnames.sort()
    for name in [""] + sorted(dirnames + filenames):
        full = os.path.join(dirpath, name) if name else dirpath
        if name in dirnames:
            continue  # visited as dirpath later
        rel = "." + full[len(rootfs):]
        if rel in (".",) or esc(rel) in known or rel in known:
            continue
        st = os.lstat(full)
        mode = "mode=%04o" % stat.S_IMODE(st.st_mode)
        if stat.S_ISDIR(st.st_mode):
            kind = "type=dir"
        elif stat.S_ISLNK(st.st_mode):
            kind = "type=link link=" + esc(os.readlink(full))
        elif stat.S_ISREG(st.st_mode):
            kind = "type=file"
        else:
            continue  # device nodes come from MAKEDEV
        out.append(f"{esc(rel)} {kind} uname=root gname=wheel {mode}")
print("\n".join(out))
