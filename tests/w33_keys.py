"""Exercise the actual W33 jog handler with synthetic scans on the build host."""
from pathlib import Path
import os
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
dev = Path(os.environ.get("STR_SRC", root/"src"))/"sys/arch/zaurus/dev"
with tempfile.TemporaryDirectory() as work:
    def apply(source, patch, output):
        dest = Path(work)/output
        subprocess.run(["patch", "-s", "-F", "0", "-o", dest, source],
                       stdin=(root/"experimental/str"/patch).open("rb"), check=True)
        return dest

    kbd = apply(dev/"zkbd.c", "zkbd.patch", "str.c")
    src = apply(kbd, "w33-zkbd.c.patch", "w33.c").read_text()
    mapping = apply(dev/"zkbdmap.h", "w33-zkbdmap.h.patch", "map.h").read_text()
    assert '#include "w33_zkbdmap.h"' in src
    for name, code in [(15,"0x1c"), (23,"0x01"), (31,"0xd0"), (39,"0xc8"),
                       (54,"0xcb"), (61,"0xc8"), (62,"0xd0"), (70,"0xcd")]:
        line = mapping.split("xt_keymap_c860[]")[1].split(f"KC({name}), */")[1]
        assert line.strip().startswith(code)
    constants = src[src.index("#define ZKBD_C860_KEY_POWER"):src.index("static struct zkbd_softc *zkbd_sc;")]
    fn = src.split("static int\nzkbd_hotkey(")[1].split("\n}")[0]
    code = """
#include <stddef.h>
#include <assert.h>
typedef enum { PMFE_AUDIO_VOLUME_DOWN=1, PMFE_AUDIO_VOLUME_UP,
    PMFE_DISPLAY_BRIGHTNESS_DOWN, PMFE_DISPLAY_BRIGHTNESS_UP } pmf_generic_event_t;
struct zkbd_softc {
    int sc_okeystate[96],sc_keystate[96],sc_hotheld[96],sc_position;
};
static int last, count;
#define pmf_event_inject(dev, event) (count++, last=(event))
#define zkbd_power_key(sc, down) assert(0)
#define __arraycount(a) (sizeof(a)/sizeof((a)[0]))
""" + constants + "static int\nzkbd_hotkey(" + fn + """
}
int main(void) {
    for (int fn=0;fn<2;fn++) for (int up=0;up<2;up++) {
        struct zkbd_softc k={0};
        int key=up?39:31;
        k.sc_keystate[93]=fn;
        count=0;
        assert(zkbd_hotkey(&k,key,1));
        assert(last==1+up+fn*2);
        k.sc_keystate[93]=!fn;
        k.sc_position=ZKBD_POS_TABLET;
        assert(zkbd_hotkey(&k,key,1));
        assert(zkbd_hotkey(&k,key,0));
        assert(!k.sc_hotheld[key] && !k.sc_okeystate[key]);
        assert(!zkbd_hotkey(&k,key,1));
        k.sc_okeystate[key]=1;
        k.sc_position=ZKBD_POS_OPEN;
        assert(!zkbd_hotkey(&k,key,1));
        assert(!zkbd_hotkey(&k,key,0));
        assert(count==1);
    }
}
"""
    exe = Path(work)/"test"
    subprocess.run(["cc","-std=c99","-x","c","-","-o",exe],input=code,text=True,check=True)
    subprocess.run([exe],check=True)
print("PASS W33 volume, Fn brightness, tablet arrows, held transitions and XT keys")
