#!/bin/sh
# Sharp launcher executes a copy in /tmp. Restore normal boot before the trial.
cf=/mnt/cf
loader=/tmp/zboot-w16
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if mv -f "$cf/zboot.bak" "$cf/zboot"; then
    sync
    if [ -s "$cf/netbsd.w16" ]; then
        # awaitkey consumes x, kgets reads the boot commands. Fallback on error.
        exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w16
boot hd0a:netbsd
quit
BOOT
    fi
fi
exec "$loader" </dev/null
