#!/bin/sh
# Run from a Sharp Linux root terminal. No permanent install or CF required.
PATH=/sbin:/usr/sbin:/bin:/usr/bin:/usr/local/bin
export PATH
set -e
sd=/mnt/card/data/w25
if [ ! -s "$sd/netbsd.w25" ]; then
    echo "Mount the SD at /mnt/card first."
    exit 1
fi
if [ -f /mnt/cf/zboot ]; then
    echo "Start Sharp Linux without the CF."
    exit 1
fi
if [ "$(id -u)" != 0 ]; then
    echo "Run su first."
    exit 1
fi
umask 077
work=/tmp/w25.$$
mkdir "$work"
cp "$sd/zboot" "$sd/zbsdmod.o" "$work/"
cd "$work"
chmod 700 zboot
if ! grep -q '^zbsdmod ' /proc/modules; then
    insmod -f ./zbsdmod.o
fi
echo "reTTYx W25. Unplug AC. Keep lid open. Leave SD inserted."
sync
exec ./zboot <<'BOOT'
xboot path:/mnt/card/data/w25/netbsd.w25
quit
BOOT
