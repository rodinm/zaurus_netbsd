#!/bin/sh
# Sharp launcher executes a copy in /tmp. Restore normal boot before the trial.
cf=/mnt/cf
loader=/tmp/zboot-w19
cp "$cf/zboot.bak" "$loader" && chmod 755 "$loader" || exit 1
if mv -f "$cf/zboot.bak" "$cf/zboot"; then
    # Save the ROM reading separately. This is a boot sample only.
    if [ -r /proc/apm ] && [ -d "$cf/logs" ]; then
        cat /proc/apm >> "$cf/logs/sharp19.log"
    fi
    sync
    if [ -s "$cf/netbsd.w19" ]; then
        # awaitkey consumes x, kgets reads the boot commands. Fallback on error.
        exec "$loader" <<'BOOT'
xboot path:/mnt/cf/netbsd.w19
boot hd0a:netbsd
quit
BOOT
    fi
fi
exec "$loader" </dev/null
