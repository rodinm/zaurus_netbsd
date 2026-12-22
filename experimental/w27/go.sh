#!/bin/sh
# For an already running Sharp desktop. Do not rely on a cold boot.
set -e
PATH=/sbin:/usr/sbin:/bin:/usr/bin:/usr/local/bin
export PATH
cf=/mnt/cf
[ "$(id -u)" = 0 ] || { echo "Run su first."; exit 1; }
[ -s "$cf/netbsd.w27" ] && [ ! -f "$cf/W21.OFF" ] || exit 1
cp "$cf/zboot" "$cf/zbsdmod.o" /tmp/
cd /tmp
chmod 755 zboot
grep -q zbsdmod /proc/modules || insmod -f ./zbsdmod.o
echo W27 > "$cf/w27.go"
sync
echo "Keep CF inserted until W27 says REMOVE CF NOW."
exec ./zboot </dev/null
