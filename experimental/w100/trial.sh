#!/bin/sh
echo 'W100 offscreen fill and copy test (CPU then 2D)'
echo 'May freeze. Use a backed-up card. Keep lid open.'
echo 'Type Y then Enter to run, or Enter alone to skip.'
IFS= read -r reply || exit 0
case "$reply" in y|Y) ;; *) exit 0 ;; esac
echo 'Testing... Please wait.'
/bin/sh /exchange/tools/w100.sh 2d
rc=$?
echo "Test exit=$rc. Photo now. Desktop in 25 seconds."
sleep 25
exit "$rc"
