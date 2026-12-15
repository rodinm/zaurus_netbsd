"""Strict spitz boot/idle check. No retries, one persistent final session."""
import argparse
import re
import socket
import tempfile
import time
from pathlib import Path

from tests import profile
from tests.framework import QemuVM


def registers(path):
    with socket.socket(socket.AF_UNIX) as monitor:
        monitor.settimeout(2)
        monitor.connect(str(path))
        monitor.sendall(b"xp /8wx 0x40a00000\nxp /6wx 0x40d00000\ninfo registers\n")
        result = b""
        while result.count(b"(qemu)") < 4 and len(result) < 65536:
            part = monitor.recv(4096)
            if not part:
                break
            result += part
        return result


def run(n, minutes, out):
    with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
        path = Path(tmp) / "monitor"
        vm = QemuVM(extra_args=["-monitor", f"unix:{path},server=on,wait=off"])
        vm.audio_wav = str(Path(tmp) / "audio.wav")
        vm.start()
        try:
            if not vm.wait_for_pattern(vm.BOOT_DONE_PATTERN, timeout=90)[0]:
                raise RuntimeError(f"boot {n} did not reach the shell")
            print(f"boot {n} OK", flush=True)
            if not minutes:
                return
            ok, log = vm.exec_command(
                "until pgrep -x '(.*/)?pda_home' >/dev/null; do sleep 1; done", timeout=45)
            if not ok:
                raise RuntimeError(f"desktop did not start: {log}")
            start = time.monotonic()
            previous = None
            for minute in range(minutes + 1):
                time.sleep(max(0, start + 60 * minute - time.monotonic()))
                ok, log = vm.exec_command("pgrep -x '(.*/)?pda_home'  >/dev/null && date +%s", timeout=10)
                stamp = re.search(r"(?m)^([0-9]{9,})\s*$", log)
                if not ok or not stamp or (previous is not None and int(stamp[1]) <= previous):
                    raise RuntimeError(f"desktop or clock stalled at minute {minute}: {log}")
                previous = int(stamp[1])
                print(f"minute {minute}: {previous}", flush=True)
        except Exception:
            try:
                (out / "monitor.txt").write_bytes(registers(path))
            except OSError as error:
                print(error)
            raise
        finally:
            vm.stop()
            (out / f"boot-{n:02}.log").write_text(vm.get_output_text())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--boots", type=int, default=30)
    parser.add_argument("--minutes", type=int, default=10)
    args = parser.parse_args()
    if args.boots < 1 or args.minutes < 0:
        parser.error("need at least one boot and non-negative idle minutes")
    out = profile.report_dir()
    print(out, flush=True)
    for n in range(1, args.boots + 1):
        run(n, args.minutes if n == args.boots else 0, out)
