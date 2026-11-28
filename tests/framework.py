"""
QEMU VM Automation and Testing Framework for NetBSD Zaurus OS.
Provides safe subprocess management, non-blocking asynchronous output capture,
pattern matching with timeouts, and clean teardown.
"""

import os
import re
import sys
import time
import errno
import select
import signal
import threading
import subprocess
from pathlib import Path
from typing import Optional, List, Tuple, Pattern
from tests import profile


class QemuVM:
    """Manages the lifecycle of a QEMU virtual machine for automated testing."""

    def __init__(
        self,
        qemu_bin: Optional[str] = None,
        machine: str = "spitz",
        memory: str = "64M",
        kernel_path: Optional[str] = None,
        drive_path: Optional[str] = None,
        drive_interface: str = "ide",
        extra_args: Optional[List[str]] = None,
        cwd: Optional[str] = None,
    ):
        self.root_dir = Path(cwd or Path(__file__).resolve().parent.parent)
        self.qemu_bin = qemu_bin or self._find_qemu_bin()
        self.machine = machine
        self.memory = memory
        self.kernel_path = kernel_path or str(self.root_dir / "build" / "kernels" / "netbsd-ZAURUS_QEMU")
        self.drive_path = drive_path or str(profile.IMAGE)
        self.drive_interface = drive_interface
        self.extra_args = extra_args or []
        self.audio_wav = str(self.root_dir / "build" / "diag" / f"qemu-audio-{os.getpid()}-{id(self)}.wav")
        os.makedirs(os.path.dirname(self.audio_wav), exist_ok=True)

        self.proc: Optional[subprocess.Popen] = None
        self.output_lines: List[str] = []
        self.partial_line: str = ""
        self._output_lock = threading.Lock()
        self._reader_thread: Optional[threading.Thread] = None
        self._stop_reader = threading.Event()

    def _find_qemu_bin(self) -> str:
        local_qemu = self.root_dir / "tools" / "qemu-8.2.2" / "build" / "qemu-system-arm"
        if local_qemu.is_file() and os.access(str(local_qemu), os.X_OK):
            return str(local_qemu)

        for candidate in ["qemu-system-arm"]:
            for path_dir in os.environ.get("PATH", "").split(os.pathsep):
                cand_path = Path(path_dir) / candidate
                if cand_path.is_file() and os.access(str(cand_path), os.X_OK):
                    return str(cand_path)

        raise FileNotFoundError(
            f"qemu-system-arm not found at {local_qemu} or in PATH. "
            "Please run scripts/00_setup_qemu.sh first."
        )

    def build_cmd(self) -> List[str]:
        cmd = [
            self.qemu_bin,
            "-M", self.machine,
            "-m", self.memory,
            "-display", "none",
            "-serial", "stdio",
        ]

        if self.kernel_path and Path(self.kernel_path).exists():
            cmd.extend(["-kernel", self.kernel_path])

        if self.drive_path and Path(self.drive_path).exists():
            cmd.extend(["-drive", f"file={self.drive_path},if={self.drive_interface},format=raw,snapshot=on,file.locking=off"])

        sd_img = self.root_dir / "images" / "zaurus_sd.img"
        if sd_img.exists():
            cmd.extend(["-drive", f"file={sd_img},if=sd,format=raw,snapshot=on,file.locking=off"])

        # The emulated WM8750 needs a host audio backend that consumes samples,
        # otherwise writes to /dev/audio in the guest block forever ("none" does
        # not consume them). The guest's sound is recorded to self.audio_wav.
        if "-audiodev" not in self.extra_args:
            cmd.extend(["-audiodev", f"wav,id=snd0,path={self.audio_wav}", "-machine", "audiodev=snd0"])
        cmd.extend(self.extra_args)
        return cmd

    def start(self):
        """Starts the QEMU process and launches background stdout reader."""
        if self.proc is not None:
            raise RuntimeError("QEMU VM is already running.")

        cmd = self.build_cmd()
        self.output_lines = []
        self.partial_line = ""
        self._stop_reader.clear()

        self.proc = subprocess.Popen(
            cmd,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            bufsize=0,
            preexec_fn=os.setsid,
        )

        self._reader_thread = threading.Thread(target=self._reader_loop, daemon=True)
        self._reader_thread.start()

    # In QEMU spitz a large share of boots stall forever with the CPU idle:
    # most often right after "uhub0" (before "atabus0 at wdc0"), sometimes later
    # during rc (lost PCMCIA/microdrive interrupt, independent of the console
    # type). A healthy boot never goes silent for more than a few seconds
    # before the shell prompt.
    BOOT_DONE_PATTERN = r"zaurus-c860#"

    def start_with_retry(self, max_attempts: int = 4, stall_timeout: float = 15.0,
                         boot_timeout: float = 120.0) -> int:
        """Starts QEMU and restarts it if the serial output stops changing before
        the root shell prompt. Only usable with a serial-console kernel.
        Returns the attempt number that succeeded."""
        regex = re.compile(self.BOOT_DONE_PATTERN)
        for attempt in range(1, max_attempts + 1):
            self.start()
            deadline = time.time() + boot_timeout
            last_text, last_change = "", time.time()
            while time.time() < deadline:
                time.sleep(0.5)
                text = self.get_output_text()
                if regex.search(text):
                    self.boot_attempts = attempt
                    return attempt
                if text != last_text:
                    last_text, last_change = text, time.time()
                elif time.time() - last_change > stall_timeout:
                    break
            tail = last_text.splitlines()[-1] if last_text else ""
            print(f"[framework] boot stalled after {tail!r} (attempt {attempt}/{max_attempts}), restarting QEMU",
                  file=sys.stderr)
            self.stop()
        raise RuntimeError(f"QEMU boot did not reach '{self.BOOT_DONE_PATTERN}' in {max_attempts} attempts")

    def _reader_loop(self):
        """Continuously reads bytes from stdout and appends decoded lines."""
        assert self.proc is not None and self.proc.stdout is not None
        fd = self.proc.stdout.fileno()

        while not self._stop_reader.is_set():
            try:
                r, _, _ = select.select([fd], [], [], 0.05)
                if not r:
                    if self.proc.poll() is not None:
                        break
                    continue

                chunk = os.read(fd, 4096)
                if not chunk:
                    if self.proc.poll() is not None:
                        break
                    time.sleep(0.01)
                    continue

                text = chunk.decode("latin1", errors="replace")
                with self._output_lock:
                    self.partial_line += text
                    while "\n" in self.partial_line:
                        line, self.partial_line = self.partial_line.split("\n", 1)
                        line_clean = line.rstrip("\r")
                        self.output_lines.append(line_clean)
            except (BlockingIOError, InterruptedError):
                continue
            except OSError as e:
                if self._stop_reader.is_set() or (self.proc and self.proc.poll() is not None):
                    break
                time.sleep(0.01)
                continue
            except Exception:
                if self._stop_reader.is_set() or (self.proc and self.proc.poll() is not None):
                    break
                time.sleep(0.01)
                continue

        # Drain any remaining buffered bytes upon process exit
        try:
            while True:
                r, _, _ = select.select([fd], [], [], 0.02)
                if not r:
                    break
                chunk = os.read(fd, 4096)
                if not chunk:
                    break
                text = chunk.decode("latin1", errors="replace")
                with self._output_lock:
                    self.partial_line += text
                    while "\n" in self.partial_line:
                        line, self.partial_line = self.partial_line.split("\n", 1)
                        line_clean = line.rstrip("\r")
                        self.output_lines.append(line_clean)
        except Exception:
            pass

        with self._output_lock:
            if self.partial_line:
                self.output_lines.append(self.partial_line.rstrip("\r"))
                self.partial_line = ""

    def get_output(self) -> List[str]:
        """Returns a snapshot copy of captured output lines."""
        with self._output_lock:
            lines = list(self.output_lines)
            if self.partial_line:
                lines.append(self.partial_line.rstrip("\r"))
            return lines

    def get_output_text(self) -> str:
        """Returns the full output as a single string."""
        with self._output_lock:
            text = "\n".join(self.output_lines)
            if self.partial_line:
                if text:
                    text += "\n"
                text += self.partial_line.rstrip("\r")
            return text

    def wait_for_pattern(
        self, pattern: str, timeout: float = 15.0, start_idx: int = 0
    ) -> Tuple[bool, Optional[str], int]:
        """
        Polls captured lines until a line matching `pattern` (regex or substring) is found.
        Returns (matched, matched_line, line_index).
        """
        start_idx = max(0, start_idx)
        regex: Pattern = re.compile(pattern)
        deadline = time.time() + timeout

        while time.time() < deadline:
            with self._output_lock:
                current_lines = list(self.output_lines[start_idx:])
                partial = self.partial_line.rstrip("\r")

            for i, line in enumerate(current_lines):
                if regex.search(line):
                    return True, line, start_idx + i

            if partial and regex.search(partial):
                with self._output_lock:
                    if regex.search(self.partial_line):
                        self.output_lines.append(self.partial_line.rstrip("\r"))
                        self.partial_line = ""
                        return True, partial, len(self.output_lines) - 1

            if self.proc and self.proc.poll() is not None:
                # Process exited prematurely
                time.sleep(0.05)
                with self._output_lock:
                    for i, line in enumerate(self.output_lines[start_idx:]):
                        if regex.search(line):
                            return True, line, start_idx + i
                    if self.partial_line and regex.search(self.partial_line):
                        self.output_lines.append(self.partial_line.rstrip("\r"))
                        self.partial_line = ""
                        return True, partial, len(self.output_lines) - 1
                return False, None, -1

            time.sleep(0.05)

        return False, None, -1

    def send_input(self, data: str):
        """Sends keystrokes or input text into QEMU stdin with pacing to avoid FIFO drops."""
        if self.proc and self.proc.stdin and self.proc.poll() is None:
            for ch in data:
                self.proc.stdin.write(ch.encode("utf-8"))
                self.proc.stdin.flush()
                time.sleep(0.02)

    def exec_command(self, cmd: str, timeout: float = 15.0) -> Tuple[bool, str]:
        """
        Executes a shell command and waits for a unique end marker it prints.
        (Waiting for the next zaurus-c860# prompt is racy under host load: a late
        prompt from the previous command ends the wait early.)
        Returns (success, command_output_string).
        """
        self._cmd_seq = getattr(self, "_cmd_seq", 0) + 1
        marker = f"__QA_DONE_{self._cmd_seq}__"
        with self._output_lock:
            # Drain partial line into output_lines so start_idx is strictly after previous prompt
            if self.partial_line:
                self.output_lines.append(self.partial_line.rstrip("\r"))
                self.partial_line = ""
            start_idx = len(self.output_lines)

        # The quotes split the marker in the echoed command line, so only the output matches
        self.send_input(f"{cmd}; echo '__QA_DONE_'{self._cmd_seq}'__'\n")
        ok, _, end_idx = self.wait_for_pattern(rf"^{marker}", timeout=timeout, start_idx=start_idx)
        with self._output_lock:
            lines = self.output_lines[start_idx:end_idx if ok else None]
            text = "\n".join(lines)
        return ok, text


    def stop(self, timeout: float = 3.0):
        """Gracefully stops QEMU, killing it if it doesn't exit within timeout."""
        self._stop_reader.set()
        if self.proc is None:
            return

        if self.proc.poll() is None:
            try:
                self.proc.kill()
                self.proc.wait(timeout=2.0)
            except Exception:
                pass

        if self.proc.stdin:
            try:
                self.proc.stdin.close()
            except Exception:
                pass

        if self.proc.stdout:
            try:
                self.proc.stdout.close()
            except Exception:
                pass

        self.proc = None
        if not os.environ.get("QEMU_KEEP_AUDIO"):
            try:
                os.remove(self.audio_wav)
            except OSError:
                pass
        if self._reader_thread and self._reader_thread.is_alive():
            self._reader_thread.join(timeout=1.0)
        time.sleep(0.3)

    def __enter__(self):
        self.start()
        return self

    def __exit__(self, exc_type, exc_val, exc_tb):
        self.stop()
