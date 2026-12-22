#!/bin/sh
# Confirm the first boot from pda_home. An unconfirmed attempt selects W21.
cf=/mnt/cf
loader=/tmp/zboot-w33
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if [ -f "$cf/W21.OFF" ] || [ ! -s "$cf/netbsd.w21" ]; then
    exec "$loader" </dev/null
fi
if [ ! -f "$cf/W33.OFF" ] && [ -s "$cf/netbsd.w33" ]; then
    run=no
    if [ -f "$cf/w33.ok" ]; then
        if [ -f "$cf/w33.new" ]; then rm -f "$cf/w33.new" && sync; fi
        run=yes
    elif [ -f "$cf/w33.go" ]; then
        mv -f "$cf/w33.go" "$cf/w33.try" && sync && run=yes
    elif [ -f "$cf/w33.try" ] && [ -f "$cf/w33.new" ]; then
        # A fresh public card may reboot after resize_root, before X can
        # acknowledge the first attempt. Allow exactly one extra cold boot.
        mv -f "$cf/w33.new" "$cf/w33.try" && sync && run=yes
    fi
    if [ "$run" = yes ]; then
        exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w33
boot path:/mnt/cf/netbsd.w21
boot hd0a:netbsd
quit
BOOT
    fi
fi
exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w21
boot hd0a:netbsd
quit
BOOT
