#!/bin/sh
# The Sharp launcher runs a copy in /tmp. Keep the original zboot on FAT.
# W21.OFF or a missing kernel selects the standard hd0a:netbsd loader.
cf=/mnt/cf
loader=/tmp/zboot-w21
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if [ ! -f "$cf/W21.OFF" ] && [ -s "$cf/netbsd.w21" ]; then
    exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w21
boot hd0a:netbsd
quit
BOOT
fi
exec "$loader" </dev/null
