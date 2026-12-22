#!/bin/sh
# Retry from the Sharp desktop with the installed L1 CF loader.
set -eu
PATH=/sbin:/bin:/usr/sbin:/usr/bin
export PATH
cf=/mnt/cf
test "$(id -u)" = 0
test -s "$cf/linux.l1"
test ! -f "$cf/W21.OFF"
grep -q linux.l1 "$cf/zboot"
cp "$cf/zboot" "$cf/zbsdmod.o" /tmp/
cd /tmp
chmod 755 zboot
grep -q zbsdmod /proc/modules || insmod -f ./zbsdmod.o
echo L1 > "$cf/l1.go"
sync
echo "Linux L1 CF AUTO. Keep CF inserted."
exec ./zboot </dev/null
