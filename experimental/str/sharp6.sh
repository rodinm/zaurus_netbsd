#!/bin/sh
# Manual Sharp Linux reference. No boot changes or RTC writes.
PATH=/sbin:/usr/sbin:/bin:/usr/bin:/usr/local/bin
export PATH
umask 077
# Carry the original card path across the exec into RAM.
case "$0" in
    /mnt/card/*|/usr/mnt.rom/card/*) cf=/mnt/card ;;
    *) cf=/mnt/cf ;;
esac
proc=/proc
# Run from RAM, with no script descriptor or working directory on the CF.
if [ "${1-}" != --ram ]; then
    work=/tmp/sharp6.$$
    mkdir "$work" || exit 1
    cp "$0" "$work/run" || exit 1
    cd /tmp || exit 1
    exec /bin/sh "$work/run" --ram "$cf"
fi
cd /tmp || exit 1
case "${2-}" in
    /mnt/cf|/mnt/card) cf=$2 ;;
    *) exit 1 ;;
esac
work=${0%/*}
[ "$work" = "/tmp/sharp6.$$" ] || exit 1
log=$work/result
die() { echo "$*" >&2; exit 1; }
now() {
    stamp=$(date +%s) || return 1
    case "$stamp" in ''|*[!0-9]*) return 1;; esac
}
sample() {
    now || return 1
    raw=$(cat "$proc/apm") || return 1
    echo "$stamp $1 apm=$raw" >> "$log" || return 1
    read driver bios flags ac state bits pct rest <<APM
$raw
APM
    for key in voltage temperature; do
        path="$proc/driver/battery/sharpsl_main_battery_$key"
        if [ -r "$path" ]; then
            echo "$stamp $1 $key=$(cat "$path")" >> "$log" || return 1
        fi
    done
    case "$ac" in 0x00|0) ;; *) return 1;; esac
    case "$pct" in *%) value=${pct%?};; *) return 1;; esac
    case "$value" in ''|*[!0-9]*) return 1;; esac
    [ "$value" -le 100 ]
}
# The C860 mounts the card at /usr/mnt.rom/cf and symlinks /mnt/cf.
# Resolve in a subshell so cwd stays in RAM across suspend.
mounted() {
    # Older Sharp shells may lack the -P option.
    physical=$(cd -P "$cf" 2>/dev/null && pwd -P 2>/dev/null) ||
        physical=/usr/mnt.rom/${cf##*/}
    while read dev mount fs opts; do
        if [ "$mount" = "$cf" ] || [ "$mount" = "$physical" ]; then return 0; fi
    done < "$proc/mounts"
    return 1
}
save() {
    mounted && [ -f "$out" ] || return 1
    cat "$log" >> "$out" || return 1
    sync
    : > "$log"
}
mounted || { cat "$proc/mounts" >&2; die "Card mount not found at $cf."; }
[ -d "$cf/logs" ] || die "Missing directory: $cf/logs"
now || die "Need date +%s."
out="$cf/logs/sharp6-$stamp-$$.log"
( set -C; : > "$out" ) || die "Cannot create $out"
echo "Sharp Linux 6h reference. Set a PHONE timer for 6 hours."
echo "Unplug AC. Keep card inserted. Wake with Power, then wait for DONE."
echo "Log: $out"
echo "Sharp6 target=21600 kernel=$(uname -r)" > "$log" || exit 1
sample before || { save; die "Need battery power and valid /proc/apm."; }
before=$value
[ "$before" -ge 90 ] || { save; die "Charge to at least 90% first."; }
echo "Start at $before%. Suspending in 10s. Ctrl-C to cancel."
sleep 10
sample entry || { save; die "Power changed."; }
before=$value
[ "$before" -ge 90 ] || { save; die "Charge to at least 90% first."; }
save || die "Cannot save baseline. No suspend."
echo "If still awake in 5s, press Power once to sleep."
now || die "Clock unavailable."
start=$stamp
prev=$start
rc=missing
if command -v apm >/dev/null 2>&1; then
    apm -s >> "$log" 2>&1
    rc=$?
fi
# apm may return before the platform suspends. Wait only for a clock gap.
i=0
gap=0
while [ "$i" -lt 120 ]; do
    now || break
    gap=$((stamp-prev))
    [ "$gap" -ge 10 ] && break
    prev=$stamp
    sleep 1
    i=$((i+1))
done
elapsed=$((stamp-start))
echo "elapsed_s=$elapsed clock_gap_s=$gap apm_rc=$rc" >> "$log"
valid=yes
sample wake || valid=no
sleep 5
sample settled || valid=no
status=WINDOW_OK
if [ "$gap" -lt 10 ]; then status=NO_CLOCK_GAP
elif [ "$elapsed" -lt 21300 ]; then status=EARLY
elif [ "$elapsed" -gt 21900 ]; then status=LATE
fi
if [ "$valid" = yes ]; then
    summary="$status elapsed_s=$elapsed pct=$before->$value drop_pp=$((before-value))"
else
    summary="INVALID_POWER elapsed_s=$elapsed timing=$status"
fi
echo "SUMMARY $summary" >> "$log"
i=0
while ! mounted || [ ! -f "$out" ]; do
    [ "$i" -lt 30 ] || die "Card unavailable. Results in $log"
    sleep 1
    i=$((i+1))
done
save || die "Write failed. Results in $log"
rm -f "$work/run" "$log"
rmdir "$work"
echo "DONE $summary"
echo "$out"
