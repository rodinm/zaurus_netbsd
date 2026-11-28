#!/usr/bin/env python3
"""Profile from apps/tools/sdlprof.c on the device: where the CPU time went, by
function. Usage: sdlprof_report.py <prefix> [program]
<prefix>.samples ("pc lr" in hex, one per 10 ms of CPU time) and <prefix>.maps
(loaded objects) come from the device's FAT (logs/<boot>/fallout-prof.txt.*);
[program] is the unstripped copy of the main program (default: Fallout's).
Libraries are looked up in build/sysroot and build/rootfs; functions are named
by addr2line where there are symbols, else by the nearest exported symbol."""
import bisect
import collections
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ADDR2LINE = os.path.join(ROOT, "build/tools/bin/arm--netbsdelf-eabi-addr2line")
NM = os.path.join(ROOT, "build/tools/bin/arm--netbsdelf-eabi-nm")


def local_file(obj, program):
    if obj == "main":
        return program
    for top in ("build/sysroot", "build/rootfs"):
        path = os.path.join(ROOT, top, obj.lstrip("/"))
        if os.path.isfile(path):
            return path
    return None


def read_maps(path):
    segs = []           # (start, end, bias, object)
    for line in open(path):
        if line.startswith("#"):
            continue
        bias, start, end, obj = line.split(None, 3)
        segs.append((int(start, 16), int(end, 16), int(bias, 16), obj.strip()))
    segs.sort()
    return segs


def find(segs, starts, addr):
    i = bisect.bisect_right(starts, addr) - 1
    if i >= 0 and segs[i][0] <= addr < segs[i][1]:
        return segs[i]
    return None


def names(path, addrs):
    """file address -> function name for one object"""
    result = {}
    if path is None:
        return {a: "?" for a in addrs}
    addrs = sorted(addrs)
    out = subprocess.run([ADDR2LINE, "-f", "-C", "-e", path] + ["%x" % a for a in addrs],
                         capture_output=True, text=True).stdout.split("\n")
    for i, a in enumerate(addrs):
        result[a] = out[2 * i] if 2 * i < len(out) else "??"
    if any(v == "??" for v in result.values()):
        syms = []
        for flags in (["-C"], ["-D", "-C"]):   # the symbol table, else the dynamic one
            for line in subprocess.run([NM, "--defined-only"] + flags + [path],
                                       capture_output=True, text=True).stdout.splitlines():
                parts = line.split(None, 2)
                if len(parts) == 3 and parts[1] in "TtWw":
                    syms.append((int(parts[0], 16), parts[2]))
            if syms:
                break
        syms.sort()
        keys = [s[0] for s in syms]
        for a, n in result.items():
            if n == "??":
                i = bisect.bisect_right(keys, a) - 1
                result[a] = (syms[i][1] + "+%#x" % (a - syms[i][0])) if i >= 0 else "??"
                # beyond the exported symbol: a static function of the library
                result[a] = result[a] if i < 0 or a - syms[i][0] < 0x400 else "(%s, static near %s)" % (os.path.basename(path), syms[i][1])
    return result


def main():
    prefix = sys.argv[1]
    program = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "build/obj/fallout1/fallout1-ce.unstripped")
    segs = read_maps(prefix + ".maps")
    first = open(prefix + ".maps").read().splitlines()[1].split(None, 3)[3].strip()
    segs = [(a, b, c, "main" if o == first else o) for a, b, c, o in segs]   # the program
    starts = [s[0] for s in segs]
    pcs = []
    for line in open(prefix + ".samples"):
        parts = line.split()
        if len(parts) == 2:
            pcs.append((int(parts[0], 16), int(parts[1], 16)))
    total = len(pcs)
    wanted = collections.defaultdict(set)   # object -> file addresses
    located = []
    for pc, lr in pcs:
        row = []
        for a in (pc, lr):
            seg = find(segs, starts, a)
            if seg is None:
                row.append(("kernel or unknown", None))
            else:
                fa = a - seg[2]
                wanted[seg[3]].add(fa)
                row.append((seg[3], fa))
        located.append(row)
    named = {}
    for obj, addrs in wanted.items():
        n = names(local_file(obj, program), addrs)
        for a, name in n.items():
            named[(obj, a)] = name
    self_count = collections.Counter()
    caller_count = collections.Counter()
    by_object = collections.Counter()
    for (pobj, pa), (lobj, la) in located:
        fn = named.get((pobj, pa), "?") if pa is not None else "?"
        self_count[(os.path.basename(pobj), fn)] += 1
        by_object[os.path.basename(pobj)] += 1
        if la is not None:
            caller_count[(os.path.basename(pobj), fn, named.get((lobj, la), "?"))] += 1
    print(f"{total} samples of 10 ms CPU time ({total / 100:.0f} s)\n")
    print("by object:")
    for obj, n in by_object.most_common():
        print(f"  {100 * n / total:5.1f}%  {obj}")
    print("\nby function (self):")
    for (obj, fn), n in self_count.most_common(40):
        print(f"  {100 * n / total:5.1f}%  {fn}  [{obj}]")
    print("\nhottest function <- its caller (from lr):")
    for (obj, fn, caller), n in caller_count.most_common(25):
        print(f"  {100 * n / total:5.1f}%  {fn} <- {caller}  [{obj}]")


if __name__ == "__main__":
    main()
