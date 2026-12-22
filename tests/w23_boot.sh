#!/bin/sh
set -eu
work=$(mktemp -d "$PWD/build/w23-boot.XXXXXXXX")
trap 'rm -f "$work"/zboot "$work"/zboot.bak "$work"/loader "$work"/netbsd.w2[13] "$work"/w23.* "$work"/W21.OFF "$work"/logs/w23.log; rmdir "$work/logs" "$work"' EXIT
sed -e "s|/mnt/cf|$work|g" -e "s|/tmp/zboot-w23|$work/loader|" -e 's/^    sync$/    :/' experimental/str/zboot-w23.sh >"$work/zboot"
cd "$work"
mkdir logs
printf '#!/bin/sh\ncat\n' >zboot.bak
echo day >w23.plan
touch w23.once
echo kernel >netbsd.w21
boot() { test "$(sh zboot | head -1)" = "xboot path:$work/netbsd.w$1"; }
boot 21
echo kernel >netbsd.w23
touch W21.OFF
test -z "$(sh zboot)"
rm W21.OFF
boot 23
test -f w23.retry && test -f w23.start && test ! -f w23.once
mv w23.start w23.used
boot 21
echo 'W23 day' >logs/w23.log
boot 23
test -f w23.start && test ! -f w23.retry
boot 21
