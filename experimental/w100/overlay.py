"""Generate the combined driver in the private STR build tree."""
from pathlib import Path
import sys

base, out = map(Path, sys.argv[1:])
def replace(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Expected one occurrence of {old!r}")
    return text.replace(old, new)

driver = (base / "dev/w100.c").read_text()
driver = replace(driver, "int\nw100_ioctl(", '#include "str_driver.h"\n#include "flip.h"\n#define WB_SLEEP_DRIVER\n#include "sleep_pages.h"\n\nint\nw100_ioctl(')
driver = replace(driver, "case W100IO_QVGA:", """case W100IO_FLIP:
        if (!l || kauth_cred_geteuid(l->l_cred)!=0) return EPERM;
        return wb_flip_ioctl(sc, *(uint32_t *)data);
    case W100IO_RECT:
        if (!l || kauth_cred_geteuid(l->l_cred)!=0) return EPERM;
        return str_rect_ioctl(sc, data);
    case W100IO_BENCH:
        if (!l || kauth_cred_geteuid(l->l_cred)!=0) return EPERM;
        return str_display_ioctl(sc, data, true);
    case W100IO_QVGA:""")
driver = replace(driver, "return w100_set_qvga(sc, *(int *)data);",
                 "return str_display_ioctl(sc, data, false);")
driver = replace(driver, "if (offset < 0 || (offset >= scr->rinfo.ri_stride", """CTASSERT(WB_SECOND + WB_PITCH * WB_LINES * 2 <= W100_EXTMEM_SIZE);
    if (offset >= WB_SECOND && offset < WB_SECOND + WB_PITCH * WB_LINES * 2)
        return arm_btop(W100_EXTMEM_ADDRESS + offset) | ARM_MMAP_WRITECOMBINE;
    if (offset < 0 || (offset >= scr->rinfo.ri_stride""")
(out / "str_w100.c").write_text(driver)
files = out / "conf/files.zaurus"
files.write_text(replace(files.read_text(), "arch/zaurus/dev/w100.c",
                         "arch/zaurus/str_w100.c"))
with (out / "str.c").open() as f:
    source=f.read()
(out / "str.c").write_text("#define STR_W100_PAGES 1\n"+source)
with (out / "str.c").open("a") as f:
    f.write('\n#include "str_gate.h"\n')
conf = out / "conf/ZAURUS_C860_STR"
conf.with_name(conf.name + "_W100").write_text(
    replace(conf.read_text(), '"ZAURUS_C860_STR"', '"ZAURUS_C860_STR_W100"'))
