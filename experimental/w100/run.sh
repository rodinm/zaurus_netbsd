#!/bin/sh
# Invoked explicitly from the PDA terminal. FAT is mounted noexec.
set -eu
case "${1-probe}" in
    probe|cpu|2d|ram) mode=${1-probe} ;;
    *) echo 'Usage: sh /exchange/tools/w100.sh [probe|cpu|2d|ram]' >&2; exit 2 ;;
esac
log=$(mktemp /exchange/logs/w100-XXXXXX)
bin=$(mktemp /tmp/w100-XXXXXX)
trap 'rm -f "$bin"' EXIT
cp /exchange/tools/w100bench "$bin"
chmod 700 "$bin"
echo "Log: $log"
{ date; uname -a; echo "w100bench --$mode"; } >"$log"
sync
rc=0
"$bin" "--$mode" >>"$log" 2>&1 || rc=$?
echo "exit=$rc" >>"$log"
sync
cat "$log"
exit "$rc"
