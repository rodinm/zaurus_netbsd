#!/bin/sh
# Only one retry, and only with a checkpoint. Normal boot remains W21.
cf=/mnt/cf
loader=/tmp/zboot-w23
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if [ -f "$cf/W21.OFF" ] || [ ! -s "$cf/netbsd.w21" ]; then
    exec "$loader" </dev/null
fi
run=no
if [ -s "$cf/netbsd.w23" ] && [ -s "$cf/w23.plan" ]; then
    if [ -f "$cf/w23.once" ] && [ ! -e "$cf/logs/w23.log" ]; then
        mv -f "$cf/w23.once" "$cf/w23.retry" && run=yes
    elif [ -f "$cf/w23.retry" ] && [ -s "$cf/logs/w23.log" ]; then
        mv -f "$cf/w23.retry" "$cf/w23.last" && run=yes
    fi
fi
if [ "$run" = yes ] && echo batch > "$cf/w23.start"; then
    sync
    exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w23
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
