#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
IMG_DIR="${ROOT_DIR}/images"
DOWNLOAD_DIR="${ROOT_DIR}/downloads"
# Target: 2GB CompactFlash (CF) Card (~1900 MB safe margin)
IMG_SIZE_MB="${1:-1800}"	# MiB; smaller than any "2 GB" CF card, grown on first boot

# Two builds of the same system (PROFILE=home|public):
#   home    (make image)  the owner's card: games from gamedata/ (NES ROMs, Fallout
#           data, doom1.wad), Moscow time; build/rootfs -> images/zaurus_cf.img
#   public  (make public) for publishing: nothing from gamedata/, Freedoom for Doom,
#           UTC; a rootfs of its own made from scratch each time, so nothing of the
#           home build gets in: build/public/rootfs -> images/zaurus_cf_public.img
PROFILE="${PROFILE:-home}"
case "${PROFILE}" in
home)
    OUT_DIR="${ROOT_DIR}/build"
    IMG_PATH="${IMG_DIR}/zaurus_cf.img"
    GAMEDATA="${ROOT_DIR}/gamedata"
    TIMEZONE=Europe/Moscow
    ;;
public)
    OUT_DIR="${ROOT_DIR}/build/public"
    IMG_PATH="${IMG_DIR}/zaurus_cf_public.img"
    GAMEDATA=""
    TIMEZONE=UTC
    rm -rf "${OUT_DIR}"
    ;;
*)  echo "Error: PROFILE=${PROFILE}: home or public"; exit 1 ;;
esac
ROOTFS_DIR="${OUT_DIR}/rootfs"
export ROOTFS_DIR      # the build_*.sh scripts install there

mkdir -p "${IMG_DIR}" "${ROOTFS_DIR}"
echo "=== Build: ${PROFILE} (${ROOTFS_DIR} -> ${IMG_PATH}) ==="

echo "=== Target: 2GB CompactFlash (CF) Card ==="
echo "Image Size: ${IMG_SIZE_MB} MB"
echo "Root Device: /dev/wd0a (CF card on PCMCIA/IDE bus)"

# Unpack sets into ROOTFS_DIR
echo "Checking and extracting binary sets into ${ROOTFS_DIR}..."
ESSENTIAL_NAMES=(
    "base"
    "etc"
    "modules"
    "xbase"
    "xetc"
    "xfont"
    "xserver"
)

for name in "${ESSENTIAL_NAMES[@]}"; do
    MARKER="${OUT_DIR}/.extracted_${name}"	# outside rootfs: not part of the image
    if [ -f "${MARKER}" ]; then
        continue
    fi

    SET_PATH=""
    if [ -f "${DOWNLOAD_DIR}/sets/${name}.tgz" ]; then
        SET_PATH="${DOWNLOAD_DIR}/sets/${name}.tgz"
    elif [ -f "${DOWNLOAD_DIR}/sets/${name}.tar.xz" ]; then
        SET_PATH="${DOWNLOAD_DIR}/sets/${name}.tar.xz"
    fi

    if [ -n "${SET_PATH}" ]; then
        echo "Unpacking $(basename "${SET_PATH}")..."
        tar -xpf "${SET_PATH}" -C "${ROOTFS_DIR}"
        touch "${MARKER}"
    else
        echo "Warning: set ${name} not found, skipping."
    fi
done

# Sets keep their file modes (e.g. r--r--r-- config files); we edit many of them below.
chmod -R u+rwX "${ROOTFS_DIR}" 2>/dev/null || true

# Clean up duplicate files, unused fonts, docs, and non-essential handheld assets
echo "Optimizing userland size and pruning non-essential handheld assets..."
find "${ROOTFS_DIR}" -name ".DS_Store" -delete 2>/dev/null || true

# 1. Unused fonts (Keep only misc bitmap fonts for 640x480 CTWM and xterm)
rm -rf "${ROOTFS_DIR}/usr/X11R7/lib/X11/fonts/75dpi" \
       "${ROOTFS_DIR}/usr/X11R7/lib/X11/fonts/100dpi" \
       "${ROOTFS_DIR}/usr/X11R7/lib/X11/fonts/TTF" \
       "${ROOTFS_DIR}/usr/X11R7/lib/X11/fonts/Type1" 2>/dev/null || true

# 2. Kernel modules (GENERIC kernel is monolithic, modules in /stand are unused)
rm -rf "${ROOTFS_DIR}/stand" 2>/dev/null || true

# 3. Manual pages and header files (not needed at runtime on PDA)
rm -rf "${ROOTFS_DIR}/usr/share/man" \
       "${ROOTFS_DIR}/usr/X11R7/man" \
       "${ROOTFS_DIR}/usr/include" \
       "${ROOTFS_DIR}/usr/X11R7/include" \
       "${ROOTFS_DIR}/usr/share/doc" \
       "${ROOTFS_DIR}/usr/share/examples" \
       "${ROOTFS_DIR}/usr/share/atf" 2>/dev/null || true

# 4. Large hardware ID databases (pci.ids, usb.ids - Zaurus has no PCI)
rm -f "${ROOTFS_DIR}/usr/share/misc/pci.ids" \
      "${ROOTFS_DIR}/usr/share/misc/usb.ids" 2>/dev/null || true

# 5. Unused locales (keep essential English and Russian UTF-8)
if [ -d "${ROOTFS_DIR}/usr/share/locale" ]; then
    find "${ROOTFS_DIR}/usr/share/locale" -mindepth 1 -maxdepth 1 \
        ! -name "C" ! -name "POSIX" ! -name "en_US*" ! -name "ru_RU*" -exec rm -rf {} + 2>/dev/null || true
fi

# 6. Strip binaries of unneeded symbols
if [ -x "${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip" ]; then
    echo "Stripping ARM userland binaries..."
    STRIP_TOOL="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"
    for sdir in bin sbin usr/bin usr/sbin usr/X11R7/bin; do
        if [ -d "${ROOTFS_DIR}/${sdir}" ]; then
            find "${ROOTFS_DIR}/${sdir}" -type f -perm +111 -exec "${STRIP_TOOL}" --strip-unneeded {} + 2>/dev/null || true
        fi
    done
fi

# 1. Configure /etc/rc.conf for ultra-fast offline PDA boot
echo "Configuring /etc/rc.conf..."
cat << 'EOF' > "${ROOTFS_DIR}/etc/rc.conf"
# Load NetBSD default rc settings
if [ -r /etc/defaults/rc.conf ]; then
    . /etc/defaults/rc.conf
fi

rc_configured=YES
hostname="zaurus-c860"
# First boot on a real card: grow the NetBSD MBR partition, disklabel and root
# FFS to the end of the card, then reboot (no-op when the image fills the disk).
resize_disklabel=YES
resize_root=YES
resize_root_flags="-p"
resize_root_postcmd="/sbin/reboot -n"

# Offline PDA: disable all network daemons and avoid DNS/timeout delays
auto_ifconfig=NO
net_interfaces=""
ip6mode="host"
ifconfig_wait_dad_flags=""
dhcpcd=NO
sshd=NO
inetd=NO
ntpd=NO
wpa_supplicant=NO
postfix=NO
syslogd=YES		# /var/log/messages, copied to the FAT log at shutdown
newsyslog=NO
cron=NO
fccache=NO
xdm=NO
clear_tmp=NO

# Fast boot: bypass slow scans, entropy wait, virecover, motd, and modules
fastboot=YES
fsck_flags="-p -y"
entropy=NO
virecover=NO
update_motd=NO
modules=NO
savecore=NO
quota=NO
accounting=NO
makemandb=NO
sysdb=NO
random_seed=NO
rndctl=NO
wscons=YES		# creates the LCD screens (ttyE0) the X server needs
rc_boottime=YES		# boot timing: time since boot after every rc.d script (rc.log)
EOF

# powerd: the power key held for a second (SL-C860, zkbd) powers off through
# /etc/powerd/scripts/power_button. Its own file, so an update (inbox/update)
# can bring it without replacing rc.conf.
mkdir -p "${ROOTFS_DIR}/etc/rc.conf.d"
install -m 755 "${ROOT_DIR}/apps/tools/power_button" "${ROOTFS_DIR}/etc/powerd/scripts/power_button"
echo 'powerd=YES' > "${ROOTFS_DIR}/etc/rc.conf.d/powerd"

# Boot timing (rc_boottime): /etc/rc runs /usr/libexec/boottime (apps/boottime)
# after every rc.d script, so rc.log (logs/<boot>/rc.txt) shows where the time goes.
python3 -I - "${ROOTFS_DIR}/etc/rc" << 'PYEOF'
import sys
path = sys.argv[1]
s = open(path).read()
if "_rc_boottime" not in s:
    for old, new in [
        ('\tprint_rc_metadata "start:$(date)"\n',
         '\tprint_rc_metadata "start:$(date)"\n\t_rc_boottime=:\n'
         '\tcase "${rc_boottime}" in [Yy][Ee][Ss]) _rc_boottime=/usr/libexec/boottime ;; esac\n'
         '\t$_rc_boottime rc start\n'),
        ('\t\tprint_rc_metadata "cmd-status:$_rc_elem:$?"\n',
         '\t\tprint_rc_metadata "cmd-status:$_rc_elem:$?"\n\t\t$_rc_boottime "${_rc_elem##*/}"\n'),
        ('\tprint_rc_metadata "end:$(date)"\n',
         '\t$_rc_boottime rc end\n\tprint_rc_metadata "end:$(date)"\n'),
    ]:
        assert s.count(old) == 1, old
        s = s.replace(old, new)
    open(path, "w").write(s)
PYEOF

# Ensure hostname resolves locally without DNS
cat << 'EOF' > "${ROOTFS_DIR}/etc/hosts"
127.0.0.1		localhost localhost. zaurus-c860
::1			localhost localhost. zaurus-c860
EOF

# 2. Configure /etc/fstab for CompactFlash (wd0) with WAPBL journaling and tmpfs in RAM
echo "Configuring /etc/fstab for CF (/dev/wd0a)..."
cat << 'EOF' > "${ROOTFS_DIR}/etc/fstab"
# no "log" on purpose: resize_root cannot grow a logging (WAPBL) file system;
# /etc/rc.d/zaurus_firstboot adds it once root has its final size
/dev/wd0a   /         ffs    rw,noatime,nodevmtime      0 0
/swap       none      swap   sw                         0 0
# FAT partition "ZAURUS" (logs, inbox); mounted by /etc/rc.d/exchange so a
# damaged FAT never blocks the boot
/dev/wd0e   /exchange msdos  rw,noauto,-l,-m=644,-M=755 0 0
tmpfs       /tmp      tmpfs  rw,-m=1777,-s=16M          0 0
EOF

# 3. Create required directories and enable fastboot
mkdir -p "${ROOTFS_DIR}/kern" "${ROOTFS_DIR}/proc" "${ROOTFS_DIR}/tmp" "${ROOTFS_DIR}/exchange"
touch "${ROOTFS_DIR}/fastboot"

# 3. Configure X11 (Rotate CW for 640x480 landscape display)
echo "Configuring /etc/X11/xorg.conf (Landscape 640x480)..."
cat << 'EOF' > "${ROOTFS_DIR}/etc/X11/xorg.conf"
# Zaurus SL-C860 / C3x00 Xorg configuration (640x480 Landscape CW)

Section "ServerLayout"
	Identifier	"wsfb"
	Screen	0	"Screen0" 0 0
	InputDevice	"TouchScreen0" "CorePointer"
	InputDevice	"Keyboard0" "CoreKeyboard"
EndSection

# Only the fonts in use (fonts/pda, see below); misc/ has them all
Section "Files"
	FontPath	"/usr/X11R7/lib/X11/fonts/pda/"
EndSection

Section "ServerFlags"
	Option		"AutoAddDevices" "false"
	Option		"UseDefaultFontPath" "false"	# only the FontPath above exists
EndSection

# Faster start (11 s on the SL-C860): no GLX (it loads the 12 MB Mesa driver)
# and none of the extensions our programs do not use (~50 ms each there, which
# was mostly reading protocol.txt, now left out: see below). Kept:
# SHAPE, MIT-SHM, XInput, XTEST, XKEYBOARD, SYNC, XFIXES, RENDER, RANDR, DAMAGE,
# DPMS and MIT-SCREEN-SAVER (pda_idle); DGA, VidMode, DRI, DRI2, DRI3 and
# Present cannot be switched off in this X server.
Section "Module"
	Disable		"glx"
