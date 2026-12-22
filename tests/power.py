"""Headless Settings/idle smoke test; guest time and files live in a snapshot."""
import os
import re
import tempfile
import time
from pathlib import Path

from tests import profile
from tests.framework import QemuVM


def exercise(vm, monitor):
    def command(cmd):
        ok, text = vm.exec_command(cmd, timeout=30)
        if not ok:
            raise RuntimeError(text)
        return text

    def key(name, delay=0.18):
        os.write(monitor, f"sendkey {name} 100\n".encode())
        time.sleep(delay)

    def guest_hour():
        log = command("date +%H")
        found = re.search(r"(?m)^(\d\d)$", log)
        if not found:
            raise RuntimeError(log)
        return int(found[1])

    command("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done")
    time.sleep(2)
    key("5", 3)
    command("ps ax | grep pda; tail -5 /var/log/pdagui.log")
    command("until pgrep -x '(.*/)?pda_settings' >/dev/null; do sleep 1; done")
    before = guest_hour()
    for _ in range(6):
        key("right")
        key("left")
    key("right", 2.5)
    if guest_hour() != (before + 1) % 24:
        raise RuntimeError("delayed clock edit failed")
    # Settings shows Lid and Sleep only with the STR button sysctl.
    steps = 6 if re.search(r"(?m)^STR_AVAILABLE$", command(
        "sysctl -n hw.str.button >/dev/null 2>&1 && echo STR_AVAILABLE || :")) else 4
    for _ in range(steps):
        key("up", 0.35)
    key("left", 1)
    log = command("grep '^battery_eco' /etc/pda_idle.conf")
    if not re.search(r"(?m)^battery_eco\s*=\s*0$", log):
        raise RuntimeError(log)
    key("right", 1)
    key("right", 1)
    log = command("grep '^battery_eco' /etc/pda_idle.conf")
    if not re.search(r"(?m)^battery_eco\s*=\s*2$", log):
        raise RuntimeError(log)
    key("left", 1)
    for _ in range(steps):
        key("down", 0.35)
    key("left")
    key("q", 2)
    if guest_hour() != before:
        raise RuntimeError("clock edit on exit failed")
    log = command("grep '^battery_eco' /etc/pda_idle.conf; tail -4 /var/log/pda_idle.log")
    if not re.search(r"(?m)^battery_eco\s*=\s*1$", log) or "settings read again" not in log:
        raise RuntimeError(log)
    # Force short screen timers, but never shut down this VM.
    command("printf 'dim_after=2\\nbacklight_off_after=4\\npoweroff_after=0\\n' >/etc/pda_idle.conf;"
            " pkill -HUP -x '(.*/)?pda_idle'")
    time.sleep(6)
    prop = "DISPLAY=:0 /usr/X11R7/bin/xprop -root _PDA_BACKLIGHT_OFF"
    log = command(prop + "; pda-power")
    if "CARDINAL) = 1" not in log or "Display policy off" not in log:
        raise RuntimeError(log)
    key("shift", 1)
    log = command(prop)
    if "CARDINAL) = 0" not in log:
        raise RuntimeError(log)
    log = command("tail -8 /var/log/pda_idle.log")
    if "backlight off" not in log or "backlight restored" not in log:
        raise RuntimeError(log)


    # Prove a restored session comes from disk by restarting X after each save.
    def restart_desktop():
        command("n=$(grep -c 'pda_home drawn' /var/run/boottime.txt); "
                      "pkill -x '(.*/)?Xorg|(.*/)?X'; "
                      "until [ $(grep -c 'pda_home drawn' /var/run/boottime.txt) -gt $n ]; "
                      "do sleep 1; done")
        time.sleep(1)

    def expect(cmd, pattern):
        text = command(cmd)
        if not re.search(pattern, text, re.MULTILINE):
            raise RuntimeError(text)

    report = command("ENV=/etc/pda-ksh /bin/sh /usr/bin/pda-power")
    if "bind: not found" in report or "Uptime (awake)" not in report:
        raise RuntimeError(report)
    expect("ENV=/etc/pda-ksh /bin/ksh -ic 'bind'", r"^\^I = complete-list")
    command("printf 'dim_after=0\\nbacklight_off_after=0\\npoweroff_after=0\\n' >/etc/pda_idle.conf;"
            " pkill -HUP -x '(.*/)?pda_idle'")
    expect("echo 3 >/var/run/pda_position; sleep 3; pda-power", "^Display policy off +Lid closed")
    expect("echo 0 >/var/run/pda_position; sleep 2; pda-power", "^Display policy on +Lid open")
    expect(prop, "CARDINAL\\) = 0")
    key("2", 2)
    key("2", 1)
    expect("pda-session save && pda-session show", r"^1 1\n/games/roms$")
    key("q", 1)
    command("echo /games >/tmp/pda-state/folder")
    restart_desktop()
    key("r", 2)
    expect("cat /tmp/pda-state/folder", "^/games/roms$")
    key("q", 1)
    key("3", 3)
    key("ctrl-t", 2)
    expect("pda-session save && pda-session show", "^2 2$")
    for _ in range(2):
        for k in ["ctrl-u", "e", "x", "i", "t", "ret"]:
            key(k)
        time.sleep(1)
    restart_desktop()
    key("r", 3)
    expect("tmux -L pda list-windows", "^2: ksh")
    for _ in range(2):
        for k in ["ctrl-u", "e", "x", "i", "t", "ret"]:
            key(k)
        time.sleep(1)

    if profile.PUBLIC:
        # Public profile has Freedoom followed by the bundled test ROM.
        key("1", 2)
        key("down")
        key("ret", 5)
        expect("echo 3 >/var/run/pda_position; sleep 3; pda-power log", ",3,off,")
        expect("ps ax | grep nes", r"^\s*\d+\s+\S+\s+T\S*\s+\S+ nes /games/roms/")
        expect("echo 2 >/var/run/pda_position; sleep 2; pda-power log", ",2,on,")
        expect("ps ax | grep nes", r"^\s*\d+\s+\S+\s+[^T\s]\S*\s+\S+ nes /games/roms/")
        command("echo 0 >/var/run/pda_position")
        key("q", 2)
        key("q", 1)

    # Exercise shutdown export in this disposable VM. Keep the FAT mounted
    # for verification and avoid writing synthetic rows into the live log.
    command("sed '/^load_rc_config/,$d' /etc/rc.d/exchange >/tmp/power-rc")
    expect("(. /tmp/power-rc; umount() { :; }; exchange_stop); "
           "d=$(cat /var/run/exchange.logdir); grep '^uptime_s' $d/power.csv && "
           "grep '^Uptime' $d/battery.txt && pda-session show", r"^Uptime .*Sampled on battery")
    expect("pda-session show", "^0 1$" if profile.PUBLIC else "^2 1$")
    command("mkdir /tmp/sample; sed 's|^dir=.*|dir=/tmp/sample|' /usr/bin/pda-power >/tmp/report")
    command("awk 'BEGIN {for (i=0;i<=10;i++) print 60+i*60 \",\" 60+i*60 \",0,\" 90-int(i/5) \",3,off,0,0,0,0,0\"}' "
            ">/tmp/sample/power.csv")
    expect("sh /tmp/report", r"^Recent drain ~12\.0 percentage points/h")
    expect("echo '720,1328,0,85,0,on,0,0,0,0,0' >>/tmp/sample/power.csv; sh /tmp/report",
           "^Drain needs")
    expect("echo '780,1388,1,85,0,on,0,0,0,0,0' >>/tmp/sample/power.csv; sh /tmp/report",
           "^Drain needs")

    # A stale APM value after RTC wake used to imply 64 points/h awake.
    command("echo '1,Lid,14400,80000000,16,100,53,1' >/tmp/sample/sleep.csv; "
            "echo '58,100,0,100,3,off,215,0,0,0,0' >/tmp/sample/power.csv; "
            "awk 'BEGIN {for(i=0;i<=14;i++) print 136+i*60 \",\" 14578+i*60 "
            "\",0,\" (i ? 38 : 53) \",3,off,188,0,0,0,0\"}' >>/tmp/sample/power.csv")
    report = command("sh /tmp/report")
    if "Drain needs" not in report or "Cached APM 100% -> 53%" not in report or "points/h" in report:
        raise AssertionError(report)


if __name__ == "__main__":
    out = profile.report_dir() / "power.log"
    print(out, flush=True)
    with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
        path = Path(tmp) / "keys"
        os.mkfifo(str(path) + ".in")
        os.mkfifo(str(path) + ".out")
        monitor = os.open(str(path) + ".in", os.O_RDWR | os.O_NONBLOCK)
        vm = QemuVM(extra_args=["-rotate", "90", "-monitor", f"pipe:{path}"])
        try:
            vm.start()
            if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=90)[0]:
                raise RuntimeError("boot timed out")
            exercise(vm, monitor)
            print("Settings, Eco, screen timers, power log and desktop restore passed")
        finally:
            vm.stop()
            os.close(monitor)
            out.write_text(vm.get_output_text())
