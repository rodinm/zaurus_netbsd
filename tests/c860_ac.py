"""Host replay of SL-C860 power readings against the patched driver and STR."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
driver = (root / "build/str/sys/arch/zaurus/dev/zapm.c")
if not driver.exists():
    driver = root / "src/sys/arch/zaurus/dev/zapm.c"
if __name__ == "__main__" and len(sys.argv) == 2:
    driver = Path(sys.argv[1])
elif (root / "build/str/sys/arch/zaurus/str_power.c").is_file():
    driver = root / "build/str/sys/arch/zaurus/str_power.c"
zapm = driver.read_text()
probe = (root / "experimental/str/str_zapm.c").read_text()
sleep = (root / "experimental/str/str.c").read_text()


def function(src, name):
    start = src.index("static int\n" + name + "(")
    return src[start:src.index("\n}", start)+2] + "\n"


code = """
#include <assert.h>
#define APM_AC_ON 1
#define APM_AC_OFF 0
#define ZAPM_CHG_OFF 0
#define aprint_normal_dev(...) ((void)0)
#define delay(x) ((void)0)
#define pxa2x0_gpio_set_bit(x) ((void)0)
#define pxa2x0_gpio_clear_bit(x) ((void)0)
#define BATT_THM 1
#define JK_VAD 2
#define max1111_adc_value_avg(ch,n) ((ch)==1 ? temp : adc)
static int ZAURUS_ISC860 = 1, temp = 125, adc, pin, lock = 1;
struct zapm_softc { int sc_temp, sc_acin, sc_chg, battery_life; };
#define pxa2x0_gpio_get_bit(x) ((void)sc, pin)
#define zapm_get_battery_compartment_state(sc) lock
"""
code += zapm[zapm.index("#define\tC860_CHARGE_ON_TEMP"):zapm.index("static int\nzapm_c860_charge_ok(")]
code += function(zapm, "zapm_get_ac_state")
code += function(zapm, "zapm_c860_charge_ok")
code += function(probe, "power_reason")
code += """
#define GPIO(x) ((x) ? outputs : inputs)
#define GPIO_GPLR0 0
#define GPIO_GPLR1 1
#define OST(x) watchdog
#include <stdint.h>
static int last(unsigned inputs, unsigned outputs, unsigned status, int watchdog) {
    int blocked = 0;
"""
code += sleep[sleep.index("    uint32_t levels ="):sleep.index("    if (blocked) return EBUSY;")]
code += """
    return blocked;
}
int main(void) {
    struct zapm_softc s = {.battery_life=68};
    for (pin=0; pin<=1; pin++) {
        assert(zapm_get_ac_state(&s)==pin);
        ZAURUS_ISC860=0;
        assert(zapm_get_ac_state(&s)==!pin);
        ZAURUS_ISC860=1;
        for (adc=-1; adc<=255; adc++) {
            int valid = adc>=52 && adc<=155;
            assert(zapm_c860_charge_ok(&s)==(pin && valid));
            assert(power_reason(&s,pin,adc,1)==(pin && valid ? 3 : !pin && !adc ? 0 : 2));
            assert(power_reason(&s,pin,adc,0)==2);
        }
    }
    /* W2 regression: GPIO1 and JK_VAD both zero on battery. */
    pin=0; adc=0;
    assert(power_reason(&s,zapm_get_ac_state(&s),adc,1)==0);
    pin=1; adc=130; temp=225;
    assert(!zapm_c860_charge_ok(&s));
    temp=125; lock=0;
    assert(!zapm_c860_charge_ok(&s));
    assert(power_reason(&s,0,0,1)==4);
    lock=1; s.sc_chg=-1;
    assert(power_reason(&s,0,0,1)==5);
    s.sc_chg=0; s.battery_life=39;
    assert(power_reason(&s,0,0,1)==6);
    assert(!last(0x800,0,0,0));
    assert(last(0x802,0,0,0)==3 && last(0,0,0,0)==4);
    assert(last(0x800,64,0,0)==5 && last(0x800,1024,0,0)==5);
    assert(last(0x800,0,4,0)==7 && last(0x800,0,0,1)==8);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "replay"
    subprocess.run(["cc", "-Wall", "-Werror", "-x", "c", "-", "-o", exe],
                   input=code, text=True, check=True)
    subprocess.run([exe], check=True)
print("C860 AC replay passed")