EndSection

Section "Extensions"
	Option		"Composite"	"Disable"
	Option		"DOUBLE-BUFFER"	"Disable"
	Option		"RECORD"	"Disable"
	Option		"SECURITY"	"Disable"
	Option		"X-Resource"	"Disable"
	Option		"XFree86-Bigfont" "Disable"
	Option		"XVideo"	"Disable"
EndSection

Section "InputDevice"
	Identifier	"Keyboard0"
	Driver		"kbd"
	Option		"XkbRules"	"xorg"
	Option		"XkbModel"	"pc105"
	Option		"XkbLayout"	"us"
EndSection

Section "InputDevice"
	Identifier	"TouchScreen0"
	Driver		"ws"
	Option		"Device"	"/dev/wsmouse"
	Option		"ZAxisMapping"	"4 5"
	Option		"MinX"		"0"
	Option		"MaxX"		"479"
	Option		"MinY"		"0"
	Option		"MaxY"		"639"
	Option		"Rotate"	"CW"
EndSection

Section "Device"
	Identifier	"Wsdisplay0"
	Driver		"wsfb"
	Option		"device"	"/dev/ttyE0"
	Option		"Rotate"	"CW"
EndSection

Section "Monitor"
	Identifier	"Monitor"
	VendorName	"Sharp"
	ModelName	"Zaurus"
EndSection

Section "Screen"
	Identifier	"Screen0"
	Device		"Wsdisplay0"
	Monitor		"Monitor"
	DefaultDepth	16

	SubSection "Display"
		Depth	16
	EndSubSection
EndSection
EOF

# SL-C860: the ATI W100 (w100lcd) rotates the panel in hardware and exposes a
# 640x480 landscape framebuffer, so X must not rotate it again. (The PXA LCD in
# QEMU/C3000 exposes the 480x640 portrait panel, hence "Rotate" "CW" above.)
# The touchscreen reports portrait coordinates on both, so its section is the same.
awk '/^Section "Device"/ { dev = 1 } /^EndSection/ { dev = 0 }
     !(dev && /Option[[:space:]]+"Rotate"/)' \
    "${ROOTFS_DIR}/etc/X11/xorg.conf" > "${ROOTFS_DIR}/etc/X11/xorg.conf.c860"

# A private module path keeps the stock driver available for recovery.
bash "${ROOT_DIR}/scripts/build_w100_x11.sh" "${ROOTFS_DIR}/etc/X11/xorg.conf.c860"
install -d "${ROOTFS_DIR}/usr/libexec/rettyx-x11/drivers"
install -m 755 "${ROOT_DIR}/build/w100/wsfb_drv.so" "${ROOTFS_DIR}/usr/libexec/rettyx-x11/drivers/"
install -m 644 "${ROOT_DIR}/build/w100/x11/xorg.conf.w100" "${ROOTFS_DIR}/etc/X11/"

# Site-specific boot actions for Zaurus PDA
cat << 'EOF' > "${ROOTFS_DIR}/etc/rc.local"
echo -n 'Starting local daemons:'
# CF card power saving: standby after 2 minutes without access (ignored by
# cards that do not support it). Not "setstandby", which puts the card to
# sleep at once: waking it cost the next boot step 2.2 s on the SL-C860.
# Set once the desktop is up, so the boot reads the card at full speed.
( sleep 90; atactl wd0 setidle 120 ) >/dev/null 2>&1 &
# rc.d/network and rc.d/syslogd are skipped (scripts/lib/trim_rcd.py): the
# loopback is set up here, and the system log starts once the desktop is up
# (1.5 s of the boot on the SL-C860); the kernel keeps its messages till then.
ifconfig lo0 inet 127.0.0.1 up
# Sound at 44.1 kHz instead of 48: the games and the player give 22.05 or
# 44.1 kHz, which then needs no resampling in the kernel (in software on the
# PXA255). Before anything plays: pdagui starts after this script.
audiocfg set 0 p slinear_le 16 2 44100 >/dev/null 2>&1 &
( sleep 25; [ -f /var/run/syslogd.pid ] || /usr/sbin/syslogd -s ) >/dev/null 2>&1 &
# SD cards: devpubd runs /libexec/devpubd-hooks/50-sdcard when one comes or
# goes (mounted on /sd), also for one inserted before the boot
( sleep 20; /sbin/devpubd ) >/dev/null 2>&1 &
echo ' cf-idle lo0 audio syslogd devpubd.'
EOF

# An SD card (ld0, the SL-C860's slot) on /sd while it is in, FAT as cards
# come. The kernel takes no partitions from a card's MBR (no
# DKWEDGE_METHOD_MBR, which would also wedge the CF with the root): the first
# FAT partition becomes a wedge (dkctl), a card without an MBR is used whole
# (d). The stock hooks are set aside: /dev is made with the image, and they
# ran for every device devpubd lists at its start (MAKEDEV for each).
mkdir -p "${ROOTFS_DIR}/sd" "${ROOTFS_DIR}/libexec/devpubd-hooks.off"
for hook in 01-makedev 02-wedgenames; do
    [ -f "${ROOTFS_DIR}/libexec/devpubd-hooks/${hook}" ] &&
        mv "${ROOTFS_DIR}/libexec/devpubd-hooks/${hook}" "${ROOTFS_DIR}/libexec/devpubd-hooks.off/"
done
cat << 'EOF' > "${ROOTFS_DIR}/libexec/devpubd-hooks/50-sdcard"
#!/bin/sh
# reTTYx: an SD card on /sd while it is in (scripts/02_create_image.sh)
event="$1"
shift
for dev in "$@"; do
	case "${dev}" in
	ld[0-9]*) ;;
	*) continue ;;
	esac
	case "${event}" in
	device-attach)
		node=
		eval "$(fdisk -S ${dev} 2>/dev/null | grep '^PART[0-3]')"
		for i in 0 1 2 3; do
			eval "id=\${PART${i}ID:-0} start=\${PART${i}START:-0} size=\${PART${i}SIZE:-0}"
			case "${id}" in
			1|4|6|11|12|14)		# FAT12, FAT16, FAT32 (CHS and LBA)
				dkctl ${dev} addwedge sd-${dev}-${i} ${start} ${size} msdos >/dev/null 2>&1
				node=$(dkctl ${dev} listwedges 2>/dev/null |
				    awk -F: "/sd-${dev}-${i}/ { print \$1 }")
				break
				;;
			esac
		done
		mkdir -p /sd
		mount_msdos /dev/${node:-${dev}d} /sd 2>/dev/null &&
		    logger -t sdcard "/dev/${node:-${dev}d} on /sd"
		;;
	device-detach)
		umount -f /sd 2>/dev/null && logger -t sdcard "/sd unmounted"
		;;
	esac
done
EOF
chmod 755 "${ROOTFS_DIR}/libexec/devpubd-hooks/50-sdcard"

# Host name (rc.d/network, which set it, is skipped)
grep -q '^kern.hostname=' "${ROOTFS_DIR}/etc/sysctl.conf" ||
    echo 'kern.hostname=zaurus-c860' >> "${ROOTFS_DIR}/etc/sysctl.conf"

# Power saving settings for /usr/bin/pda_idle (seconds; 0 disables a stage)
cat << 'EOF' > "${ROOTFS_DIR}/etc/pda_idle.conf"
# /etc/pda_idle.conf — power saving on the Zaurus desktop (see docs/POWER.md).
# In seconds, 0 disables a timer. Only C860 STR with hw.str.button supports sleep.
sleep_after         = 300
lid_sleep           = 3
# Battery caps for enabled dim/off timers: 0 normal, 1 Eco 15/60 s, 2 Max 10/30 s.
battery_eco         = 1
dim_after           = 30
dim_brightness      = 1
backlight_off_after = 120
poweroff_after      = 900
warn_before         = 30
# no power-off while this program runs (music player)
keepalive           = pda_player
EOF


# wscons screens: just screen 0 on the LCD, used by the X server. In QEMU the
# console is on the serial port, so screen 0 must be created here; on the C860
# it already exists as the console and wsconscfg only warns. Extra virtual
# terminals (screens 1-4) cost memory and are not used on the PDA.
sed -i '' -e 's/^#screen[[:space:]]*0[[:space:]]/screen	0	/' \
          -e 's/^screen[[:space:]]*[1-9]/#&/' "${ROOTFS_DIR}/etc/wscons.conf"

# Autologin as root on master console (constty), through /usr/libexec/pdalogin
sed -i '' -e 's/:ce:ck:np:\(al=root:\)\{0,1\}\(lo=[^:]*:\)\{0,1\}im=/:ce:ck:np:al=root:lo=\/usr\/libexec\/pdalogin:im=/' "${ROOTFS_DIR}/etc/gettytab"
grep -q 'al=root:lo=/usr/libexec/pdalogin:' "${ROOTFS_DIR}/etc/gettytab" || { echo "Error: gettytab autologin not set"; exit 1; }
# SL-C860 (console on the LCD): the console login is the desktop, started
# straight away. login(1) loads PAM and, through pam_afslog, Kerberos and
# libcrypto: 8 s of the boot there. Elsewhere (serial console in QEMU) the
# usual login(1).
cat << 'EOF' > "${ROOTFS_DIR}/usr/libexec/pdalogin"
#!/bin/sh
# getty's login program (gettytab "lo") for the console autologin of root
[ -e /var/run/zaurus_w100 ] || exec /usr/bin/login "$@"
/usr/libexec/boottime login >> /var/run/boottime.txt	# boot timing
cd /root
export HOME=/root USER=root LOGNAME=root SHELL=/bin/sh
exec /usr/libexec/pdagui > /var/log/pdagui.log 2>&1
EOF
chmod 755 "${ROOTFS_DIR}/usr/libexec/pdalogin"
# No S/Key or AFS tokens here: their PAM modules only slowed every login and su
sed -i '' -e '/pam_skey\.so/d' -e '/pam_afslog\.so/d' "${ROOTFS_DIR}/etc/pam.d/system"
sed -i '' -e 's/tty00.*on/tty00	"\/usr\/libexec\/getty default"	vt100	off/' "${ROOTFS_DIR}/etc/ttys" 2>/dev/null || true

# Dynamic linker configuration
cat << 'EOF' > "${ROOTFS_DIR}/etc/ld.so.conf"
/usr/X11R7/lib
/usr/pkg/lib
/usr/lib
/lib
EOF

# No motd or "Last login" on the console login that starts the desktop
: > "${ROOTFS_DIR}/root/.hushlogin"

# Shell helper aliases and GUI autostart in /root/.profile
cat << 'EOF' > "${ROOTFS_DIR}/root/.profile"
export PATH="/usr/X11R7/bin:/sbin:/usr/sbin:/bin:/usr/bin:/usr/pkg/sbin:/usr/pkg/bin:/usr/games:/usr/local/sbin:/usr/local/bin"
export LD_LIBRARY_PATH="/usr/X11R7/lib:/usr/lib:/lib"
export BLOCKSIZE=1k
export ENV=/root/.shrc
umask 022

# SDL outside X: SDL 1.2 draws straight into the LCD framebuffer (wscons). The
# PXA LCD (QEMU/C3000) is a 480x640 portrait panel, so SDL rotates; the W100 of
# the SL-C860 rotates in hardware, so no rotation there. Inside X, .xinitrc
# selects the x11 driver (SDL 1.2 would otherwise try wscons first and break X).
export SDL_WSCONSDEV=/dev/ttyE0
if [ -e /var/run/zaurus_w100 ]; then	# SL-C860 (/etc/rc.d/exchange at boot)
    unset SDL_VIDEO_WSCONS_ROTATION
else
    export SDL_VIDEO_WSCONS_ROTATION=CW
fi

alias poweroff="/usr/bin/pda_home --poweroff"	# runs rc stop scripts (logs to the FAT)
alias reboot="reboot"
# PDA desktop: with the console on the LCD (SL-C860) the console autologin
# starts it (/usr/libexec/pdalogin); with a serial console (QEMU) /etc/rc.d/pdagui.
EOF

# First boot: once resize_disklabel/resize_root have grown root to the whole card
# (or there was nothing to grow), turn on the WAPBL journal for /.
cat << 'EOF' > "${ROOTFS_DIR}/etc/rc.d/zaurus_firstboot"
#!/bin/sh
#
# PROVIDE: zaurus_firstboot
# REQUIRE: root
# BEFORE: nonlocalswap

