"""Exercise the experimental PSPR vector on spitz, using a disposable CF snapshot."""
import hashlib
import json
import os
import re
import tempfile
import struct
from pathlib import Path

from tests.framework import QemuVM

OUT = Path("build/str")
KERNEL = OUT / "netbsd-ZAURUS_QEMU_STR"


def check(condition, detail):
    if not condition:
        raise RuntimeError(detail)


def exercise(vm, monitor):
    def run(cmd, timeout=35):
        ok, log = vm.exec_command(cmd, timeout=timeout)
        print(log, flush=True)
        check(ok, log)
        return log

    def state(log, **expected):
        values = {k: int(v) for k, v in re.findall(r"(?m)^hw\.str\.(\w+) = (-?\d+)$", log)}
        for k, v in dict(phase=0, frozen=0, **expected).items():
            check(values.get(k) == v, (k, v, values))
        return values

    def pid():
        return re.search(r"(?m)^\d+$", run("pgrep -x '(.*/)?pda_home'"))[0]

    run("until grep -q 'pda_home drawn' /var/run/boottime.txt; do sleep 1; done")
    home = pid()
    bad = run("sysctl -w hw.str.request=5; sysctl hw.str")
    check("Invalid argument" in bad, bad)
    state(bad, attempts=0, cycles=0)
    for i, mode in enumerate((4, 1, 2), 1):
        state(run(f"sysctl -w hw.str.request={mode}; sysctl hw.str"),
              attempts=i, cycles=0, resumed=0, failed_phase=1 if mode==4 else 0, result=87 if mode == 4 else 0)
    run("dd if=/dev/urandom of=/tmp/str.bin bs=4096 count=128; "
        "cp /tmp/str.bin /var/tmp/str.bin; sum=$(cksum </tmp/str.bin)")
    log = run("i=0; while [ $i -lt 30 ]; do sysctl -w hw.str.request=3 || break; "
              "echo ticks=$(sysctl -n hw.str.ticks); i=$((i+1)); done; sysctl hw.str", 140)
    values = state(log, cycles=30, attempts=33, resumed=1, failed_phase=0, wake=8, result=0, elapsed=1)
    ticks = list(map(int, re.findall(r"(?m)^ticks=(\d+)$", log)))
    check(len(ticks) == 30 and min(ticks) >= 3250000, ticks)
    check(log.count("machine entered Standby mode") == 30, "missing CP14 standby")
    check(home == pid(), "pda_home restarted")
    log = run('test -s /tmp/str.bin && test "$sum" = "$(cksum </tmp/str.bin)" && '
              'cmp /tmp/str.bin /var/tmp/str.bin && cp /tmp/str.bin /var/tmp/after && '
              'sync && cmp /tmp/str.bin /var/tmp/after && echo DATA_OK')
    check(re.search(r"(?m)^DATA_OK$", log), log)
    stats = run("vmstat 1 2")
    check(len(re.findall(r"(?m)^ *\d+ +\d+ +\d+ ", stats)) == 2, stats)
    os.write(monitor, b"sendkey 5 100\n")
    run("until pgrep -x '(.*/)?pda_settings' >/dev/null; do sleep 1; done")
    os.write(monitor, b"sendkey q 100\n")
    run("while pgrep -x '(.*/)?pda_settings' >/dev/null; do sleep 1; done")
    log = run("export DISPLAY=:0 SDL_VIDEODRIVER=x11; sdl2-selftest; sdl12-selftest", 90)
    for version in ("SDL2", "SDL1.2"):
        check(version + " OK video=x11 640x480" in log and log.count("audio=netbsd") >= 2, log)
    pcm = Path(vm.audio_wav).read_bytes()[44:]
    audible = sum(max(abs(l), abs(r)) > 100 for l, r in
                  struct.iter_unpack("<hh", pcm[:len(pcm) // 4 * 4]))
    check(audible > 44100 * 0.30, f"only {audible} audible frames")
    return dict(audible_frames=audible, kernel_sha256=hashlib.sha256(KERNEL.read_bytes()).hexdigest(),
                state=values, ticks=ticks, home_pid=home, data_bytes=524288,
                checks=["rollback", "PMF", "context", "CP14", "CF", "vmstat",
                        "Settings", "SDL2", "SDL1.2"])


def main():
    check(KERNEL.is_file(), "Run make kernels-str first")
    with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
        path = tmp + "/monitor"
        for suffix in (".in", ".out"):
            os.mkfifo(path + suffix)
        monitor = os.open(path + ".in", os.O_RDWR | os.O_NONBLOCK)
        reader = os.open(path + ".out", os.O_RDWR | os.O_NONBLOCK)
        vm = QemuVM(kernel_path=str(KERNEL.resolve()),
                    extra_args=["-rotate", "90", "-monitor", "pipe:" + path])
        try:
            vm.start()
            check(vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=70)[0], "boot timeout")
            check("ZAURUS_QEMU_STR" in vm.get_output_text(), "wrong kernel")
            report = exercise(vm, monitor)
            (OUT / "test.json").write_text(json.dumps(report, indent=2) + "\n")
            print("PASS", report)
        finally:
            print(vm.get_output_text()[-600:])
            vm.stop()
            os.close(reader)
            os.close(monitor)


if __name__ == "__main__":
    main()
