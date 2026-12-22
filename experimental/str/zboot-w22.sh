#!/bin/sh
# For CF cards already using W21. Consume the opt-in before the kernel runs.
cf=/mnt/cf
loader=/tmp/zboot-w22
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if [ -f "$cf/W21.OFF" ] || [ ! -s "$cf/netbsd.w21" ]; then
    exec "$loader" </dev/null
fi
if [ -s "$cf/netbsd.w22" ] && [ -f "$cf/w22.once" ] &&
    mv -f "$cf/w22.once" "$cf/w22.used"; then
    sync
    exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w22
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