$_rc_subr_loaded . /etc/rc.subr

name="zaurus_firstboot"
rcvar=$name
start_cmd="zaurus_firstboot_start"
stop_cmd=":"

# Root has its final size: resize_disklabel and resize_root have nothing more
# to do (they took 1.5 s of every boot on the SL-C860)
zaurus_firstboot_resize_done()
{
	grep -q '^resize_root=YES' /etc/rc.conf || return 0
	sed -i -e 's/^resize_disklabel=YES/resize_disklabel=NO/' \
	    -e 's/^resize_root=YES/resize_root=NO/' /etc/rc.conf
}

# All done: resize_disklabel, resize_root and this script become boot-order
# stubs (KEYWORD nostart), which /etc/rc skips (1 s of every boot on the
# SL-C860). kernfs and procfs (images before 27.10.2026) are not used.
zaurus_firstboot_done()
{
	zaurus_firstboot_resize_done
	# rewritten only when needed and synced at once: a file rewritten just
	# before a power cut comes back empty from the journal (WAPBL logs only
	# metadata), and without /etc/fstab the Zaurus boots single-user
	if grep -qE '^(kernfs|procfs)[[:space:]]' /etc/fstab; then
		sed -i -e '/^kernfs[[:space:]]/d' -e '/^procfs[[:space:]]/d' /etc/fstab
	fi
	stub='# KEYWORD: nostart'
	for f in resize_disklabel resize_root zaurus_firstboot; do
		# a stub already: rcorder leaves it out
		[ -n "$(rcorder -s nostart /etc/rc.d/$f 2>/dev/null)" ] || continue
		sed -i -e "/^# PROVIDE:/a\\
${stub}" /etc/rc.d/$f
	done
	sync
}

zaurus_firstboot_start()
{
	# Already journaled?
	if awk '$2 == "/" && $4 ~ /(^|,)log(,|$)/ { found = 1 } END { exit !found }' /etc/fstab; then
		zaurus_firstboot_done
		return
	fi
	# Still smaller than its partition: resize_root has not run yet (or failed).
	if resize_ffs -c /dev/wd0a >/dev/null 2>&1; then
		echo "zaurus_firstboot: root not grown yet, journal stays off"
		return
	fi
	# Swap is a file, so that root can start at the beginning of the NetBSD
	# partition (zboot reads hd0a there) and still grow to the whole card.
	# The image has it already; make it only if it went missing.
	if [ ! -f /swap ]; then
		echo "zaurus_firstboot: creating 128 MB /swap"
		dd if=/dev/zero of=/swap bs=1m count=128 2>/dev/null && chmod 600 /swap
	fi
	echo "zaurus_firstboot: enabling the WAPBL journal on /"
	sed -i -e '/^\/dev\/wd0a[[:space:]]/s/[[:space:]]rw,/ rw,log,/' /etc/fstab
	mount -u -o log /
	zaurus_firstboot_done
}

load_rc_config $name
run_rc_command "$1"
EOF
chmod 755 "${ROOTFS_DIR}/etc/rc.d/zaurus_firstboot"
echo 'zaurus_firstboot=YES' >> "${ROOTFS_DIR}/etc/rc.conf"

# Volume: saved at shutdown and restored at boot by /etc/rc.d/mixerctl; the first
# boot starts at 200 of 255 (outputs.speaker on the SL-C860's WM8731)
cat >> "${ROOTFS_DIR}/etc/rc.conf" << 'EOF'
mixerctl=YES
mixerctl_mixers="mixer0"
EOF
mkdir -p "${ROOTFS_DIR}/var/db"
echo "outputs.speaker=200,200" > "${ROOTFS_DIR}/var/db/mixer0.conf"

# FAT partition "ZAURUS" (wd0e) at /exchange: per-boot logs readable on any
# computer, and an inbox for games copied from a computer.
cat << 'EOF' > "${ROOTFS_DIR}/etc/rc.d/exchange"
#!/bin/sh
#
# PROVIDE: exchange
# REQUIRE: mountall
# BEFORE: LOGIN
# KEYWORD: shutdown

$_rc_subr_loaded . /etc/rc.subr

name="exchange"
rcvar=$name
start_cmd="exchange_start"
stop_cmd="exchange_stop"

EXCHANGE=/exchange
KEEP_LOGS=20

# Mounted without a check, which took ~1 s of every boot on the SL-C860: the
# FAT is checked after the boot (exchange_start), and repaired before the next
# mount only if that found problems or the mount fails.
exchange_mount()
{
	[ -d ${EXCHANGE}/logs ] && return 0	# mounted already
	if [ -f /var/db/exchange.fsck ]; then
		fsck_msdos -y /dev/rwd0e >/dev/null 2>&1
		rm -f /var/db/exchange.fsck
	fi
	mount ${EXCHANGE} 2>/dev/null && return 0
	fsck_msdos -y /dev/rwd0e >/dev/null 2>&1
	mount ${EXCHANGE} 2>/dev/null
}

exchange_selftest()
{
	echo "== system";  uname -a; sysctl -n hw.model; date
	echo "== memory";  sysctl -n hw.physmem | awk '{ printf "physmem %d MB\n", $1/1048576 }'
	vmstat -s | grep -E 'pages free|pages active|swap pages ' | head -5
	echo "== swap";    swapctl -l
	echo "== disks";   df -h / ${EXCHANGE}
	echo "== devices (screen, keyboard, touch, sound, storage)"
	dmesg | grep -E '^\[.*\] (w100lcd|lcd|wsdisplay|zkbd|wskbd|ztp|wsmouse|zaudio|audio|wd|wdc|ld|sdmmc)[0-9]'
	echo "== problems in dmesg"
	dmesg | grep -iE 'error|fail|abort|panic|timeout|not configured' || echo "(none)"
	echo "== desktop";  pgrep -lf 'Xorg|ctwm|pda_home' || echo "X not running (yet)"
	echo "== battery (MAX1111 readings; charge -1 error, 0 off, 1 charging, 2 full)"
	sysctl hw.zapm 2>/dev/null || echo "(no hw.zapm)"
	echo "== speed: reading the card, loading the X server and its libraries"
	dd if=/dev/rwd0d of=/dev/null bs=64k count=64 2>&1 | tail -1
	/usr/bin/time -p /usr/X11R7/bin/Xorg -version 2>&1 | grep -E '^(real|user|sys) '
}

exchange_inbox()
{
	inbox=${EXCHANGE}/inbox
	[ -d "${inbox}" ] || return
	for f in "${inbox}"/*.nes "${inbox}"/*.NES; do
		[ -f "$f" ] || continue
		mkdir -p /games/roms && mv "$f" /games/roms/ && echo "rom: $(basename "$f")"
	done
	# Doom's game data: doom1.wad (the shareware episode) or another IWAD,
	# in lower case (macOS writes 8.3 names in capitals: DOOM1.WAD)
	for f in "${inbox}"/*.wad "${inbox}"/*.WAD; do
		[ -f "$f" ] || continue
		n=$(basename "$f" | tr 'A-Z' 'a-z')
		mkdir -p /games/doom && mv "$f" "/games/doom/$n" && echo "wad: $n"
	done
	for g in fallout1 fallout2; do
		[ -d "${inbox}/$g" ] || continue
		mkdir -p /games/$g && cp -Rp "${inbox}/$g/." /games/$g/ && rm -rf "${inbox}/$g" \
		    && echo "data: $g"
		# our settings for the Zaurus, not those of the copy (C:\ paths)
		if [ -d /usr/share/pda/$g ]; then
			rm -f /games/$g/FALLOUT.CFG /games/$g/F1_RES.INI
			cp -p /usr/share/pda/$g/* /games/$g/
		fi
	done
	# saved games from another card, made there with
	# tar -czf /exchange/saves.tgz -C /games saves: an archive keeps the names
	# (8.3 names written by macOS come back in capitals: doomsav0.dsg)
	# Failed imports are retained for recovery instead of being discarded.
	for f in "${inbox}"/saves.tgz "${inbox}"/SAVES.TGZ; do
		[ -f "$f" ] || continue
		stage=$(mktemp -d /games/.saves.XXXXXX) || continue
		if gzip -t "$f" && /usr/libexec/pda-unpack "$f" "$stage" &&
		    [ -d "$stage/saves" ] && cp -Rp "$stage/saves/." /games/saves/; then
			echo "saves: restored"
			rm -f "$f"
		else
			echo "saves: failed, retaining archive"
			mv "$f" "$f.failed.$$"
		fi
		rm -rf "$stage"
	done
}

# FAT short (8.3) names come back in capitals (NetBSD ignores the lower-case
# flags macOS and Windows set): inbox/update/ETC/MOTD means /etc/motd. A path
# component keeps its case when it exists so or has lower-case letters (a long
# name); otherwise it is taken in lower case.
root_path()
{
	set -f
	local IFS=/ p= c
	for c in $1; do
		if [ -e "${p}/${c}" ] || [ "${c}" != "$(echo "${c}" | tr a-z A-Z)" ]; then
			p=${p}/${c}
		else
			p=${p}/$(echo "${c}" | tr A-Z a-z)
		fi
	done
	echo "${p#/}"
}

# Updates from a computer without rewriting the card: inbox/update/ mirrors the
# root (inbox/update/games/nes/nes replaces /games/nes/nes). Each file is copied
# next to its place and renamed over it; a replaced file keeps its mode and
# owner and is kept in /var/backup/update-<date>/ (the last 5 updates); new
# executables (ELF, #!) get 755, other new files 644. An empty file
# inbox/rollback puts the last backup back and removes the files it added.
exchange_update()
{
	inbox=${EXCHANGE}/inbox
	upd=${inbox}/update
	if [ -f ${inbox}/rollback ]; then
		last=$(ls -d /var/backup/update-* 2>/dev/null | grep -v rolledback | sort | tail -1)
		if [ -n "${last}" ]; then
			(cd ${last} && find . -type f ! -name .added) | while IFS= read -r f; do
				f=${f#./}
				cp -p "${last}/${f}" "/${f}.new" && mv "/${f}.new" "/${f}" || exit 1
				echo "rolled back: /${f}"
			done || return 1
			if [ -f ${last}/.added ]; then
				while IFS= read -r f; do
					rm -f "/${f}" || return 1
					echo "removed: /${f}"
				done < ${last}/.added
			fi
			mv ${last} ${last}.rolledback || return 1
		else
			echo "rollback: no backup in /var/backup"
		fi
		rm -f ${inbox}/rollback
	fi
	[ -d "${upd}" ] || return
	mkdir -p /var/backup || return 1
	bak=$(mktemp -d /var/backup/update-$(date +%Y%m%d-%H%M%S).XXXXXX) || return 1
	# Keep the original payload on FAT until all files have been installed.
	list=$(mktemp /tmp/update.XXXXXX) || return 1
	(cd "${upd}" && find . -type f) > "$list" || return 1
	(while IFS= read -r src; do
		src=${src#./}
		case "${src##*/}" in ._*|.DS_Store) continue ;; esac	# made by macOS
		f=$(root_path "${src}")
		dst=/${f}
		mkdir -p "$(dirname "${dst}")" || exit 1
		[ ! -d "${dst}" ] || exit 1
		if [ -f "${dst}" ]; then
			mkdir -p "${bak}/$(dirname "${f}")" || exit 1
			cp -p "${dst}" "${bak}/${f}" || { rm -f "${bak}/${f}"; exit 1; }
			mode=$(stat -f %Mp%Lp "${dst}") || exit 1
			owner=$(stat -f %u:%g "${dst}") || exit 1
		else
			printf '%s\n' "${f}" >> ${bak}/.added || exit 1
			mode=644; owner=0:0
			case "$(od -An -c -N4 "${upd}/${src}" | tr -d ' ')" in
			177ELF*|'#!'*) mode=755 ;;
			esac
		fi
		# chown first: it clears the setuid bit
		if cp "${upd}/${src}" "${dst}.new" && chown ${owner} "${dst}.new" &&
		    chmod ${mode} "${dst}.new" && mv "${dst}.new" "${dst}"; then
			echo "updated: ${dst}"
			[ "${dst}" = /netbsd ] && echo "  (new kernel: used from the next start)"
			case "${dst}" in /usr/X11R7/*) rm -rf /var/db/xkb/cache ;; esac
		else
			rm -f "${dst}.new"
			echo "FAILED: ${dst}"
			exit 1
		fi
		:
	done < "$list") || {
		rm -f "$list"
		echo "Update incomplete. Keeping the payload and backup ${bak}."
		mv "${upd}" "${upd}.failed.${bak##*/}"
		return 1
	}
	rm -f "$list"
	sync
	rm -rf "${upd}"
	rmdir ${bak} 2>/dev/null	# nothing replaced or added: no backup to roll back to
	ls -d /var/backup/update-* 2>/dev/null | sort | awk '{ a[NR] = $0 } END { for (i = 1; i <= NR - 5; i++) print a[i] }' |
	    while read old; do rm -rf "${old}"; done
	sync
}

