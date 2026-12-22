#!/bin/sh
set -eu
work=$(mktemp -d "$PWD/build/w22-boot.XXXXXXXX")
trap 'rm -f "$work"/zboot "$work"/zboot.bak "$work"/loader "$work"/netbsd.w2[12] "$work"/w22.once "$work"/w22.used "$work"/W21.OFF; rmdir "$work"' EXIT
sed -e "s|/mnt/cf|$work|g" -e "s|/tmp/zboot-w22|$work/loader|" experimental/str/zboot-w22.sh >"$work/zboot"
cd "$work"
printf '#!/bin/sh\ncat\n' >zboot.bak
touch w22.once
test -z "$(sh zboot)"
echo kernel >netbsd.w21
test "$(sh zboot | head -1)" = "xboot path:$work/netbsd.w21"
echo kernel >netbsd.w22
touch W21.OFF
test -z "$(sh zboot)"
rm W21.OFF
test "$(sh zboot | head -1)" = "xboot path:$work/netbsd.w22"
test -f w22.used && test ! -f w22.once
test "$(sh zboot | head -1)" = "xboot path:$work/netbsd.w21"
