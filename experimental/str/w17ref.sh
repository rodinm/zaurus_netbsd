#!/bin/sh
# Run from the original Sharp ROM with the card mounted, on battery.
set -eu
out=/mnt/cf/logs/sharp17.log
sample() {
    read -r driver bios flags ac state bits pct rest < /proc/apm || return 1
    case "$ac" in 0x00|0) ;; *) echo "AC present or unknown" >&2; return 1;; esac
    case "$pct" in *%) value=${pct%?};; *) return 1;; esac
    case "$value" in ''|*[!0-9]*) echo "No battery estimate" >&2; return 1;; esac
    [ "$value" -le 100 ] || return 1
    echo "$(date +%s) $1 $value" >> "$out" || return 1
    sync
}
sample before
echo 'Suspend using Sharp. Wake after 40 min by external clock, then press Enter.'
read -r answer
sample after
echo "$out"