exchange_start()
{
	# Kernel messages once per boot; /var/run/zaurus_w100 tells pdalogin,
	# pdagui and .xinitrc that this is the SL-C860 (ATI W100 display), each
	# dmesg | grep took ~0.5 s there.
	dmesg > /var/run/dmesg.boot
	grep -q 'w100lcd0 at' /var/run/dmesg.boot && : > /var/run/zaurus_w100
	if ! exchange_mount; then
		warn "cannot mount ${EXCHANGE} (FAT partition wd0e); no logs this boot"
		return
	fi
	logs=${EXCHANGE}/logs
	[ -d ${logs} ] || mkdir ${logs}
	n=$(ls ${logs} | awk -F- '$1 ~ /^[0-9]+$/ { if ($1 + 0 > m) m = $1 + 0 } END { printf "%04d", m + 1 }')
	dir=${logs}/${n}-$(date +%Y%m%d-%H%M)
	mkdir ${dir}
	echo ${dir} > /var/run/exchange.logdir
	cp /var/run/dmesg.boot ${dir}/dmesg.txt
	# The last boot never got to exchange_stop (it hung, the battery came
	# out): its logs, still here, go to its folder now, before X and the
	# desktop start their new ones
	last=$(cat /var/db/exchange.lastdir 2>/dev/null)
	if [ -n "${last}" ] && [ -d "${last}" ]; then
		exchange_copylogs ${last}
		echo "No shutdown: these logs were copied at the next boot, $(date)." \
		    > ${last}/no-shutdown.txt
	fi
	echo ${dir} > /var/db/exchange.lastdir
	# Updates replace programs of the desktop: before it starts
	if [ -d ${EXCHANGE}/inbox/update ] || [ -f ${EXCHANGE}/inbox/rollback ]; then
		exchange_update > ${dir}/update.txt 2>&1
	fi
	# The rest waits until the desktop is up (the card is what the boot waits
	# for on the SL-C860); rc output and the X log are complete by then too.
	( sleep 45
	  exchange_inbox > ${dir}/inbox.txt 2>&1
	  [ -s ${dir}/inbox.txt ] || rm -f ${dir}/inbox.txt
	  cp /var/run/rc.log ${dir}/rc.txt 2>/dev/null
	  cp /var/run/boottime.txt ${dir}/boottime.txt 2>/dev/null
	  cp /var/log/Xorg.0.log ${dir}/Xorg.0.log 2>/dev/null
	  exchange_selftest > ${dir}/selftest.txt 2>&1
	  # Count only boot folders. Diagnostic files sort after every boot.
	  for boot in "$logs"/[0-9]*-????????-????; do
	      [ -d "$boot" ] && printf '%s\n' "${boot##*/}"
	  done | grep -E '^[0-9]{4,}-[0-9]{8}-[0-9]{4}$' | sort -n | awk -v keep=${KEEP_LOGS} '{ a[NR] = $0 } END { for (i = 1; i <= NR - keep; i++) print a[i] }' |
	      while read old; do rm -rf "${logs}/${old}"; done
	  sync
	  # the FAT check exchange_mount skipped: repaired at the next boot if needed
	  fsck_msdos -n /dev/rwd0e > /var/run/exchange.fsck 2>&1 ||
	      { : > /var/db/exchange.fsck; cp /var/run/exchange.fsck ${dir}/fsck.txt; sync; }
	) > /dev/null 2>&1 &
	echo "Boot logs: ${dir#${EXCHANGE}/}"
}

# The logs of this boot, at shutdown (or of the last one, at the next boot)
exchange_copylogs()
{
	cp /var/log/Xorg.0.log $1/Xorg.0.log 2>/dev/null
	tail -n 1000 /var/log/messages > $1/messages.txt 2>/dev/null
	cp /var/log/pdagui.log $1/pdagui.log 2>/dev/null
	cp /var/log/pda_idle.log $1/pda_idle.log 2>/dev/null
	cp /var/log/games.log $1/games.log 2>/dev/null
}

exchange_stop()
{
    # tmpfs still available during rc.shutdown. No per-minute CF writes.
    /usr/bin/pda-session save 2>/dev/null || :
	dir=$(cat /var/run/exchange.logdir 2>/dev/null)
	if [ -n "${dir}" ] && [ -d "${dir}" ]; then
        if [ -f /tmp/pda-state/power.csv ]; then
            cp /tmp/pda-state/power.csv "${dir}/power.csv"
            [ ! -f /tmp/pda-state/previous.csv ] ||
                cp /tmp/pda-state/previous.csv "${dir}/power-prev.csv"
            [ ! -f /tmp/pda-state/sleep.csv ] ||
                cp /tmp/pda-state/sleep.csv "${dir}/sleep.csv"
            /usr/bin/pda-power > "${dir}/battery.txt"
        fi
		exchange_copylogs ${dir}
		cp /var/run/boottime.txt ${dir}/boottime.txt 2>/dev/null
		sync
	fi
	rm -f /var/db/exchange.lastdir	# shut down properly: nothing left to copy
	umount ${EXCHANGE} 2>/dev/null
}

load_rc_config $name
run_rc_command "$1"
EOF
chmod 755 "${ROOTFS_DIR}/etc/rc.d/exchange"
echo 'exchange=YES' >> "${ROOTFS_DIR}/etc/rc.conf"

# PDA desktop: X on the LCD (wsdisplay0), restarted if it exits. Console on the
# serial port (QEMU): started at boot by /etc/rc.d/pdagui. Console on the LCD
# (SL-C860): exec'd by the console autologin (/usr/libexec/pdalogin), as a
# getty and X on the same ttyE0 would split the keyboard input.
cat << 'EOF' > "${ROOTFS_DIR}/usr/libexec/pdagui"
#!/bin/sh
export HOME=/root USER=root LOGNAME=root SHELL=/bin/sh
# Same environment as a root login (PATH, ENV=.shrc with line editing, aliases),
# inherited by xterm and the apps started from the desktop.
. /root/.profile
/usr/libexec/boottime pdagui >> /var/run/boottime.txt	# boot timing (logs/<boot>/boottime.txt)
XCONF=
if [ -e /var/run/zaurus_w100 ]; then	# SL-C860 (/etc/rc.d/exchange at boot)
    # SL-C860: the W100 rotates in hardware. No pointer sprite on the stylus
    # screen: X would also put back stale pixels under it where games draw
    # straight into the frame buffer (NES, Doom, patches/sdl).
    XCONF="-config /etc/X11/xorg.conf.c860 -nocursor"
    # One trial per boot. A failed X server must restart with the stock driver.
    if [ -f /exchange/w100.on ] && [ ! -e /var/run/rettyx-exa-tried ] &&
       [ -r /usr/libexec/rettyx-x11/drivers/wsfb_drv.so ] &&
       sysctl -n kern.version | grep -q ZAURUS_C860_STR_W100; then
        : > /var/run/rettyx-exa-tried
        XCONF="-config /etc/X11/xorg.conf.w100 -nocursor -modulepath /usr/libexec/rettyx-x11,/usr/X11R7/lib/modules"
        export RETTYX_EXA=1
    fi
fi
while :; do
    rm -rf /tmp/.X*-lock /tmp/.X11-unix /tmp/.serverauth.* 2>/dev/null
    /usr/libexec/boottime xinit >> /var/run/boottime.txt
    /usr/X11R7/bin/xinit /root/.xinitrc -- /usr/X11R7/bin/X :0 ${XCONF}
    if [ "${RETTYX_EXA:-0}" = 1 ]; then
        unset RETTYX_EXA
        XCONF="-config /etc/X11/xorg.conf.c860 -nocursor"
    fi
    sleep 2
done
EOF
chmod 755 "${ROOTFS_DIR}/usr/libexec/pdagui"

cat << 'EOF' > "${ROOTFS_DIR}/etc/rc.d/pdagui"
#!/bin/sh
#
# PROVIDE: pdagui
# REQUIRE: LOGIN

$_rc_subr_loaded . /etc/rc.subr

name="pdagui"
rcvar=$name
start_cmd="pdagui_start"
stop_cmd="pdagui_stop"

pdagui_start()
{
	# Console on the LCD (SL-C860, /var/run/zaurus_w100 from /etc/rc.d/exchange):
	# the console autologin starts the desktop (/usr/libexec/pdalogin), so X
	# and a getty never share ttyE0.
	if [ -e /var/run/zaurus_w100 ]; then
		echo "PDA desktop starts from the console login."
		return
	fi
	echo "Starting PDA desktop."
	# When /etc/rc ($$ here) ends, the kernel hangs up its process group,
	# the console's foreground one: an xinit started before that stopped
	# its X server again. So X waits for the end of the boot.
	( trap '' HUP
	  while kill -0 $$ 2>/dev/null; do sleep 0.2; done
	  exec /usr/libexec/pdagui ) > /var/log/pdagui.log 2>&1 &
	echo $! > /var/run/pdagui.pid
}

pdagui_stop()
{
	[ -f /var/run/pdagui.pid ] && kill "$(cat /var/run/pdagui.pid)" 2>/dev/null
	pkill -x '(.*/)?(X|Xorg)' 2>/dev/null	# pkill matches argv[0]: /usr/X11R7/bin/X
	rm -f /var/run/pdagui.pid
}

load_rc_config $name
run_rc_command "$1"
EOF
chmod 755 "${ROOTFS_DIR}/etc/rc.d/pdagui"
echo 'pdagui=YES' >> "${ROOTFS_DIR}/etc/rc.conf"

# Matchbox PDA Desktop configuration for CTWM
cat << 'EOF' > "${ROOTFS_DIR}/root/.ctwmrc"
NoDefaults
DontShowWelcomeWindow
DontPaintRootWindow

TitleFont        "8x16"
MenuFont         "8x16"

ThreeDBorderWidth 1
BorderWidth 1

NoTitle
{
  "pda_home"
  "xterm"
  "XTerm"
  "NES Launcher"
  "NES"
  "nes"
  "FALLOUT"
  "reTTYx Z860 Shell"
  "System Info"
}

NoBorder
{
  "pda_home"
  "xterm"
  "XTerm"
  "NES Launcher"
  "NES"
  "nes"
  "FALLOUT"
  "reTTYx Z860 Shell"
  "System Info"
}

# Never ask the user to place a window (SDL 1.2 waits for MapNotify)
RandomPlacement "on"
RaiseOnClick
AutoRaise

Color
{
  BorderColor           "#38bdf8"
  DefaultBackground     "#0f172a"
  DefaultForeground     "#f8fafc"
  TitleBackground       "#1e293b"
  TitleForeground       "#f8fafc"
  MenuBackground        "#0f172a"
  MenuForeground        "#f8fafc"
  MenuTitleBackground   "#f97316"
  MenuTitleForeground   "#ffffff"
  MenuShadowColor       "#020617"
}

Menu "ZaurusMenu"
{
  " reTTYx Z860 (NetBSD 10.2)" f.title
  " Return to reTTYx Z860"   !"/usr/bin/pda_home &"
  " Terminal (Full Screen)"         !"/usr/bin/pda-term &"
  " Game Catalog"                   !"/usr/bin/pda_games &"
  " Settings (Time, Screen Off)"    !"/usr/bin/pda_settings &"
  " System Info (df -h / top)"      !"/usr/bin/pda-term -title 'System Info' -e sh -c 'df -h; echo \"\"; top; read _' &"
  ""                                f.nop
  " Restart Window Manager"         f.restart
  " Power Off reTTYx Z860"        !"/usr/bin/pda_home --poweroff &"
}

