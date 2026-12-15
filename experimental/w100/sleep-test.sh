#!/bin/sh
# One foreground session, with an explicit choice before the first write.
set -eu
case "$(sysctl -n kern.version)" in
    *ZAURUS_C860_STR_W100*) ;;
    *) echo 'Combined W100 + STR kernel required'; exit 1 ;;
esac
echo 'W100 test, 10s suspend, W100 retest. May freeze.'
echo 'Disconnect AC. Keep lid open. Y + Enter to run, Enter to skip.'
IFS= read -r answer
case "$answer" in y|Y) ;; *) exit 0 ;; esac
log=$(mktemp /exchange/logs/str-w100-XXXXXX)
echo "Report: $log"
finish() {
    rc=$?
    echo "exit=$rc" >>"$log"
    sync
    tail -12 "$log"
    if [ "$rc" -ne 0 ]; then
        echo "Sleep block: $(sysctl -n hw.str.blocked)"
        sysctl hw.str.power || :
    fi
    echo "Test exit=$rc. Desktop in 30s."
    sleep 30
}
trap finish EXIT
run_test() {
    echo "$1" | tee -a "$log"
    /bin/sh /exchange/tools/w100.sh 2d >>"$log" 2>&1
}
before=$(sysctl -n hw.str.cycles)
run_test 'Before sleep'
sysctl -w hw.str.interval=10 >>"$log"
sysctl hw.str.power >>"$log" 2>&1 || :
echo 'Requesting 10s sleep...'
sync
if ! sysctl -w hw.str.request=3 >>"$log" 2>&1; then
    sysctl hw.str >>"$log"
    exit 1
fi
sysctl hw.str >>"$log"
test "$(sysctl -n hw.str.cycles)" -eq "$((before+1))"
test "$(sysctl -n hw.str.resumed)" = 1
run_test 'After wake'
echo 'PASS W100 + STR + W100' >>"$log"
