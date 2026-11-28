"""check_nes_markers.py NM BINARY — the save states of the InfoNES front-end
snapshot what lies between nes_core_bss_begin/_end (and _data_): the core's
globals must be inside, the front-end's outside. Exit status 1 if not."""
import subprocess
import sys

syms = {}
out = subprocess.run([sys.argv[1], sys.argv[2]], capture_output=True, text=True).stdout
for line in out.splitlines():
    f = line.split()
    if len(f) == 3:
        syms[f[2]] = int(f[0], 16)


def inside(name, kind):
    a = syms.get(name)
    return a is not None and syms["nes_core_%s_begin" % kind] <= a < syms["nes_core_%s_end" % kind]


ok = inside("RAM", "bss") and inside("PPURAM", "bss") and inside("ChrBuf", "bss") \
    and not inside("NesPalette", "bss") and not inside("prevframe", "bss")
sys.exit(0 if ok else 1)