Button1 = : root : f.menu "ZaurusMenu"
Button3 = : root : f.menu "ZaurusMenu"
EOF
cp "${ROOTFS_DIR}/root/.ctwmrc" "${ROOTFS_DIR}/etc/X11/ctwm/system.ctwmrc"

# SL-C860 keyboard in X: X gets raw XT codes (zkbd xt_keymap_c860) and knows
# nothing of Fn, which arrives as Right Alt (E0 38 -> keycode 113), nor of the
# Zaurus shift symbols (Shift+2 is ", not @). Keycodes are XT code + 8; the
# symbols follow zkbd_keydesc_us_c860: base, Shift, Fn (Mode_switch).
cat << 'EOF' > "${ROOTFS_DIR}/etc/X11/xmodmap.c860"
! Sharp Zaurus SL-C860 (corgi) keyboard: Fn layer and shifted symbols
clear mod1
add mod1 = Alt_L
keycode 113 = Mode_switch
add mod3 = Mode_switch
keycode  23 = Tab ISO_Left_Tab Caps_Lock Caps_Lock
keycode  10 = 1 exclam
keycode  11 = 2 quotedbl
keycode  12 = 3 numbersign
keycode  13 = 4 dollar
keycode  14 = 5 percent
keycode  15 = 6 ampersand
keycode  16 = 7 apostrophe
keycode  17 = 8 parenleft
keycode  18 = 9 parenright
keycode  19 = 0 asciitilde
keycode  20 = minus minus at at
keycode  25 = w W asciicircum asciicircum
keycode  26 = e E equal equal
keycode  27 = r R plus plus
keycode  28 = t T bracketleft bracketleft
keycode  29 = y Y bracketright bracketright
keycode  30 = u U braceleft braceleft
keycode  31 = i I braceright braceright
keycode  40 = d D grave grave
keycode  41 = f F backslash backslash
keycode  42 = g G semicolon semicolon
keycode  43 = h H colon colon
keycode  44 = j J asterisk asterisk
keycode  46 = l L bar bar
keycode  56 = b B underscore underscore
keycode  59 = comma slash less less
keycode  60 = period question greater greater
keycode  98 = Up Up Prior Prior
keycode 104 = Down Down Next Next
keycode 100 = Left Left Home Home
keycode 102 = Right Right End End
EOF

# Local time: Moscow for the owner's card, UTC for the public one (Settings,
# card 5, changes it). The C860's clock (pxartc) held a date before 2021, which
# NetBSD calls preposterous and replaces with the file system's time; set it once
# in Settings or with date(1) (date 202610281930), NetBSD writes it into the
# clock at once and keeps it from then on.
ln -sf "/usr/share/zoneinfo/${TIMEZONE}" "${ROOTFS_DIR}/etc/localtime"

# Configure X11 default startup (.xinitrc)
cat << 'EOF' > "${ROOTFS_DIR}/root/.xinitrc"
#!/bin/sh
/usr/libexec/boottime X ready >> /var/run/boottime.txt

export DISPLAY="${DISPLAY:-:0}"
export PATH="/usr/X11R7/bin:$PATH"
export LD_LIBRARY_PATH="/usr/X11R7/lib:/usr/lib:/lib"
# Games started from the desktop: SDL 1.2 and SDL2 draw through X (SDL 1.2
# tries wscons first, SDL2 does not pick x11 by itself).
export SDL_VIDEODRIVER=x11

# Match the reTTYx night palette
if command -v xsetroot >/dev/null 2>&1; then
    xsetroot -solid "#091428" &
fi

# SL-C860 keyboard: Fn layer and Zaurus shift symbols (see /etc/X11/xmodmap.c860)
if [ -e /var/run/zaurus_w100 ] && command -v xmodmap >/dev/null 2>&1; then
    xmodmap /etc/X11/xmodmap.c860
fi

# No X screen saver pattern (it would wake the CPU); power saving is pda_idle's job
command -v xset >/dev/null 2>&1 && xset s off
# Dim and switch off the backlight when idle, power off after a long idle time
/usr/bin/pda_idle 2>>/var/log/pda_idle.log &

# Start window manager in background
ctwm -W &

# Launch Sharp Zaurus PDA Home Dashboard as primary UI with watchdog fallback
startup=--startup
[ -e /etc/rettyx-nosplash ] && startup=
while true; do
    /usr/bin/pda_home $startup
    startup=
    xterm -fn 8x16 -geometry 80x28+0+0 -title "Fallback Shell"
done
EOF
chmod +x "${ROOTFS_DIR}/root/.xinitrc"
mkdir -p "${ROOTFS_DIR}/etc/X11/xinit"
cp "${ROOTFS_DIR}/root/.xinitrc" "${ROOTFS_DIR}/etc/X11/xinit/xinitrc"

# The X server runs xkbcomp for each keyboard at every start (4-5 s on the
# SL-C860). The result depends only on the arguments and on the keymap
# description it sends on stdin, so a wrapper keeps it in /var/db/xkb/cache
# (cleared by updates of /usr/X11R7, exchange_update): apps/tools/xkbcomp_cache.c,
# built below as /usr/X11R7/bin/xkbcomp; the compiler itself is xkbcomp.real.
XKBCOMP="${ROOTFS_DIR}/usr/X11R7/bin/xkbcomp"
[ -f "${XKBCOMP}.real" ] || mv "${XKBCOMP}" "${XKBCOMP}.real"

# The rest of the X server's start on the SL-C860 (Xorg.0.log, 28.10.2026):
# - protocol.txt (the names of requests and events, for X-Resource and error
#   messages) is read from its start for each extension initialised: ~55 ms
#   each, 1.1 s in all. An empty one instead (the full one is protocol.txt.full):
#   only the names are missing (an update on the card can replace a file but
#   not remove it).
# - The keyboard rules (rules/base, 1150 lines; rules/xorg is the same file)
#   are read twice, for the core keyboard and for Keyboard0: our rules map
#   the PDA's keyboard (pc105, one layout, no options) to the same keymap as
#   the full ones (base.full; XkbRules "base.full" in xorg.conf for others).
# - The font path is read whole (fonts.dir, 370 fonts in misc/): fonts/pda
#   has the ones in use, uncompressed: fixed (6x13, and its bold for xterm),
#   8x16 (ctwm and fallback), the cursors and Unicode terminal fonts.
XLIB="${ROOTFS_DIR}/usr/X11R7/lib"
[ -f "${XLIB}/xorg/protocol.txt.full" ] || mv "${XLIB}/xorg/protocol.txt" "${XLIB}/xorg/protocol.txt.full"
: > "${XLIB}/xorg/protocol.txt"
XKBRULES="${XLIB}/X11/xkb/rules"
[ -f "${XKBRULES}/base.full" ] || mv "${XKBRULES}/base" "${XKBRULES}/base.full"
cat << 'EOF' > "${XKBRULES}/base"
// reTTYx (scripts/02_create_image.sh): rules for one layout and no options,
// the same keymap as the full rules (base.full) for these: the X server reads
// the rules at every start, twice
! model		=	keycodes
  *		=	xfree86+aliases(qwerty)

! model		=	geometry
  *		=	pc(%m)

! model		layout	=	symbols
  *		*	=	pc+%l%(v)+inet(%m)

! model		=	types
  *		=	complete

! model		=	compat
  *		=	complete
EOF
FONTS="${XLIB}/X11/fonts"
rm -rf "${FONTS}/pda"
mkdir -p "${FONTS}/pda"
for f in 6x13-ISO8859-1 6x13B-ISO8859-1 8x16 cursor; do
    gunzip -c "${FONTS}/misc/${f}.pcf.gz" > "${FONTS}/pda/${f}.pcf"
done
cat << 'EOF' > "${FONTS}/pda/fonts.dir"
9
6x13-ISO8859-1.pcf -misc-fixed-medium-r-semicondensed--13-120-75-75-c-60-iso8859-1
6x13B-ISO8859-1.pcf -misc-fixed-bold-r-semicondensed--13-120-75-75-c-60-iso8859-1
8x16.pcf -sony-fixed-medium-r-normal--16-120-100-100-c-80-iso8859-1
cursor.pcf cursor
EOF
grep -E '^(fixed|6x13|6x13bold|8x16)[[:space:]]' "${FONTS}/misc/fonts.alias" > "${FONTS}/pda/fonts.alias"
[ "$(wc -l < "${FONTS}/pda/fonts.alias")" -eq 4 ] || { echo "Error: fonts/pda/fonts.alias"; exit 1; }

# Save the original XLFD, but use lowercase filenames for FAT updates.
for pair in 7x14:pda7 7x14B:pda7b 9x18:pda9 9x18B:pda9b 10x20:pda10; do
    f=${pair%:*}
    alias=${pair#*:}
    xlfd=$(awk -v f="$f.pcf.gz" '$1 == f && /iso10646-1$/ {print $2}' "${FONTS}/misc/fonts.dir")
    [ -n "$xlfd" ] || { echo "Missing Unicode font $f"; exit 1; }
    gunzip -c "${FONTS}/misc/$f.pcf.gz" > "${FONTS}/pda/$alias.pcf"
    echo "$alias.pcf $xlfd" >> "${FONTS}/pda/fonts.dir"
    echo "$alias $xlfd" >> "${FONTS}/pda/fonts.alias"
done
"${ROOT_DIR}/scripts/build_terminal.sh"
install -m 755 "${ROOT_DIR}/build/native/rettyx-term" "${ROOTFS_DIR}/usr/bin/rettyx-term"
install -m 755 "${ROOT_DIR}/apps/pda/pda-term" "${ROOTFS_DIR}/usr/bin/pda-term"

install -m 755 "${ROOT_DIR}/apps/pda/pda-shell" "${ROOTFS_DIR}/usr/bin/pda-shell"
install -m 644 "${ROOT_DIR}/apps/pda/pda-tmux.conf" "${ROOTFS_DIR}/etc/pda-tmux.conf"
install -m 644 "${ROOT_DIR}/apps/pda/pda-ksh" "${ROOTFS_DIR}/etc/pda-ksh"

"${ROOT_DIR}/scripts/cross-cc.sh" -Os -Wall -Wextra -s \
    -o "${ROOTFS_DIR}/usr/bin/rettyfetch" "${ROOT_DIR}/apps/tools/rettyfetch.c"

for tool in pda-power pda-session; do
    install -m 755 "${ROOT_DIR}/apps/tools/$tool" "${ROOTFS_DIR}/usr/bin/$tool"
done

# 4. Create games, roms, and desktop application directories
mkdir -p "${ROOTFS_DIR}/games/nes"
mkdir -p "${ROOTFS_DIR}/games/roms"
mkdir -p "${ROOTFS_DIR}/games/saves"    # NES .sav/.nessave, Doom config and .savegame/
mkdir -p "${ROOTFS_DIR}/games/music"
mkdir -p "${ROOTFS_DIR}/usr/pkg/share/applications"

# Card 4 (AUDIO & MEDIA): the music in music/ on the card's FAT (/exchange/music;
# FAT names are found in any case), on an SD card (/sd/music) and /games/music,
# played by pda_player (apps/player)
cat << 'EOF' > "${ROOTFS_DIR}/usr/bin/media_menu.sh"
#!/bin/sh
# Sharp Zaurus Audio & Media Menu (NetBSD 10.2)
LIST=/tmp/pda_music.list
DIRS="/exchange/music /sd/music /games/music"

# the tracks into ${LIST}, one path a line (names may have spaces); prints how many
tracks()
{
	for d in ${DIRS}; do
		# ._* are the Finder's resource files, not music
		[ -d "$d" ] && find "$d" -type f \( -iname '*.mp3' -o -iname '*.wav' \) ! -name '._*' | sort
	done > ${LIST}
	wc -l < ${LIST} | tr -d ' '
}

# pda_player says what went wrong (an unsupported file) before the menu comes back
play()
{
	/usr/bin/pda_player "$@" || { echo "Press Enter to continue..."; read _; }
}

while true; do
    n=$(tracks)
    clear
    printf '\033[30;43m reTTYx Z860 \033[0m   Music    /    %s tracks\n\n' "$n"
    printf '  \033[36m1\033[0m   Play all\n  \033[36m2\033[0m   Choose a track\n\n'
    printf '  \033[36m3\033[0m   Test tone\n  \033[36m4\033[0m   Audio status\n\n'
    printf '  \033[36mQ\033[0m   Back to Home\n\n'
    printf '  /exchange/music    /sd/music    /games/music\n'
    printf '  Space Pause    N Next    P Previous    Q Stop\n\n  > '
    read choice
    case "${choice}" in
        1)
            [ "${n}" -gt 0 ] && play -l ${LIST}
            ;;
        2)
            [ "${n}" -gt 0 ] || continue
            awk '{ k = split($0, p, "/"); printf "%4d  %s\n", NR, p[k] }' ${LIST} | more
            echo -n "Track number (Enter: back): "
            read t
            case "${t}" in
                ''|*[!0-9]*) ;;
                *) play -l ${LIST} -s "${t}" ;;
            esac
            ;;
        3)
            play --test
            ;;
        4)
            echo "=== Audio Device Status ==="
            audioctl -a 2>/dev/null || echo "No audio status available."
            echo "Press Enter to continue..."
            read _
            ;;
        q|Q|"")
            exit 0
            ;;
    esac
