#!/bin/sh
# Invoked from /tmp by Sharp S07netbsd or the manual go.sh launcher.
cf=/mnt/cf
loader=/tmp/zboot-w27
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if [ -f "$cf/W21.OFF" ] || [ ! -s "$cf/netbsd.w21" ]; then
    exec "$loader" </dev/null
fi
if [ -f "$cf/w27.go" ]; then
    [ -s "$cf/netbsd.w27" ] || exit 1
    mv -f "$cf/w27.go" "$cf/w27.ran" && sync || exit 1
    exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w27
quit
BOOT
fi
if [ -f "$cf/w24.once" ] && [ -s "$cf/netbsd.w24" ] && [ ! -f "$cf/logs/w24.log" ]; then
    mv -f "$cf/w24.once" "$cf/w24.used" && sync || exit 1
    exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w24
quit
BOOT
fi
exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w21
boot hd0a:netbsd
quit
BOOT
