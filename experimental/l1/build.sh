#!/bin/bash
set -eu
cd "$(dirname "$0")"
export ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf-
export LAB=${LAB:-l1}
case "$LAB" in
    l1) flags= ;;
    l2) flags=-DL2 ;;
    *) exit 2 ;;
esac
cc=${CROSS_COMPILE}gcc
"$cc" -marm -march=armv5te -mfloat-abi=soft -ffreestanding -nostdlib -static -Os -fno-stack-protector -Wall -Werror -Wl,--build-id=none -s $flags init.c -o init
cd linux-6.1.128
if [ ! -f .l1-configured ]; then
    bash ../configure.sh
    sed -i 's/ sharpsl_pm.o corgi_pm.o//;s/ sharpsl_pm.o spitz_pm.o//' arch/arm/mach-pxa/Makefile
    sed -i '/^static void pxa25x_cpu_pm_enter/i#include "l1.h"' arch/arm/mach-pxa/pxa25x.c
    sed -i 's/cpu_suspend(PWRMODE_SLEEP, pxa25x_finish_suspend);/l1_sleep();/' arch/arm/mach-pxa/pxa25x.c
    grep -q 'l1_sleep();' arch/arm/mach-pxa/pxa25x.c
    touch .l1-configured
fi
# BL_CONT is line 7 of the C860 SCOOP, not a PXA global GPIO number.
sed -i 's/GPIO_LOOKUP("gpio-pxa", CORGI_GPIO_BACKLIGHT_CONT,/GPIO_LOOKUP("sharp-scoop", 7,/' arch/arm/mach-pxa/corgi.c
grep -q 'GPIO_LOOKUP("sharp-scoop", 7,' arch/arm/mach-pxa/corgi.c
scripts/config --set-str LOCALVERSION "-rettyx-${LAB}cf"
make olddefconfig
if [[ $LAB == l2 ]]; then
    cp ../l2_plan.h arch/arm/mach-pxa/
    echo '#define L2 1' > arch/arm/mach-pxa/l1.h
    cat ../l1.h >> arch/arm/mach-pxa/l1.h
else
    cp ../l1.h arch/arm/mach-pxa/
fi
make -j4 zImage
cd ..
${CROSS_COMPILE}as -march=armv5te entry.S -o entry.o
${CROSS_COMPILE}ld -T entry.ld -e 0xa1000000 -z max-page-size=4096 -s entry.o -o linux.$LAB
${CROSS_COMPILE}readelf -l linux.$LAB
test "$(wc -c <linux.$LAB)" -lt 5242880