done
EOF
chmod +x "${ROOTFS_DIR}/usr/bin/media_menu.sh"

# Build own programs with the NetBSD cross gcc and sysroot (scripts/cross-cc.sh;
# needs ./scripts/04_build_tools.sh and ./scripts/04_make_sysroot.sh)
CC="${ROOT_DIR}/scripts/cross-cc.sh"
STRIP="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-strip"
build_app() {   # build_app <output> <source> [extra args...]
    local out="$1" src="$2"; shift 2
    echo "Compiling $(basename "${out}")..."
    mkdir -p "$(dirname "${out}")"
    "${CC}" -O2 -Wall -I"$(dirname "${src}")" -o "${out}" "${src}" "$@"
    "${STRIP}" --strip-unneeded "${out}"
}
mkdir -p "${ROOTFS_DIR}/games/nes" "${ROOTFS_DIR}/games/roms"
build_app "${ROOTFS_DIR}/usr/bin/pda_personal" "${ROOT_DIR}/apps/pda/pda_personal.c" -lX11 -lsqlite3 -lm
build_app "${ROOTFS_DIR}/usr/bin/pda_draw"     "${ROOT_DIR}/apps/pda/pda_draw.c"      -lX11 -lsqlite3 -lz
build_app "${ROOTFS_DIR}/usr/bin/pda_library" "${ROOT_DIR}/apps/pda/pda_library.c" -lX11 -lsqlite3 -lexpat -larchive -lm
build_app "${ROOTFS_DIR}/usr/bin/pda_files"    "${ROOT_DIR}/apps/pda/pda_files.c"     -lX11
build_app "${ROOTFS_DIR}/usr/bin/power_lab"    "${ROOT_DIR}/apps/pda/power_lab.c"      -lX11
build_app "${ROOTFS_DIR}/usr/bin/pda_home"     "${ROOT_DIR}/apps/pda/pda_home.c"       -lX11 -lsqlite3
build_app "${ROOTFS_DIR}/usr/bin/pda_games"    "${ROOT_DIR}/apps/pda/pda_games.c"      -lX11
build_app "${ROOTFS_DIR}/usr/bin/pda_settings" "${ROOT_DIR}/apps/pda/pda_settings.c"   -lX11
# The games of the catalog: a description each (apps/pda/games/*.game)
mkdir -p "${ROOTFS_DIR}/usr/share/pda/games"
cp "${ROOT_DIR}"/apps/pda/games/*.game "${ROOTFS_DIR}/usr/share/pda/games/"
chmod 644 "${ROOTFS_DIR}"/usr/share/pda/games/*.game
bash "${ROOT_DIR}/scripts/build_xmp.sh"
build_app "${ROOTFS_DIR}/usr/bin/pda_player" "${ROOT_DIR}/apps/player/pda_player.c" -I"${ROOT_DIR}/build/mc" "${ROOT_DIR}/build/mc/libxmp.a" -lm
build_app "${ROOTFS_DIR}/usr/bin/pda_media" "${ROOT_DIR}/apps/pda/pda_media.c" -lX11 -lsqlite3 -lm
build_app "${ROOTFS_DIR}/usr/bin/pda_maps" "${ROOT_DIR}/apps/unix/pda_maps.c" -lX11 -lsqlite3 -lexpat -lm
build_app "${ROOTFS_DIR}/usr/bin/pda_unix" "${ROOT_DIR}/apps/unix/pda_unix.c" -lX11 -llua -larchive -lm
mkdir -p "${ROOTFS_DIR}/usr/share/pocket"
cp "${ROOT_DIR}"/apps/unix/*.lua "${ROOTFS_DIR}/usr/share/pocket/"
build_app "${ROOTFS_DIR}/usr/bin/pda_idle"     "${ROOT_DIR}/apps/pda_idle/pda_idle.c"  -lXss -lXext -lX11
build_app "${ROOTFS_DIR}/usr/libexec/boottime" "${ROOT_DIR}/apps/boottime/boottime.c"  -static
build_app "${ROOTFS_DIR}/usr/X11R7/bin/xkbcomp" "${ROOT_DIR}/apps/tools/xkbcomp_cache.c"
# The X server's start on the SL-C860 is mostly reading it and its libraries
# from the card (~1.7 MB/s, 3 s before its first log line). It names
# libcrypto (4.3 MB) without using a function of it (SHA1 comes from libc),
# and libGL (0.7 MB) only for the GLX code, which xorg.conf disables: it
# needs libc instead of libcrypto (loaded anyway), and libGLst.so, stubs for
# the 310 libGL names it refers to, instead of libGL (scripts/lib/xorg_needed.py).
XORG="${ROOTFS_DIR}/usr/X11R7/bin/Xorg"
NM="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-nm"
mkdir -p "${ROOT_DIR}/build/obj/xorg"
{
    echo "/* generated by scripts/02_create_image.sh: the libGL names the X server refers to; GLX is off, none is called */"
    echo "void zaurus_gl_stub(void) { }"
    comm -12 <("${NM}" -D --undefined-only "${XORG}" | awk '{print $NF}' | sed 's/@.*//' | sort -u) \
             <("${NM}" -D --defined-only "${ROOTFS_DIR}/usr/X11R7/lib/libGL.so.3" | awk '{print $NF}' | sed 's/@.*//' | sort -u) |
        awk '{ printf "void %s(void) __attribute__((alias(\"zaurus_gl_stub\")));\n", $1 }'
} > "${ROOT_DIR}/build/obj/xorg/libGLst.c"
"${CC}" -O2 -fPIC -shared -Wl,-soname,libGLst.so -o "${ROOTFS_DIR}/usr/X11R7/lib/libGLst.so" \
    "${ROOT_DIR}/build/obj/xorg/libGLst.c"
"${STRIP}" --strip-unneeded "${ROOTFS_DIR}/usr/X11R7/lib/libGLst.so"
python3 -I "${ROOT_DIR}/scripts/lib/xorg_needed.py" "${XORG}" libcrypto.so.15=libc.so.12 libGL.so.3=libGLst.so

# profiler for SDL2 games on the device (LD_PRELOAD, SDLPROF_OUT; /usr/libexec/fallout1)
build_app "${ROOTFS_DIR}/usr/libexec/sdlprof.so" "${ROOT_DIR}/apps/tools/sdlprof.c" -fPIC -shared \
    -I"${ROOT_DIR}/build/sysroot/usr/pkg/include/SDL2" -lpthread
build_app "${ROOTFS_DIR}/usr/bin/qvgatest"     "${ROOT_DIR}/apps/tools/qvgatest.c"
build_app "${ROOTFS_DIR}/usr/libexec/pda-unpack" "${ROOT_DIR}/apps/tools/pda-unpack.c" -larchive
install -m 755 "${ROOT_DIR}/apps/tools/pda-sd" "${ROOTFS_DIR}/usr/bin/pda-sd"
install -m 755 "${ROOT_DIR}/apps/tools/hingetest" "${ROOTFS_DIR}/usr/bin/hingetest"
# file manager (pda_home card "Files")
bash "${ROOT_DIR}/scripts/build_nnn.sh"

# Libraries for games (scripts/04_build_libs.sh): SDL 1.2 (wscons framebuffer or X11)
# and SDL2 (X11), runtime parts only, plus self-tests that check video and audio.
PKG="${ROOT_DIR}/build/pkgroot/usr/pkg"
if [ -d "${PKG}/lib" ]; then
    mkdir -p "${ROOTFS_DIR}/usr/pkg/lib" "${ROOTFS_DIR}/usr/pkg/bin"
    cp -P "${PKG}"/lib/lib*.so* "${ROOTFS_DIR}/usr/pkg/lib/"
    for f in "${ROOTFS_DIR}"/usr/pkg/lib/lib*.so.*; do
        [ -L "${f}" ] || "${STRIP}" --strip-unneeded "${f}"
    done
    SDLINC="${ROOT_DIR}/build/sysroot/usr/pkg/include"
    build_app "${ROOTFS_DIR}/usr/pkg/bin/sdl2-selftest"  "${ROOT_DIR}/apps/selftest/sdl2_selftest.c" \
        -I"${SDLINC}/SDL2" -D_REENTRANT -lSDL2 -Wl,-rpath,/usr/pkg/lib
    build_app "${ROOTFS_DIR}/usr/pkg/bin/sdl12-selftest" "${ROOT_DIR}/apps/selftest/sdl12_selftest.c" \
        -I"${SDLINC}/SDL" -D_REENTRANT -lSDL -lpthread -Wl,-rpath,/usr/pkg/lib
    # their licences (LGPL 2.1, zlib), see THIRD_PARTY.md
    mkdir -p "${ROOTFS_DIR}/usr/pkg/share/doc/SDL" "${ROOTFS_DIR}/usr/pkg/share/doc/SDL2"
    cp "${ROOT_DIR}/build/libs/SDL-1.2.15/COPYING" "${ROOTFS_DIR}/usr/pkg/share/doc/SDL/COPYING"
    cp "${ROOT_DIR}/build/libs/SDL2-2.30.9/LICENSE.txt" "${ROOTFS_DIR}/usr/pkg/share/doc/SDL2/LICENSE.txt"
else
    echo "Notice: no game libraries (run ./scripts/04_build_libs.sh), building the image without SDL"
fi

# NES emulators (apps/nes): InfoNES (/games/nes/nes, fast enough for the PXA255) and
# PeakRacing/nes (/games/nes/nes-accurate, more mappers; pda_games falls back to it
# when InfoNES exits with status 3)
bash "${ROOT_DIR}/scripts/build_nes.sh"
bash "${ROOT_DIR}/scripts/build_infones.sh"
cat > "${ROOTFS_DIR}/etc/nes.conf" << 'EOF'
# NES emulator settings (/games/nes/nes); environment variables NES_SCALE,
# NES_WIDE, NES_REGION, NES_MAX_SKIP, NES_SOUND_FRAMES override them.
#
# scale: 2i (default: 2x, each frame rewrites one of the two copies of a changed
#        line - more frames shown), 2 (plain 2x), 2s (every other line), 1
scale = 2i
# wide: 1 (default) stretches the picture to the full 640 width (like a TV;
#       on the C860 ~2% fewer frames shown than 0), 0 keeps 512 with borders
wide = 1
# region: auto ((Europe) ROMs at 50 Hz, others 60 Hz), pal, ntsc
region = auto
# frames in a row that may stay undrawn when the emulation is late
max_skip = 8
# frames of sound kept queued (more: steadier, but the sound lags more)
sound_frames = 3
EOF

