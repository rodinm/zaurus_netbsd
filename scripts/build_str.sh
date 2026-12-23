#!/usr/bin/env bash
# Separate config overlay and objects. Never install into rootfs or the CF image.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
src=${STR_SRC:-$root/src}
out=$root/build/str
case ${WLAB:-} in
    29|30) RAM28=yes ;;
    "") ;;
    *) exit 2 ;;
esac
if [[ ${W30_CF:-} == yes ]]; then
    [[ -z ${WLAB:-} && -z ${RAM25:-} && -z ${RAM28:-} ]] || exit 2
    RAM24=yes
    lab=30
    if [[ ${W31:-} == yes ]]; then lab=31; fi
    if [[ ${W32:-} == yes ]]; then
        [[ $1 == C860_W100 ]] || exit 2
        lab=32
    fi
fi
if [[ ${RAM28:-} == yes ]]; then RAM27=yes; fi
if [[ ${RAM27:-} == yes ]]; then RAM26=yes; fi
if [[ ${RAM26:-} == yes ]]; then RAM25=yes; fi
if [[ ${RAM25:-} == yes ]]; then RAM24=yes; fi
if [[ ${1:-} == C860_W100 || ${RAM24:-} == yes ]]; then
    [[ $# == 1 ]] || exit 2
    out=$(mktemp -d /private/tmp/str-w100.XXXXXXXX)
    trap 'rm -rf "$out"' EXIT
fi
tools=$root/build/tools/bin
sys=$out/sys
mkdir -p "$sys/arch/zaurus/conf"
root_flush() {
    # Root CF must be flushed or explicitly lack a write cache.
    sed -i '' 's/error \&\& error != ENODEV/error \&\& (error != ENODEV || (sc->sc_params.atap_cmd_set1 \& WDC_CMD1_CACHE))/' "$sys/dev/ata/wd.c"
    grep -q 'error != ENODEV || (sc->sc_params.atap_cmd_set1' "$sys/dev/ata/wd.c"
}
overlay() {
    local path
    for path in "$src/sys/$1"*; do
        case ${path##*/} in str.c|str_cpu.S|str_zapm.c) continue ;; esac
        [[ -e "$sys/$1${path##*/}" ]] || ln -s "$path" "$sys/$1"
    done
}
test -f "$src/sys/arch/zaurus/conf/files.zaurus"
if [[ ${1:-} == C860_W100 ]]; then
    python3 experimental/str/cf_overlay.py "$src/sys/dev" "$sys/dev"
    if [[ ${RAM25:-} == yes ]]; then
        # Only the private SD kernel. The boot CF must never become a disk
        # or consume dk0 before the user removes it.
        wdc="$sys/dev/pcmcia/wdc_pcmcia.c"
        test -f "$wdc" && test ! -L "$wdc"
        sed -i '' '/^wdc_pcmcia_match(device_t parent, cfdata_t match, void \*aux)$/{
n
a\
        if (device_is_a(parent, "pcmcia")) return 0;
}' "$wdc"
        grep -q 'if (device_is_a(parent, "pcmcia")) return 0;' "$wdc"
    fi
fi
overlay ""
overlay arch/
overlay arch/zaurus/
for f in "$src"/sys/arch/zaurus/conf/*; do
    [[ ! -f $f ]] || cp "$f" "$sys/arch/zaurus/conf/"
done
for dir in common external crypto; do
    [[ -e "$out/$dir" ]] || ln -s "$src/$dir" "$out/$dir"
done
cp config/ZAURUS_{C860,QEMU} "$sys/arch/zaurus/conf/"
cp experimental/str/ZAURUS_* "$sys/arch/zaurus/conf/"
cp experimental/str/str*.[cS] "$sys/arch/zaurus/"
# A fresh W100 overlay cannot rely on a previous STR build's patched dev/.
# Materialize a private driver for both kernels, never edit the source tree.
z="$sys/arch/zaurus"
power="$src/sys/arch/zaurus/dev/zapm.c"
if grep -Fq 'ZAURUS_ISC860 ? high : !high' "$power"; then
    cp "$power" "$z/str_power.c.new"
else
    patch -s -F 0 -o "$z/str_power.c.new" "$power" < patches/kernel-zaurus-c860-zapm-ac.patch
fi
grep -Fq 'ZAURUS_ISC860 ? high : !high' "$z/str_power.c.new"
grep -Fq 'sc->sc_temp < 0' "$z/str_power.c.new"
mv "$z/str_power.c.new" "$z/str_power.c"
sed -i '' 's@<zaurus/dev/zapm.c>@"str_power.c"@' "$z/str_zapm.c"
grep -Fq '#include "str_power.c"' "$z/str_zapm.c"
python3 tests/c860_ac.py "$z/str_power.c"
patch -s -o "$sys/arch/zaurus/str_zkbd.c.new" "$src/sys/arch/zaurus/dev/zkbd.c" < experimental/str/zkbd.patch
mv "$sys/arch/zaurus/str_zkbd.c.new" "$sys/arch/zaurus/str_zkbd.c"
patch -s -F 0 -o "$z/str_wm8731.c.new" "$src/sys/arch/zaurus/dev/wm8731_zaudio.c" < experimental/str/wm8731.patch
mv "$z/str_wm8731.c.new" "$z/str_wm8731.c"
sed 's@arch/zaurus/dev/wm8731_zaudio.c@arch/zaurus/str_wm8731.c@;s@arch/zaurus/dev/zkbd.c@arch/zaurus/str_zkbd.c@;s@arch/zaurus/dev/zapm.c@arch/zaurus/str_zapm.c@' "$src/sys/arch/zaurus/conf/files.zaurus" > "$sys/arch/zaurus/conf/files.zaurus"
cat >> "$sys/arch/zaurus/conf/files.zaurus" <<'END'

file arch/zaurus/str.c
file arch/zaurus/str_cpu.S
END
if (( $# == 0 )); then set -- QEMU C860; fi
for machine in "$@"; do
    case $machine in
        QEMU|C860) ;;
        C860_W100)
            machine=C860
            cp experimental/w100/*.h "$sys/arch/zaurus/"
            python3 experimental/w100/overlay.py "$src/sys/arch/zaurus" "$sys/arch/zaurus"
            ;;
        *) exit 2 ;;
    esac
    name=ZAURUS_${machine}_STR
    if [[ $1 == C860_W100 ]]; then name=${name}_W100; fi
    if [[ ${W21:-} == yes ]]; then
        # Freeze the fallback at 12163a0, including in source archives without Git.
        [[ $1 == C860_W100 && -z ${RAM24:-} && -z ${W33:-} ]] || exit 2
        for f in str.c cf_resume.h sleep_probe.h; do
            patch -s -F 0 -o "$z/$f.w21" "$z/$f" < "experimental/w21/$f.patch"
            mv "$z/$f.w21" "$z/$f"
        done
        cp "$z/conf/$name" "$z/conf/${name}_W21"
        name=${name}_W21
        printf 'no ident\nident "%s"\n' "$name" >> "$z/conf/$name"
    elif [[ ${W33:-} == yes ]]; then
        [[ $1 == C860_W100 && -z ${RAM24:-} ]] || exit 2
        patch -s -F 0 -o "$z/w33_zkbdmap.h" "$src/sys/arch/zaurus/dev/zkbdmap.h" < experimental/str/w33-zkbdmap.h.patch
        patch -s -F 0 -o "$z/w33_zkbd.c" "$z/str_zkbd.c" < experimental/str/w33-zkbd.c.patch
        mv "$z/w33_zkbd.c" "$z/str_zkbd.c"
        cp "$z/conf/$name" "$z/conf/${name}_W33"
        name=${name}_W33
        printf 'no ident\nident "RETTYX_W33-1.0.1"\n' >> "$z/conf/$name"
        printf '#define WLAB 33\n#define W33 1\n#define W30_CF 1\n' > "$z/str.new"
        cat "$z/str.c" >> "$z/str.new"
        mv "$z/str.new" "$z/str.c"
        echo '#include "reset_engine.h"' >> "$z/str_driver.h"
        # Keep SD hotplug, but do not energize the empty socket at attach.
        sed 's/sc->sc_power_pin, GPIO_OUT|GPIO_SET/sc->sc_power_pin, GPIO_OUT|(pxa2x0_gpio_get_bit(sc->sc_detect_pin) ? GPIO_CLR : GPIO_SET)/' \
            "$src/sys/arch/zaurus/dev/zmci.c" > "$z/w33_zmci.c"
        grep -q 'GPIO_CLR : GPIO_SET' "$z/w33_zmci.c"
        sed -i '' 's@arch/zaurus/dev/zmci.c@arch/zaurus/w33_zmci.c@' "$z/conf/files.zaurus"
        root_flush
    elif [[ ${RAM24:-} == yes ]]; then
        [[ $1 == C860_W100 || $1 == QEMU ]] || exit 2
        cp "$sys/arch/zaurus/conf/$name" "$sys/arch/zaurus/conf/${name}_RAM24"
        name=${name}_RAM24
        if [[ ${lab:-} == 32 ]]; then
            printf 'no ident\nident "RETTYX_W24"\n' >> "$z/conf/$name"
            root_flush
        else
            cat experimental/w24/ram.conf >> "$sys/arch/zaurus/conf/$name"
        fi
        if [[ $1 == QEMU ]]; then echo "no makeoptions COPY_SYMTAB" >> "$sys/arch/zaurus/conf/$name"; fi
        if [[ ${W30_CF:-} == yes ]]; then
            mv "$z/conf/$name" "$z/conf/${name%24}${lab}CF"
            name=${name%24}${lab}CF
            if [[ $lab == 32 ]]; then
                mv "$z/conf/$name" "$z/conf/${name%RAM32CF}W32"
                name=${name%RAM32CF}W32
            fi
            sed -i '' "s/RETTYX_W24/RETTYX_W${lab}CF/" "$z/conf/$name"
            if [[ $1 == C860_W100 ]]; then
                cp experimental/w29/plan.h "$z/w28_plan.h"
                printf '#define WLAB %s\n#define RAM28 1\n#define W30_CF 1\n' "$lab" > "$z/str.new"
                cat "$z/str.c" >> "$z/str.new"
                mv "$z/str.new" "$z/str.c"
                echo '#include "reset_engine.h"' >> "$z/str_driver.h"
                sed '/sc->sc_power_pin, GPIO_OUT|GPIO_SET/c\
        pxa2x0_gpio_set_function(sc->sc_power_pin, GPIO_OUT|GPIO_CLR);\
        pxa2x0_gpio_clear_bit(sc->sc_power_pin);\
        return;
' "$src/sys/arch/zaurus/dev/zmci.c" > "$z/w30_zmci.c"
                grep -q 'sc->sc_power_pin, GPIO_OUT|GPIO_CLR' "$z/w30_zmci.c"
                sed -i '' 's@arch/zaurus/dev/zmci.c@arch/zaurus/w30_zmci.c@' "$z/conf/files.zaurus"
            fi
        elif [[ ${RAM25:-} == yes ]]; then
            mv "$sys/arch/zaurus/conf/$name" "$sys/arch/zaurus/conf/${name%24}25"
            name=${name%24}25
            sed -i '' 's/RETTYX_W24/RETTYX_W25/' "$sys/arch/zaurus/conf/$name"
            # Use PIO for the small diagnostic log on both targets.
            # Keep SD I/O independent of DMA state after STR.
            sed 's/sc_caps = PMC_CAPS_4BIT/sc_caps = PMC_CAPS_NO_DMA/' \
                "$src/sys/arch/zaurus/dev/zmci.c" > "$z/w25_zmci.c"
            grep -q 'sc_caps = PMC_CAPS_NO_DMA' "$z/w25_zmci.c"
            if [[ $1 == QEMU ]]; then
                # Spitz wires QEMU's active-high inserted signal directly to
                # GPIO9. Only the simulator needs the opposite polarity.
                sed -i '' 's/if (!pxa2x0_gpio_get_bit(sc->sc_detect_pin))/if (pxa2x0_gpio_get_bit(sc->sc_detect_pin))/' "$z/w25_zmci.c"
            fi
            sed -i '' 's@arch/zaurus/dev/zmci.c@arch/zaurus/w25_zmci.c@' "$z/conf/files.zaurus"
            echo 'options DKWEDGE_METHOD_MBR' >> "$sys/arch/zaurus/conf/$name"
            sed -i '' '1i\
#define RAM25 1
' "$z/str.c"
            if [[ ${RAM26:-} == yes ]]; then
                mv "$sys/arch/zaurus/conf/$name" "$sys/arch/zaurus/conf/${name%25}26"
                name=${name%25}26
                sed -i '' 's/RETTYX_W25/RETTYX_W26/' "$sys/arch/zaurus/conf/$name"
                if [[ ${RAM27:-} == yes ]]; then
                    mv "$z/conf/$name" "$z/conf/${name%26}27"
                    name=${name%26}27
                    sed -i '' 's/RETTYX_W26/RETTYX_W27/' "$z/conf/$name"
                    if [[ $1 == C860_W100 ]]; then
                        cp experimental/w26/control.h "$z/w26_control.h"
                        sed -i '' '1i\
#define RAM26 1\
#define RAM27 1
' "$z/str.c"
                        # Keep detect available, never attach a bus or power a card.
                        sed -i '' '/sc->sc_power_pin, GPIO_OUT|GPIO_SET/c\
        pxa2x0_gpio_set_function(sc->sc_power_pin, GPIO_OUT|GPIO_CLR);\
        pxa2x0_gpio_clear_bit(sc->sc_power_pin);\
        return;
' "$z/w25_zmci.c"
                        grep -q 'sc->sc_power_pin, GPIO_OUT|GPIO_CLR' "$z/w25_zmci.c"
                    fi
                    if [[ ${RAM28:-} == yes ]]; then
                        mv "$z/conf/$name" "$z/conf/${name%27}28"
                        name=${name%27}28
                        sed -i '' 's/RETTYX_W27/RETTYX_W28/' "$z/conf/$name"
                        if [[ $1 == C860_W100 ]]; then
                            cp experimental/w28/plan.h "$z/w28_plan.h"
                            sed -i '' '1i\
#define RAM28 1
' "$z/str.c"
                        fi
                        if [[ -n ${WLAB:-} ]]; then
                            mv "$z/conf/$name" "$z/conf/${name%28}$WLAB"
                            name=${name%28}$WLAB
                            sed -i '' "s/RETTYX_W28/RETTYX_W$WLAB/" "$z/conf/$name"
                            if [[ $1 == C860_W100 ]]; then
                                cp experimental/w29/plan.h "$z/w28_plan.h"
                                echo "#define WLAB $WLAB" > "$z/str.new"
                                cat "$z/str.c" >> "$z/str.new"
                                mv "$z/str.new" "$z/str.c"
                                echo '#include "reset_engine.h"' >> "$z/str_driver.h"
                            fi
                        fi
                    fi
                elif [[ $1 == C860_W100 ]]; then
                    cp experimental/w26/control.h "$z/w26_control.h"
                    sed -i '' '1i\
#define RAM26 1
' "$z/str.c"
                    sed -i '' '/^static int pxamci_match/i\
static volatile int w26_hidden;
 /if (!pxa2x0_gpio_get_bit(sc->sc_detect_pin))/i\
        if (w26_hidden) return 0;
' "$z/w25_zmci.c"
                    grep -q 'if (w26_hidden)' "$z/w25_zmci.c"
                    cat experimental/w26/mmc.h >> "$z/w25_zmci.c"
                fi
            fi
        elif [[ $1 == C860_W100 ]]; then
            cp experimental/w24/plan.h "$z/w24plan.h"
            sed -i '' '1i\
#define RAM24 1
' "$z/str.c"
        fi
    fi
    obj=$out/$name
    mkdir -p "$obj"
    "$tools/nbconfig" -s "$sys" -b "$obj" "$sys/arch/zaurus/conf/$name"
    (cd "$obj" && "$tools/nbmake-zaurus" -j "${JOBS:-6}" MAKEOBJDIR=. depend &&
        "$tools/nbmake-zaurus" -j "${JOBS:-6}" MAKEOBJDIR=. netbsd)
    if [[ $machine == C860 ]]; then
        limit=$(sed -n 's|^static u_int bsdimage\[\([0-9]*\)/sizeof(u_int)\];.*|\1|p' "$src/sys/arch/zaurus/stand/zbsdmod/zbsdmod.c")
        test "$(wc -c < "$obj/netbsd")" -lt "$limit"
    fi
    mkdir -p "$root/build/str"
    cp "$obj/netbsd" "$root/build/str/netbsd-$name"
done
