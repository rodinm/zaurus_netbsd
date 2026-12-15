"""Run the boot suite on a second VM after observing the physical resume PC."""
import os
import re
import tempfile
import time
import unittest
from pathlib import Path

from tests import test_qemu_boot as base
from tests.str import KERNEL, OUT, check


class STR(base.TestZaurusQemuBoot):
    @classmethod
    def setUpClass(cls):
        cls.root_dir = Path.cwd()
        cls.cf_img = base.profile.IMAGE
        cls.kernel_serial = KERNEL.resolve()
        cls.kernel_c860 = OUT / "netbsd-ZAURUS_C860_STR"
        check(cls.kernel_serial.is_file(), "Run make kernels-str first")
        tmp = tempfile.TemporaryDirectory(dir="/tmp")
        cls.addClassCleanup(tmp.cleanup)
        path = tmp.name + "/monitor"
        for suffix in (".in", ".out"):
            os.mkfifo(path + suffix)
        writer = os.open(path + ".in", os.O_RDWR | os.O_NONBLOCK)
        cls.addClassCleanup(os.close, writer)
        reader = os.open(path + ".out", os.O_RDWR | os.O_NONBLOCK)
        cls.addClassCleanup(os.close, reader)
        cls.vm = base.QemuVM(kernel_path=str(cls.kernel_serial), drive_path=str(cls.cf_img),
                             extra_args=["-monitor", "pipe:" + path])
        cls.addClassCleanup(cls.vm.stop)
        cls.vm.start()
        check(cls.vm.wait_for_pattern(cls.vm.BOOT_DONE_PATTERN, timeout=70)[0], "boot timeout")

        def sample():
            os.write(writer, b"xp /4wx 0x40f00000\ninfo registers\n")
            time.sleep(0.15)
            try:
                data = os.read(reader, 65536).decode(errors="replace")
            except BlockingIOError:
                return None
            pm = re.search(r"40f00000: 0x\w+ 0x(\w+) 0x(\w+)", data)
            pc = re.search(r"R15=([\da-fA-F]+)", data)
            if pm and pc:
                return tuple(int(x, 16) for x in (*pm.groups(), pc[1]))
            return None

        cls.vm.send_input("sysctl -w hw.str.request=3\n")
        for _ in range(15):
            snap = sample()
            if snap and snap[0] == 8 and snap[1]:
                break
        else:
            raise RuntimeError("no PSPR vector observed during standby")
        _, vector, pc = snap
        check(vector <= pc < vector + 32, snap)
        print(f"Standby PSPR={vector:#x}, PC={pc:#x}", flush=True)
        check(cls.vm.wait_for_pattern(r"hw.str.request: 0 -> 3", timeout=10)[0], "resume failed")
        ok, out = cls.vm.exec_command("sysctl hw.str")
        check(ok and "hw.str.cycles = 1" in out and
              f"hw.str.vector = {vector - 2**32}" in out, out)
        after = sample()
        check(after and after[:2] == (0, 0), after)

    def test_05_kernel_is_built_from_config(self):
        self.assertIn("(ZAURUS_QEMU_STR)", self.vm.get_output_text())


if __name__ == "__main__":
    unittest.main(verbosity=2)