# The owner's own NES games (gamedata/nes, never committed; home build only):
# *.nes as is, *.zip unpacked
if [ -n "${GAMEDATA}" ]; then
    for rom in "${GAMEDATA}"/nes/*.nes "${GAMEDATA}"/nes/*.NES; do
        [ -f "${rom}" ] && cp "${rom}" "${ROOTFS_DIR}/games/roms/"
    done
    for zip in "${GAMEDATA}"/nes/*.zip; do
        [ -f "${zip}" ] && unzip -j -o -qq "${zip}" '*.nes' '*.NES' -d "${ROOTFS_DIR}/games/roms" 2>/dev/null || true
    done
fi
ls "${ROOTFS_DIR}/games/roms" | sed 's/^/NES ROM: /'

# Generate homebrew NES ROM if missing
if [ ! -f "${ROOTFS_DIR}/games/roms/retro_zaurus.nes" ] && [ -f "${ROOT_DIR}/apps/nes/generate_rom.py" ]; then
    echo "Generating homebrew test ROM retro_zaurus.nes..."
    python3 "${ROOT_DIR}/apps/nes/generate_rom.py" "${ROOTFS_DIR}/games/roms/retro_zaurus.nes"
fi

# Build and install Doom (DoomGeneric for Sharp Zaurus)
echo "Building Doom for Sharp Zaurus..."
bash "${ROOT_DIR}/scripts/build_doom.sh"
# Its game data. Home build: the owner's IWADs (gamedata/doom/*.wad, never
# committed: doom1.wad, the shareware episode). Public build: Freedoom: Phase 1
# (free, BSD licence) in their place; a doom1.wad of one's own goes into inbox/.
if [ -n "${GAMEDATA}" ]; then
    for wad in "${GAMEDATA}"/doom/*.wad "${GAMEDATA}"/doom/*.WAD; do
        [ -f "${wad}" ] && cp "${wad}" "${ROOTFS_DIR}/games/doom/$(basename "${wad}" | tr 'A-Z' 'a-z')"
    done
else
    FREEDOOM_ZIP="${DOWNLOAD_DIR}/freedoom/freedoom-0.13.0.zip"
    FREEDOOM_SHA256=3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59
    mkdir -p "$(dirname "${FREEDOOM_ZIP}")"
    [ -f "${FREEDOOM_ZIP}" ] || curl -fSL --retry 3 -o "${FREEDOOM_ZIP}" \
        https://github.com/freedoom/freedoom/releases/download/v0.13.0/freedoom-0.13.0.zip
    echo "${FREEDOOM_SHA256}  ${FREEDOOM_ZIP}" | shasum -a 256 -c - >/dev/null \
        || { echo "Error: ${FREEDOOM_ZIP} checksum mismatch"; exit 1; }
    unzip -j -o -qq "${FREEDOOM_ZIP}" 'freedoom-0.13.0/freedoom1.wad' -d "${ROOTFS_DIR}/games/doom"
    mkdir -p "${ROOTFS_DIR}/usr/share/doc/freedoom"
    unzip -j -o -qq "${FREEDOOM_ZIP}" 'freedoom-0.13.0/COPYING.txt' 'freedoom-0.13.0/CREDITS.txt' \
        -d "${ROOTFS_DIR}/usr/share/doc/freedoom"
fi
chmod 644 "${ROOTFS_DIR}"/games/doom/*.wad 2>/dev/null || true
# the catalog shows Freedoom only where it is (a grey Doom says what to add)
[ -f "${ROOTFS_DIR}/games/doom/freedoom1.wad" ] || rm -f "${ROOTFS_DIR}/usr/share/pda/games/freedoom.game"
ls "${ROOTFS_DIR}/games/doom" | sed 's/^/Doom: /'

# Optional Fallout profiling with /exchange/fallout.prof. Log the run
# next to the boot's logs on the FAT (logs/<boot>/fallout.txt: the game's
# messages, the keys and taps it gets, vmstat every 5 s: CPU, free memory,
# paging; fallout-prof.txt*: frames on the screen and a CPU profile from
# sdlprof.so, see scripts/lib/sdlprof_report.py), synced to the card every
# 5 s: a hang ended with the battery pulled left them empty. (The sound
# thread with real-time priority hung the device: when it could not keep up
# it never gave the CPU back, not even to powerd.)
cat << 'EOF' > "${ROOTFS_DIR}/usr/libexec/fallout1"
#!/bin/sh
# /usr/libexec/fallout1: Fallout from the game catalog (pda_games), see
# scripts/02_create_image.sh
cd /games/fallout1 || exit 1
log=/dev/null
dir=$(cat /var/run/exchange.logdir 2>/dev/null)
[ -n "$dir" ] && [ -d "$dir" ] && log=$dir/fallout.txt
# Keep native 640x480 input coordinates. SDL checks the W100 before use.
if [ "${SDL_ZAURUS_W100:-0}" = 1 ]; then
    export RETTYX_FALLOUT_SCROLL=1
fi
if [ ! -f /exchange/fallout.prof ]; then
    exec /usr/pkg/bin/fallout1-ce >>"$log" 2>&1
fi
{
	echo "== Fallout,$(uptime)"
	vmstat | head -2
	while :; do
		vmstat -c 2 -w 5 | tail -1
		# CPU time of each thread (SDL's sound thread apart from the game)
		pid=$(pgrep -f /usr/pkg/bin/fallout1-ce | head -1)
		[ -n "$pid" ] && echo "threads: $(ps -s -o lid= -o lstate= -o ltime= -o wchan= -p $pid | tr -s ' ' | tr '\n' ';')"
		sync
	done &
	vmstat_pid=$!
	FALLOUT_INPUT_LOG=1 SDLPROF_OUT=${dir:-/tmp}/fallout-prof.txt \
	    LD_PRELOAD=/usr/libexec/sdlprof.so /usr/pkg/bin/fallout1-ce
	echo "== exit $?"
	kill $vmstat_pid
	sync
} >> "$log" 2>&1
EOF
chmod 755 "${ROOTFS_DIR}/usr/libexec/fallout1"

# Fallout Community Edition (engine only; scripts/build_fallout1.sh) and its
# settings for the Zaurus, in /usr/share/pda/fallout1 as well: exchange puts them
# back over the ones of a copy imported through inbox/fallout1.
bash "${ROOT_DIR}/scripts/build_fallout1.sh"
F1DST="${ROOTFS_DIR}/games/fallout1"
F1CFG="${ROOTFS_DIR}/usr/share/pda/fallout1"
mkdir -p "${F1DST}/data/savegame" "${F1CFG}"
# music from data/sound/music (on the CD it is read from the disc)
cat > "${F1CFG}/fallout.cfg" << 'EOF'
[system]
master_dat=master.dat
master_patches=data
critter_dat=critter.dat
critter_patches=data
art_cache_size=4

[sound]
music_path1=data\sound\music\
music_path2=data\sound\music\
EOF
# the whole 640x480 screen, no window frame (games draw straight into the
# frame buffer only when their window covers the screen, patches/sdl)
cat > "${F1CFG}/f1_res.ini" << 'EOF'
[MAIN]
SCR_WIDTH=640
SCR_HEIGHT=480
WINDOWED=0
EOF
chmod 644 "${F1CFG}"/*
cp -p "${F1CFG}"/* "${F1DST}/"

# The owner's own Fallout 1 data (gamedata/fallout1, never committed; home build
# only): master.dat, critter.dat and data/ of the CD or an installed copy, put in
# lower case (the CD has them in capitals; the engine finds either, the catalog
# checks for master.dat).
F1SRC="${GAMEDATA:+${GAMEDATA}/fallout1}"
if [ -n "${F1SRC}" ] && ls "${F1SRC}" 2>/dev/null | grep -qi '^master\.dat$'; then
    echo "Installing Fallout 1 data from gamedata/fallout1..."
    (cd "${F1SRC}" && find . -type f ! -name '.*') | while read -r f; do
        f=${f#./}
        lc=$(echo "${f}" | tr 'A-Z' 'a-z')
        case "${lc}" in fallout.cfg|f1_res.ini) continue ;; esac   # ours
        mkdir -p "${F1DST}/$(dirname "${lc}")"
        if [ ! -f "${F1DST}/${lc}" ] || [ "${F1SRC}/${f}" -nt "${F1DST}/${lc}" ]; then
            cp "${F1SRC}/${f}" "${F1DST}/${lc}"
            chmod 644 "${F1DST}/${lc}"
        fi
    done
fi

# Generate sample audio track if missing
if [ ! -f "${ROOTFS_DIR}/games/music/retro_intro.wav" ] && [ -f "${ROOT_DIR}/apps/player/generate_sample_audio.py" ]; then
    echo "Generating retro audio track retro_intro.wav..."
    mkdir -p "${ROOTFS_DIR}/games/music"
    python3 "${ROOT_DIR}/apps/player/generate_sample_audio.py" "${ROOTFS_DIR}/games/music/retro_intro.wav"
fi

# Our licence and the list of the other projects' software in the image
mkdir -p "${ROOTFS_DIR}/usr/share/doc/zaurus_os"
cp "${ROOT_DIR}/build/mc/libxmp-LICENSE" "${ROOTFS_DIR}/usr/share/doc/zaurus_os/"
cp "${ROOT_DIR}/LICENSE" "${ROOT_DIR}/THIRD_PARTY.md" "${ROOTFS_DIR}/usr/share/doc/zaurus_os/"

# First-boot growth of the MBR partition and disklabel (from NetBSD's embedded images).
install -m 755 "${ROOT_DIR}/src/distrib/utils/embedded/files/resize_disklabel" "${ROOTFS_DIR}/etc/rc.d/resize_disklabel"
# Fast boot: /etc/rc spends ~0.17 s on each rc.d script, also on disabled ones.
# Only those the PDA needs stay, the others go to /etc/rc.d.off (move one back
# to /etc/rc.d to use it); the boot order of the kept ones is checked.
python3 -I "${ROOT_DIR}/scripts/lib/trim_rcd.py" "${ROOTFS_DIR}/etc/rc.d" "${ROOTFS_DIR}/etc/rc.d.off"

# Ensure user read permissions across unpacked rootfs (e.g. for /var/spool/ftp/hidden)
chmod -R u+rwX "${ROOTFS_DIR}" 2>/dev/null || true

# Calculate uncompressed rootfs size
ROOTFS_USED_KB=$(du -sk "${ROOTFS_DIR}" 2>/dev/null | awk '{print $1}')
ROOTFS_USED_MB=$(( ROOTFS_USED_KB / 1024 ))
FREE_SPACE_MB=$(( IMG_SIZE_MB - ROOTFS_USED_MB ))

echo "----------------------------------------------------"
echo "Rootfs usage: ~${ROOTFS_USED_MB} MB"
echo "Free space left on 2GB CF card: ~${FREE_SPACE_MB} MB (for NES games and ROMs)"
echo "----------------------------------------------------"

# Check for nbmakefs and nbdisklabel tools
MAKEFS_BIN="${ROOT_DIR}/build/tools/bin/nbmakefs"
DISKLABEL_BIN="${ROOT_DIR}/build/tools/bin/nbdisklabel"

if [ -x "${MAKEFS_BIN}" ]; then
    DEV_SPEC="${OUT_DIR}/dev.spec"
    FULL_SPEC="${OUT_DIR}/full.spec"
    echo "Generating device node specification..."
    echo ". type=dir mode=0755 gid=0 uid=0" > "${DEV_SPEC}"
    echo "./dev type=dir mode=0755 gid=0 uid=0" >> "${DEV_SPEC}"
    # No ptyfs in fstab. xterm plus tmux need a pair per tab and one
    # for the client. Keep the additional pairs private to the root desktop.
    (cd "${ROOTFS_DIR}/dev" && sh MAKEDEV -s all opty | grep -v '^\. ' | sed -e '/^\.\/[pt]typ[2-9a-f] /s/mode=666/mode=600/' -e 's|^\./|./dev/|') >> "${DEV_SPEC}"

    echo "Combining mtree specifications for proper system permissions..."
    MTREE_SETS=(set.base set.etc set.modules set.xbase set.xetc set.xfont set.xserver special)
    rm -f "${FULL_SPEC}"
    for s in "${MTREE_SETS[@]}"; do
        if [ -f "${ROOTFS_DIR}/etc/mtree/${s}" ]; then
            cat "${ROOTFS_DIR}/etc/mtree/${s}" | sed -e 's/ size=[0-9]*//' >> "${FULL_SPEC}"
        fi
    done
    cat "${DEV_SPEC}" >> "${FULL_SPEC}"
    # rc.d scripts moved to /etc/rc.d.off (trim_rcd.py): drop their set entries
    # (makefs would create them empty), extra_mtree.py below lists them at the new place
    ls "${ROOTFS_DIR}/etc/rc.d.off" > "${FULL_SPEC}.off"
    awk 'NR == FNR { off["./etc/rc.d/" $0] = 1; next } !($1 in off)' \
        "${FULL_SPEC}.off" "${FULL_SPEC}" > "${FULL_SPEC}.new" && mv "${FULL_SPEC}.new" "${FULL_SPEC}"
    rm -f "${FULL_SPEC}.off"
    # likewise every set file removed from the rootfs (devpubd's stock hooks,
    # fonts, /stand): makefs made them empty files
    python3 -I -c '
