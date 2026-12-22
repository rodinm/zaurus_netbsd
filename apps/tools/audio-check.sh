#!/bin/sh
# Read-only device diagnostics. Keep the first snapshot even if a driver stalls.
set -eu
dir=/exchange/logs
test -d "$dir" || { echo "No /exchange/logs on the CF card" >&2; exit 1; }
out=$(mktemp "$dir/audio-XXXXXX")
echo "Audio log $out"
probe() {
    echo "== $*"
    timeout -k 1 4 "$@" || echo "exit=$?"
}
{
    date
    uname -v
    probe sysctl hw.str
    dmesg | grep -Ei 'audio|wm8731|i2s|dma|iic|str:' | tail -50 || :
    ps -ax -o pid,state,wchan,comm | grep -Ei 'audio|pda_player|pda_media|doom|nes|fallout' || :
    probe mixerctl -a
    probe audioctl -a
    sleep 2
    probe audioctl -a
} 2>&1 | tee "$out"
