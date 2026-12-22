#!/bin/sh
# Manual retry from the stock Sharp Linux shell.
set -e
PATH=/sbin:/usr/sbin:/bin:/usr/bin:/usr/local/bin
export PATH
cf=/mnt/cf
[ "$(id -u)" = 0 ] || { echo "Run su first."; exit 1; }
[ -s "$cf/netbsd.w33" ] && [ ! -f "$cf/W21.OFF" ] && [ ! -f "$cf/W33.OFF" ] || exit 1
cp "$cf/zboot" "$cf/zbsdmod.o" /tmp/
cd /tmp
chmod 755 zboot
grep -q zbsdmod /proc/modules || insmod -f ./zbsdmod.o
if [ ! -f "$cf/w33.ok" ]; then
    echo W33 > "$cf/w33.go"
    sync
fi
exec ./zboot </dev/null