import os, sys
root, spec = sys.argv[1], sys.argv[2]
out = []
for line in open(spec):
    path = line.split(" ", 1)[0]
    if (path.startswith("./") and " type=file" in line and "\\" not in path
            and not os.path.lexists(os.path.join(root, path[2:]))):
        continue
    out.append(line)
open(spec, "w").writelines(out)' "${ROOTFS_DIR}" "${FULL_SPEC}"
    # Everything else we put into rootfs (our programs, rc.d scripts, /games,
    # /netbsd, ...) is owned by root:wheel too, not by the build host's user.
    python3 -I "${ROOT_DIR}/scripts/lib/extra_mtree.py" "${ROOTFS_DIR}" "${FULL_SPEC}" >> "${FULL_SPEC}"

    # ---- CF card layout (what zboot expects on the SL-C860) ----------------
    #   sector 0          MBR
    #   MBR partition 0   FAT16 "ZAURUS" (type 6, as in NetBSD's zaurus live image):
    #                     zboot, zbsdmod.o, spare kernel, logs, inbox     -> wd0e
    #   MBR partition 1   NetBSD (type 169), disklabel inside:
    #     wd0c            the NetBSD partition; wd0d is the whole card (RAW_PART is d on zaurus)
    #     wd0a            root FFS with /netbsd: the whole NetBSD partition. zboot reads
    #                     hd0a from the START of the MBR partition (/dev/hda2), it ignores
    #                     the disklabel offset, so root must begin there. Swap is a file
    #                     (/swap, made at first boot), as in NetBSD's evbarm images, so
    #                     resize_disklabel / resize_root grow wd0a to the whole card.
    FDISK_BIN="${ROOT_DIR}/build/tools/bin/arm--netbsdelf-eabi-fdisk"
    KERNEL_C860="${ROOT_DIR}/build/kernels/netbsd-ZAURUS_C860"
    [ -f "${KERNEL_C860}" ] || { echo "Error: ${KERNEL_C860} missing, run ./scripts/04_build_kernel.sh"; exit 1; }
    [ -x "${FDISK_BIN}" ] && [ -x "${DISKLABEL_BIN}" ] || { echo "Error: fdisk/disklabel tools missing, run ./scripts/04_build_tools.sh"; exit 1; }

    MIB=2048                                   # sectors per MiB
    TOTAL_SECTORS=$(( IMG_SIZE_MB * MIB ))
    FAT_START=$(( 1 * MIB ))                   # 1 MiB alignment
    FAT_SIZE=$(( 64 * MIB ))
    NBSD_START=$(( FAT_START + FAT_SIZE ))
    NBSD_SIZE=$(( TOTAL_SECTORS - NBSD_START ))
    ROOT_START=${NBSD_START}
    ROOT_SIZE=${NBSD_SIZE}

    # Swap file (fstab: /swap), written out in full: swapctl refuses files with holes,
    # and making it at first boot takes long on a CF card.
    dd if=/dev/zero of="${ROOTFS_DIR}/swap" bs=1m count=128 2>/dev/null
    chmod 600 "${ROOTFS_DIR}/swap"

    # Kernel for the real device; QEMU boots its own kernel with -kernel.
    BOOT_KERNEL="${KERNEL_C860}"
    if [ "${STR_DEFAULT:-0}" = 1 ]; then
        [ "$PROFILE" = home ] || { echo "STR requires PROFILE=home"; exit 1; }
        BOOT_KERNEL="${ROOT_DIR}/build/str/netbsd-ZAURUS_C860_STR"
        [ -s "$BOOT_KERNEL" ] || { echo "Run make kernels-str first"; exit 1; }
    fi
    cp "$BOOT_KERNEL" "${ROOTFS_DIR}/netbsd"
    chmod 644 "${ROOTFS_DIR}/netbsd"

    # FAT contents: boot loader for Sharp Linux, logs, inbox.
    FAT_DIR="${OUT_DIR}/fat"
    rm -rf "${FAT_DIR}"
    mkdir -p "${FAT_DIR}/logs" "${FAT_DIR}/inbox"
    mkdir -p "${FAT_DIR}/music"                 # MP3 and WAV for card 4, played from here
    # zbsdmod.o built from source with patches/kernel-zbsdmod-safe-kernel-copy.patch
    # (the released one overwrites itself on the SL-C860); zboot as released
    (cd "${ROOT_DIR}/src/sys/arch/zaurus/stand/zbsdmod" && "${ROOT_DIR}/build/tools/bin/nbmake-zaurus" obj >/dev/null && "${ROOT_DIR}/build/tools/bin/nbmake-zaurus" >/dev/null)
    cp "${DOWNLOAD_DIR}/installation/zboot" "${ROOT_DIR}/build/obj/sys/arch/zaurus/stand/zbsdmod/zbsdmod.o" "${FAT_DIR}/"
    # boot without a terminal: packages for Settings -> ソフトウェアの追加/削除
    bash "${ROOT_DIR}/scripts/build_ipk.sh"
    # the Sharp installer (ソフトウェアをインストール) lists packages from Documents/Install_Files
    mkdir -p "${FAT_DIR}/Books" "${FAT_DIR}/tools"
    mkdir -p "${FAT_DIR}/Photos" "${FAT_DIR}/Video"
    python3 "${ROOT_DIR}/scripts/prepare_reference.py" "${ROOT_DIR}/docs/Pocket.tsv" "${FAT_DIR}/Books/Pocket.zdb" --reverse
    cp "${ROOT_DIR}/scripts/prepare_reference.py" "${FAT_DIR}/tools/"
    cp "${ROOT_DIR}/scripts/prepare_media.py" "${FAT_DIR}/tools/"
    cp "${ROOT_DIR}/docs/Start.txt" "${ROOT_DIR}/docs/FirstBook.fb2" "${FAT_DIR}/Books/"
    mkdir -p "${FAT_DIR}/Maps" "${FAT_DIR}/Pocket" "${FAT_DIR}/tools"
    cp "${ROOT_DIR}/apps/unix/World.mbtiles" "${FAT_DIR}/Maps/"
    cp "${ROOT_DIR}/scripts/prepare_maps.py" "${FAT_DIR}/tools/"
    cp "${ROOT_DIR}/scripts/prepare_book.py" "${FAT_DIR}/tools/"
    mkdir -p "${FAT_DIR}/Documents/Install_Files"
    cp "${ROOT_DIR}"/build/ipk/*.ipk "${FAT_DIR}/Documents/Install_Files/"
    cp "${KERNEL_C860}" "${FAT_DIR}/netbsd"     # spare: boot path:/mnt/cf/netbsd
    if [ "${STR_DEFAULT:-0}" = 1 ]; then
        cp "$BOOT_KERNEL" "$FAT_DIR/netbsd.str"
        cp "$ROOT_DIR/docs/STR.md" "$FAT_DIR/"
    fi
    # Sharp runs /mnt/cf/zboot. Keep hd0a:netbsd as the independent rescue path.
    if [ "$PROFILE" = public ]; then
        mv "$FAT_DIR/zboot" "$FAT_DIR/zboot.bak"
        cp "$ROOT_DIR/experimental/str/zboot-w33.sh" "$FAT_DIR/zboot"
        cp "$ROOT_DIR/experimental/str/go-w33.sh" "$FAT_DIR/go.sh"
        for v in 21 33; do
            cp "$ROOT_DIR/build/str/netbsd-ZAURUS_C860_STR_W100_W$v" "$FAT_DIR/netbsd.w$v"
        done
        printf 'W33\n' > "$FAT_DIR/w33.go"
        cp "$FAT_DIR/w33.go" "$FAT_DIR/w33.new"
    fi
    # measurements on the device (NetBSD terminal: sh /exchange/tools/bench.sh ...)
    mkdir -p "${FAT_DIR}/tools"
    cp "${ROOT_DIR}"/apps/tools/*.sh "${FAT_DIR}/tools/"
    cp "${ROOT_DIR}/docs/fat/README.txt" "${FAT_DIR}/README.txt"
    cp "${ROOT_DIR}/docs/GUIDE.md" "${FAT_DIR}/GUIDE.md"     # user guide, in Russian
    cp "${ROOT_DIR}/docs/GUIDE.en.md" "${FAT_DIR}/GUIDE_EN.md"  # and in English
    cp "${ROOT_DIR}/LICENSE" "${FAT_DIR}/LICENSE.txt"
    cp "${ROOT_DIR}/THIRD_PARTY.md" "${FAT_DIR}/THIRD_PARTY.md"

    # Keep unfinished images out of the release path. Same filesystem for
    # atomic publication, including when images/ points to external storage.
    FINAL_IMG=$IMG_PATH
    STAGE=$(mktemp -d "$IMG_DIR/.cf-build.XXXXXXXX")
    trap 'rm -rf "$STAGE"' EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    trap 'exit 129' HUP
    IMG_PATH="$STAGE/${FINAL_IMG##*/}"
    dd if=/dev/zero of="${IMG_PATH}" bs=1m count=0 seek="${IMG_SIZE_MB}" 2>/dev/null

    echo "Building FAT16 partition (${FAT_SIZE} sectors at ${FAT_START})..."
    "${MAKEFS_BIN}" -t msdos -o volume_label=ZAURUS,fat_type=16 \
        -O $(( FAT_START * 512 )) -s $(( FAT_SIZE * 512 )) "${IMG_PATH}" "${FAT_DIR}"

    echo "Building FFSv2 root (${ROOT_SIZE} sectors at ${ROOT_START})..."
    "${MAKEFS_BIN}" -t ffs -o bsize=16384,fsize=2048,density=8192,version=2 \
        -O $(( ROOT_START * 512 )) -s $(( ROOT_SIZE * 512 )) \
        -N "${ROOTFS_DIR}/etc" -F "${FULL_SPEC}" "${IMG_PATH}" "${ROOTFS_DIR}"

    echo "Writing MBR..."
    "${FDISK_BIN}" -f -i -F "${IMG_PATH}"
    "${FDISK_BIN}" -f -u -0 -s 6/${FAT_START}/${FAT_SIZE} -F "${IMG_PATH}"
    "${FDISK_BIN}" -f -u -1 -s 169/${NBSD_START}/${NBSD_SIZE} -F "${IMG_PATH}"

    echo "Writing NetBSD disklabel..."
    PROTO_TMP="$STAGE/disklabel"
    cat << EOF > "${PROTO_TMP}"
type: ESDI
disk: zaurus_cf
label: ZAURUS
flags:
bytes/sector: 512
sectors/track: 32
tracks/cylinder: 64
sectors/cylinder: 2048
cylinders: ${IMG_SIZE_MB}
total sectors: ${TOTAL_SECTORS}
rpm: 3600
interleave: 1
trackskew: 0
cylinderskew: 0
headswitch: 0
track-to-track seek: 0
drivedata: 0

8 partitions:
#        size     offset    fstype [fsize bsize cpg/sgs]
 a: ${ROOT_SIZE} ${ROOT_START} 4.2BSD 2048 16384 0
 c: ${NBSD_SIZE} ${NBSD_START} unused 0 0
 d: ${TOTAL_SECTORS} 0 unused 0 0
 e: ${FAT_SIZE} ${FAT_START} MSDOS
EOF
    "${DISKLABEL_BIN}" -M zaurus -m -R -F "${IMG_PATH}" "${PROTO_TMP}"
    rm -f "${PROTO_TMP}"
    "${FDISK_BIN}" -F "${IMG_PATH}"
    "${DISKLABEL_BIN}" -M zaurus -m -F "${IMG_PATH}" | sed -n '/partitions:/,$p'
    echo "Running deep preflight validation on generated build..."
    ZAURUS_PROFILE="${PROFILE}" ZAURUS_PREFLIGHT_IMAGE="$IMG_PATH" \
        python3 "${ROOT_DIR}/tests/deep_test_runner.py" --preflight
    if [[ ${TRIAL_BUILD:-0} == 1 ]]; then
        echo "Trial passed. Removing temporary image."
    else
        mv -f "$IMG_PATH" "$FINAL_IMG"
        echo "=== Bootable CF image successfully built at: $FINAL_IMG ==="
    fi
else
    echo "Notice: nbmakefs not found. Run ./scripts/04_build_tools.sh first."
    exit 1
fi
