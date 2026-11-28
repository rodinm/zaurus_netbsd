"""trim_rcd.py RC_D OFF_DIR — fast boot: keep only the rc.d scripts a Zaurus PDA
needs (KEEP below), move the others to OFF_DIR (move one back to enable it).

/etc/rc runs every script in /etc/rc.d, also the disabled ones (each checks its
rc.conf variable itself): ~0.17 s per script on the SL-C860, 25 s for 137.

Scripts in STUB do nothing on the PDA but order the others: each is replaced
by a stub with the same PROVIDE/REQUIRE/BEFORE lines and KEYWORD nostart, so
rcorder orders the boot as before and /etc/rc does not run it (the original
goes to OFF_DIR).

Two things keep rcorder's view of the kept scripts as before:
  * names the kept scripts REQUIRE or BEFORE that only removed scripts
    provide go into one placeholder, RC_D/PDA_REMOVED (KEYWORD nostart:
    rcorder resolves them, /etc/rc does not run it);
  * every ordering between two kept scripts that the removed ones implied
    (a -> removed -> b) is checked: the build fails if one is lost, so a new
    NetBSD release cannot silently reorder the boot.
"""
import os
import re
import shutil
import sys

KEEP = """
    CRITLOCALMOUNTED DAEMON DISKS LOGIN NETWORKING SERVERS
    resize_disklabel resize_root root zaurus_firstboot
    sysctl clearcritlocal wscons mountall cleartmp swap2
    local mixerctl exchange pdagui powerd
""".split()

# Run nothing the PDA needs (0.3-1.1 s each on the SL-C860), kept as stubs for
# the boot order: fsck_root, fsck and mountcritlocal/mountcritremote (root is
# not checked, fs_passno 0; no other file systems), swap1 (swap is a file:
# swap2), bootconf.sh, ttys (ttyflags), network (host name now in
# /etc/sysctl.conf, lo0 in /etc/rc.local), syslogd (started by /etc/rc.local
# once the desktop is up).
STUB = """
    fsck_root fsck swap1 mountcritlocal bootconf.sh ttys network
    mountcritremote syslogd
""".split()

# Orderings between kept scripts that only removed scripts implied, kept on
# purpose (RC_D/PDA_ORDER, nostart): syslogd -> named -> mountall
ORDER = [("syslogd", "mountall")]

PLACEHOLDER = "PDA_REMOVED"
STUB_MARK = "# Boot order only:"
ORDER_FILE = "PDA_ORDER"


def parse(path):
    info = {"PROVIDE": [], "REQUIRE": [], "BEFORE": [], "KEYWORD": []}
    with open(path, errors="replace") as f:
        for line in f:
            m = re.match(r"#\s*(PROVIDE|REQUIRE|BEFORE|KEYWORD):(.*)", line)
            if m:
                info[m.group(1)] += m.group(2).replace(",", " ").split()
    return info


def graph(scripts):
    """edges a -> b: a runs before b"""
    prov = {}
    for s, i in scripts.items():
        for p in i["PROVIDE"]:
            prov.setdefault(p, []).append(s)
    edges = {s: set() for s in scripts}
    for s, i in scripts.items():
        for r in i["REQUIRE"]:
            for p in prov.get(r, []):
                edges[p].add(s)
        for b in i["BEFORE"]:
            for p in prov.get(b, []):
                edges[s].add(p)
    return edges


def reach(edges, start):
    seen, todo = set(), [start]
    while todo:
        for n in edges[todo.pop()]:
            if n not in seen:
                seen.add(n)
                todo.append(n)
    return seen


def main():
    rcd, off = sys.argv[1], sys.argv[2]
    # both directories: an image rebuilt from the same rootfs has the removed
    # scripts in OFF_DIR already (a copy in RC_D wins: freshly unpacked sets;
    # not a stub of ours, whose original is in OFF_DIR)
    scripts, where = {}, {}
    for d in (off, rcd):
        for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            path = os.path.join(d, f)
            if f in (PLACEHOLDER, ORDER_FILE) or not os.path.isfile(path):
                continue
            if d == rcd and f in where and STUB_MARK in open(path, errors="replace").read():
                continue
            scripts[f], where[f] = parse(path), d
    missing = [k for k in KEEP + STUB if k not in scripts]
    if missing:
        sys.exit("trim_rcd: kept scripts not found: %s" % " ".join(missing))
    keep = {s: scripts[s] for s in KEEP + STUB}
    keep[ORDER_FILE] = {"PROVIDE": [ORDER_FILE.lower()], "KEYWORD": ["nostart"],
                        "REQUIRE": [scripts[a]["PROVIDE"][0] for a, b in ORDER],
                        "BEFORE": [scripts[b]["PROVIDE"][0] for a, b in ORDER]}
    full, kept = graph(scripts), graph(keep)
    lost = []
    for a in KEEP + STUB:
        before_full = reach(full, a) & set(KEEP + STUB)
        for b in sorted(before_full - reach(kept, a)):
            lost.append("%s before %s" % (a, b))
    if lost:
        sys.exit("trim_rcd: removing scripts would lose boot order:\n  " + "\n  ".join(lost))
    provided = {p for i in keep.values() for p in i["PROVIDE"]}
    needed = {n for i in keep.values() for n in i["REQUIRE"] + i["BEFORE"]} - provided
    os.makedirs(off, exist_ok=True)
    for s in scripts:
        dest = rcd if s in KEEP else off
        if where[s] != dest:
            shutil.move(os.path.join(where[s], s), os.path.join(dest, s))
    for s in STUB:
        with open(os.path.join(rcd, s), "w") as f:
            f.write("#!/bin/sh\n#\n")
            for k in ("PROVIDE", "REQUIRE", "BEFORE"):
                if scripts[s][k]:
                    f.write("# %s: %s\n" % (k, " ".join(scripts[s][k])))
            f.write("# KEYWORD: nostart\n#\n%s the PDA does not need %s\n"
                    "# (scripts/lib/trim_rcd.py), the original is in /etc/%s.\n"
                    % (STUB_MARK, s, off.split("/etc/", 1)[-1]))
        os.chmod(os.path.join(rcd, s), 0o755)
    with open(os.path.join(rcd, ORDER_FILE), "w") as f:
        f.write("#!/bin/sh\n#\n# Boot order the scripts moved to %s implied\n"
                "# (scripts/lib/trim_rcd.py); never run.\n#\n" % off.split("/etc/", 1)[-1])
        f.write("# PROVIDE: %s\n" % ORDER_FILE.lower())
        f.write("# REQUIRE: %s\n# BEFORE: %s\n# KEYWORD: nostart\n" % (
            " ".join(sorted(set(keep[ORDER_FILE]["REQUIRE"]))),
            " ".join(sorted(set(keep[ORDER_FILE]["BEFORE"])))))
    with open(os.path.join(rcd, PLACEHOLDER), "w") as f:
        f.write("#!/bin/sh\n#\n# Names of the scripts moved to %s (scripts/lib/trim_rcd.py),\n"
                "# needed by the remaining ones; never run.\n#\n" % off.split("/etc/", 1)[-1])
        f.write("# PROVIDE: %s\n# KEYWORD: nostart\n" % " ".join(sorted(needed)))
    for f in (PLACEHOLDER, ORDER_FILE):
        os.chmod(os.path.join(rcd, f), 0o755)
    print("rc.d: kept %d scripts and %d stubs, moved %d to %s" % (
        len(KEEP), len(STUB), len(scripts) - len(KEEP), off))


main()
