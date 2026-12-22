#!/bin/sh
# Consume the one-shot on Sharp Linux, before entering the RAM kernel.
cf=/mnt/cf
loader=/tmp/zboot-w24
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if [ -f "$cf/W21.OFF" ] || [ ! -s "$cf/netbsd.w21" ]; then
    exec "$loader" </dev/null
fi
if [ -s "$cf/netbsd.w24" ] && [ -f "$cf/w24.once" ] &&
    [ ! -e "$cf/logs/w24.log" ] && mv -f "$cf/w24.once" "$cf/w24.used" && sync; then
    exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w24
boot path:/mnt/cf/netbsd.w21
boot hd0a:netbsd
quit
BOOT
fi
exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w21
boot hd0a:netbsd
quit
BOOT
