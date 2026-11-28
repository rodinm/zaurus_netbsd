#!/bin/sh
# bench.sh - speed measurements on the Zaurus, results in logs/ on the card.
# Run in the desktop terminal:
#   sh /exchange/tools/bench.sh record [game]   play a minute (Q quits); the pad of
#                                               every frame is recorded
#   sh /exchange/tools/bench.sh run             replays the recording in every drawing
#                                               mode, one profiled run, Doom timedemo
# game: part of the ROM name (default Darkwing). Nothing to press during "run".
LOGS=/exchange/logs
REC=$LOGS/bench.rec
OUT=$LOGS/bench.txt
NES=/games/nes/nes
export DISPLAY=${DISPLAY:-:0} SDL_VIDEODRIVER=x11

rom_of() {
	ls /games/roms/*.nes | grep -i -- "$1" | head -1
}

case "$1" in
record)
	rom=$(rom_of "${2:-Darkwing}")
	[ -n "$rom" ] || { echo "no game matching ${2:-Darkwing}"; exit 1; }
	echo "$rom" > $REC.rom
	mixerctl -w outputs.speaker=200 >/dev/null 2>&1
	NES_RECORD=$REC $NES "$rom" 2>&1 | grep '^nes: [0-9]' | sed "s|^|record (${rom##*/}): |" | tee -a $OUT
	sync
	echo "recorded $(wc -c < $REC) frames; now: sh /exchange/tools/bench.sh run"
	;;
run)
	[ -s $REC ] || { echo "record first: sh /exchange/tools/bench.sh record"; exit 1; }
	rom=$(cat $REC.rom)
	{
		date
		uname -v
		echo "== NES replay of ${rom##*/} ($(wc -c < $REC) frames)"
		for v in "2" "2i" "2 wide" "2i wide" "2s"; do
			set -- $v
			NES_REPLAY=$REC NES_SCALE=$1 NES_WIDE=$([ "$2" = wide ] && echo 1 || echo 0) \
			    $NES "$rom" 2>&1 | grep '^nes: [0-9]' | sed "s|^|$v: |"
		done
		NES_REPLAY=$REC NES_PROFILE=$LOGS/nes.prof $NES "$rom" 2>&1 | grep -e '^nes: [0-9]' -e profile | sed "s|^|profiled 2i: |"
		echo "== Doom timedemo demo1"
		mkdir -p /tmp/bench-doom
		for v in "DOOM_SCALE=2i" "DOOM_SCALE=2" "DOOM_SCALE=full" "DOOM_NOSOUND=1" "DOOM_DIRECTFB=0"; do
			(cd /tmp/bench-doom && env $v /games/doom/doomgeneric -iwad /games/doom/doom1.wad \
			    -timedemo demo1 2>&1 | grep -e '^doom:' -e timed | sed "s|^|$v: |")
		done
	} 2>&1 | tee $OUT.new
	cat $OUT.new >> $OUT
	rm -f $OUT.new
	sync
	echo "saved to $OUT"
	;;
*)
	echo "usage: sh /exchange/tools/bench.sh record [game] | run"
	exit 2
	;;
esac
