"""
Test suite for validating NetBSD 10.2 bootability and hardware recognition on Sharp Zaurus in QEMU.
"""

import os
import struct
import re
import unittest
from pathlib import Path
from tests.framework import QemuVM
from tests import profile


class TestZaurusQemuBoot(unittest.TestCase):
    """Automated integration tests for NetBSD / Zaurus QEMU image."""

    def recorded_pcm(self):
        # QEMU's WAV backend writes a fixed 44-byte header and finalizes
        # its lengths only on close. Read the samples even while it runs.
        data = Path(self.vm.audio_wav).read_bytes()
        self.assertEqual(data[:4], b"RIFF")
        self.assertEqual(data[36:40], b"data")
        return data[44:]

    def wav_written_since(self, previous):
        # Each codec reopen may truncate and rewrite the file, even if the
        # replacement is *larger*. Never subtract unrelated recordings.
        current = self.recorded_pcm()
        return len(current) - len(previous) if current.startswith(previous) else len(current)

    @classmethod
    def setUpClass(cls):
        cls.root_dir = Path(__file__).resolve().parent.parent
        cls.cf_img = profile.IMAGE
        cls.kernel_serial = cls.root_dir / "build" / "kernels" / "netbsd-ZAURUS_QEMU"
        cls.kernel_c860 = cls.root_dir / "build" / "kernels" / "netbsd-ZAURUS_C860"
        # Start persistent VM for session testing
        cls.vm = QemuVM(kernel_path=str(cls.kernel_serial), drive_path=str(cls.cf_img))
        cls.vm.start_with_retry()

    @classmethod
    def tearDownClass(cls):
        if hasattr(cls, "vm") and cls.vm:
            cls.vm.stop()

    def test_01_environment_and_artifacts(self):
        """Verify QEMU binary, machine support, kernel files, and CF image exist."""
        self.assertTrue(os.path.exists(self.vm.qemu_bin), f"QEMU binary not found: {self.vm.qemu_bin}")

        # Check machine support
        cmd = [self.vm.qemu_bin, "-M", "help"]
        import subprocess
        res = subprocess.run(cmd, capture_output=True, text=True)
        self.assertIn("spitz", res.stdout, "QEMU does not support 'spitz' machine (PXA270)!")

        # Check CF image
        self.assertTrue(self.cf_img.is_file(), f"Disk image not found: {self.cf_img}")
        img_size_mb = self.cf_img.stat().st_size / (1024 * 1024)
        self.assertGreaterEqual(img_size_mb, 1800, f"Image size is unexpectedly small: {img_size_mb} MB")

        # Check kernels
        self.assertTrue(self.kernel_serial.is_file(), f"Kernel netbsd-ZAURUS_QEMU not found: {self.kernel_serial}")
        self.assertTrue(self.kernel_c860.is_file(), f"Kernel netbsd-ZAURUS_C860 not found: {self.kernel_c860}")

    def test_02_kernel_early_boot(self):
        """Verify kernel boots, reports NetBSD 10.2 banner, PXA270 CPU, 64M RAM, and serial console."""
        # Check NetBSD banner
        ok, line, _ = self.vm.wait_for_pattern(r"NetBSD 10\.\d", timeout=15.0)
        self.assertTrue(ok, f"NetBSD 10.x banner not detected! Output:\n{self.vm.get_output_text()}")

        # Check CPU detection
        ok, line, _ = self.vm.wait_for_pattern(r"cpu0.*PXA27x.*XScale", timeout=8.0)
        self.assertTrue(ok, "PXA27x XScale CPU not recognized by kernel!")

        # Check RAM configuration (64MB)
        ok, line, _ = self.vm.wait_for_pattern(r"total memory = 65536 KB", timeout=8.0)
        self.assertTrue(ok, "Total memory 64MB not recognized!")

        # Check Serial Console
        ok, line, _ = self.vm.wait_for_pattern(r"com0: console", timeout=8.0)
        self.assertTrue(ok, "com0 serial console not active!")

    def test_03_hardware_and_storage_subsystem(self):
        """Verify PCMCIA, IDE controller, and 1.9GB CF card drive attach."""
        # Check PCMCIA bus
        ok, line, _ = self.vm.wait_for_pattern(r"pxapcic0 at pxaip0", timeout=15.0)
        self.assertTrue(ok, f"pxapcic PCMCIA controller not detected! Output:\n{self.vm.get_output_text()}")

        # Check IDE interface on PCMCIA
        ok, line, _ = self.vm.wait_for_pattern(r"wdc0 at pcmcia", timeout=15.0)
        self.assertTrue(ok, f"wdc IDE controller on PCMCIA bus not found! Output:\n{self.vm.get_output_text()}")

        # Check CF card disk attach
        ok, line, _ = self.vm.wait_for_pattern(r"wd0 at atabus0", timeout=30.0)
        self.assertTrue(ok, f"wd0 at atabus0 not found! Output:\n{self.vm.get_output_text()}")

        ok, line, _ = self.vm.wait_for_pattern(r"wd0: <QEMU HARDDISK>", timeout=15.0)
        self.assertTrue(ok, f"wd0: <QEMU HARDDISK> model not detected! Output:\n{self.vm.get_output_text()}")

        # Check disk capacity / geometry
        ok, line, _ = self.vm.wait_for_pattern(r"wd0:.*1800 MB", timeout=15.0)
        self.assertTrue(ok, f"wd0 reported incorrect capacity (expected ~1800 MB)! Output:\n{self.vm.get_output_text()}")

    def test_04_multitasking_and_user_space_boot(self):
        """Verify root mount on wd0a, init, /etc/rc execution, hostname, and root shell prompt."""
        # Check root device selection
        ok, line, idx = self.vm.wait_for_pattern(r"root on wd0a", timeout=25.0)
        self.assertTrue(ok, f"Root not mounted on wd0a! Output:\n{self.vm.get_output_text()}")

        # The root type comes from the kernel config ("type ffs"); the kernel only
        # prints "root file system type" when it detects it, so it is not checked here.

        # /etc/rc runs (rc.d/sysctl; fsck_root and network are order-only stubs, scripts/lib/trim_rcd.py)
        ok, line, idx = self.vm.wait_for_pattern(r"Setting sysctl variables", timeout=20.0, start_idx=idx)
        self.assertTrue(ok, f"/etc/rc did not run rc.d/sysctl! Output:\n{self.vm.get_output_text()}")

        # Check constty multi-user prompt or autologin welcome banner
        ok, line, idx = self.vm.wait_for_pattern(r"(NetBSD/zaurus.*constty|Welcome to NetBSD)", timeout=20.0, start_idx=idx)
        self.assertTrue(ok, f"Did not reach constty login prompt! Output:\n{self.vm.get_output_text()}")

        # Check shell prompt (the host name comes from /etc/sysctl.conf)
        ok, line, _ = self.vm.wait_for_pattern(r"zaurus-c860#", timeout=15.0, start_idx=idx)
        self.assertTrue(ok, f"Did not reach root shell prompt! Output:\n{self.vm.get_output_text()}")

    def test_05_kernel_is_built_from_config(self):
        """Verify the QEMU kernel is our ZAURUS_QEMU build (serial console, DDB symbols)."""
        ok, line, _ = self.vm.wait_for_pattern(r"NetBSD 10\.\d+ \(ZAURUS_QEMU\)", timeout=5.0)
        self.assertTrue(ok, "Kernel ident is not ZAURUS_QEMU")

    def test_05b_cf_layout_and_exchange_logs(self):
        """Verify root/swap from the MBR+disklabel layout and the per-boot log on the FAT partition."""
        ok, out = self.vm.exec_command("mount; swapctl -l; ls /exchange/logs", timeout=20.0)
        self.assertTrue(ok, f"command failed:\n{out}")
        self.assertIn("/dev/wd0a on / type ffs", out)
        self.assertIn("/dev/wd0e on /exchange type msdos", out)
        self.assertIn("/swap", out)      # swap file, made by zaurus_firstboot
        self.assertRegex(out, r"\b\d{4}-\d{8}-\d{4}\b", "no per-boot log folder in /exchange/logs")

    def test_05c_fast_boot(self):
        """Fast boot: only the kept rc.d scripts (no empty leftovers from the set specs), order-only
        stubs that rc skips, a time stamp after each in rc.log, X without GLX and started once,
        its compiled keymap cached."""
        ok, out = self.vm.exec_command(
            "echo RCD=$(ls /etc/rc.d | wc -l) EMPTY=$(find /etc/rc.d -type f -size 0 | wc -l) "
            "NOSTART=$(( $(ls /etc/rc.d | wc -l) - $(rcorder -s nostart /etc/rc.d/* 2>/dev/null | wc -l) )) "
            "PROCFS=$(grep -c '^procfs' /etc/fstab) "
            "STAMPS=$(grep -c '^[0-9]*\\.[0-9]* ' /var/run/rc.log) RCORDER=$(grep -ci rcorder: /var/run/rc.log); "
            "for i in $(seq 1 60); do [ -S /tmp/.X11-unix/X0 ] && break; sleep 1; done; sleep 2; "
            "echo XKM=$(ls /var/db/xkb/cache | wc -l) GLX=$(grep -c libglx /var/log/Xorg.0.log) "
            "XINIT=$(grep -c xinit /var/run/boottime.txt) "
            "POWERD=$(/etc/rc.d/powerd status | grep -c 'is running')", timeout=90.0)
        self.assertTrue(ok, out)
        got = {k: int(v) for k, v in re.findall(
            r"\b(RCD|EMPTY|NOSTART|PROCFS|STAMPS|RCORDER|XKM|GLX|XINIT|POWERD)=\s*(\d+)", out)}
        self.assertEqual(len(got), 10, out)
        self.assertEqual(got["RCD"], 32, f"rc.d should hold 21 scripts + 9 stubs + 2 placeholders:\n{out}")
        self.assertEqual(got["EMPTY"], 0, "empty rc.d files in the image")
        # 9 stubs + 2 placeholders; after the first boot zaurus_firstboot also stubs itself
        # and resize_disklabel/resize_root
        self.assertEqual(got["NOSTART"], 14, f"order-only stubs:\n{out}")
        self.assertEqual(got["PROCFS"], 0, "procfs still in /etc/fstab")
        self.assertGreater(got["STAMPS"], 18, "no boot time stamps in rc.log")
        self.assertEqual(got["XINIT"], 1, "X was started more than once (hung up at the end of /etc/rc?)")
        self.assertEqual(got["RCORDER"], 0, "rcorder complained")
        self.assertGreaterEqual(got["XKM"], 1, "xkbcomp cache is empty")
        self.assertEqual(got["GLX"], 0, "GLX was loaded")
        self.assertEqual(got["POWERD"], 1, "powerd (power key) is not running")

    def test_05d_system_summary(self):
        ok, out = self.vm.exec_command("uname -a; NO_COLOR=1 rettyfetch", timeout=20)
        self.assertTrue(ok, out)
        self.assertRegex(out, r"NetBSD 10\.2 \(ZAURUS_QEMU\) zaurus")
        self.assertIn("reTTYx  Z860  1.0.1", out)
        self.assertIn("QEMU spitz", out)
        self.assertRegex(out, r"Memory +\d+ / 64 MiB")
        self.assertRegex(out, r"Uptime +\d+h \d\dm")
        self.assertNotIn("Imageon", out)

    def test_06_xorg_and_fontconfig_environment(self):
        """Verify Xorg binary, font directories, and fontconfig configuration on installed rootfs."""
        import time
        time.sleep(0.5)
        self.vm.send_input("\n")
        time.sleep(0.3)

        # Verify Xorg version
        with self.vm._output_lock:
            start_idx = len(self.vm.output_lines)

        self.vm.send_input("Xorg -version\n")
        ok, line, idx = self.vm.wait_for_pattern(r"X\.Org X Server 1\.\d+", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"Xorg server binary not functional! Output:\n{self.vm.get_output_text()}")

        # Verify Fontconfig and fonts
        with self.vm._output_lock:
            start_idx = len(self.vm.output_lines)

        self.vm.send_input("ls /etc/fonts/fonts.conf /usr/X11R7/lib/X11/fonts/misc/fonts.dir\n")
        ok, line, _ = self.vm.wait_for_pattern(r"fonts\.conf", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"/etc/fonts/fonts.conf missing! Output:\n{self.vm.get_output_text()}")

        ok, line, _ = self.vm.wait_for_pattern(r"fonts\.dir", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"fonts.dir missing! Output:\n{self.vm.get_output_text()}")

    def test_07_nes_and_desktop_environment(self):
        """Verify NES emulator binary, NES ROMs, and PDA Home Dashboard config."""
        import time
        time.sleep(0.5)
        self.vm.send_input("\n")
        time.sleep(0.3)

        with self.vm._output_lock:
            start_idx = len(self.vm.output_lines)

        self.vm.send_input("ls -l /games/nes/nes /games/roms/retro_zaurus.nes /usr/bin/pda_home /root/.ctwmrc\n")

        ok, line, _ = self.vm.wait_for_pattern(r"/games/nes/nes", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"/games/nes/nes binary missing! Output:\n{self.vm.get_output_text()}")

        ok, line, _ = self.vm.wait_for_pattern(r"retro_zaurus\.nes", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"NES ROM missing! Output:\n{self.vm.get_output_text()}")

        ok, line, _ = self.vm.wait_for_pattern(r"pda_home", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"/usr/bin/pda_home binary missing! Output:\n{self.vm.get_output_text()}")

        ok, line, _ = self.vm.wait_for_pattern(r"\.ctwmrc", timeout=15.0, start_idx=start_idx)
        self.assertTrue(ok, f"/root/.ctwmrc missing! Output:\n{self.vm.get_output_text()}")


    def test_08_sdl_under_x11(self):
        """Verify SDL2 and SDL 1.2 draw through X and play sound (the desktop sets SDL_VIDEODRIVER=x11),
        then straight into the frame buffer (patches/sdl; forced on QEMU's rotated LCD)."""
        ok, out = self.vm.exec_command(
            "for i in $(seq 1 60); do [ -S /tmp/.X11-unix/X0 ] && break; sleep 1; done; "
            "export DISPLAY=:0 SDL_VIDEODRIVER=x11; sdl2-selftest; sdl12-selftest", timeout=90.0)
        self.assertTrue(ok, f"SDL self-tests did not finish:\n{out}")
        self.assertIn("SDL2 OK video=x11 640x480 audio=netbsd", out)
        self.assertRegex(out, r"SDL1\.2 OK video=x11 640x480x\d+ audio=netbsd")
        self.assertNotIn("straight into the frame buffer", out, "direct output on a rotated screen")
        ok, out = self.vm.exec_command(
            "export DISPLAY=:0 SDL_VIDEODRIVER=x11 SDL_ZAURUS_DIRECTFB=force; "
            "sdl2-selftest 2>&1; sdl12-selftest full 320x240 2>&1", timeout=90.0)
        self.assertTrue(ok, f"SDL self-tests did not finish:\n{out}")
        # SDL 1.2 at 320x240: with X rotating QEMU's LCD, its fullscreen window of 640x480
        # lies partly off the screen (as X reports it) and goes through X, as it should
        direct = re.findall(r"SDL: (\d+) updates straight into the frame buffer \((\d+) lines", out)
        self.assertEqual(len(direct), 2, f"SDL2 and SDL 1.2 should both draw directly:\n{out}")
        for updates, lines in direct:
            self.assertGreater(int(updates), 5, out)
            self.assertGreater(int(lines), 0, out)
        # the 0.5 s tones really reached the emulated codec (QEMU records it to a WAV)
        # A single 0.5 s tone at 44100 Hz, stereo, s16 is just 88200 bytes.
        # Count audible frames instead of requiring extra trailing silence.
        pcm = self.recorded_pcm()
        frames = struct.iter_unpack("<hh", pcm[:len(pcm) // 4 * 4])
        audible = sum(max(abs(l), abs(r)) > 100 for l, r in frames)
        self.assertGreater(audible, 44100 * 0.30, "missing or truncated SDL tone")

    def test_08b_nes_runs_with_sound(self):
        """Run the NES emulator for 600 frames (10 s) under X with sound; it must keep ~60 fps and play audio."""
        import re
        wav_before = self.recorded_pcm()
        ok, out = self.vm.exec_command(
            "DISPLAY=:0 SDL_VIDEODRIVER=x11 NES_EXIT_AFTER=600 /games/nes/nes /games/roms/retro_zaurus.nes; "
            "echo NESRET=$?", timeout=60.0)
        self.assertTrue(ok, f"NES emulator did not finish:\n{out}")
        self.assertIn("NESRET=0", out)
        m = re.search(r"nes: 600 frames in [\d.]+ s \(([\d.]+) fps\)", out)
        self.assertIsNotNone(m, f"no frame report:\n{out}")
        self.assertGreater(float(m.group(1)), 50.0, "NES emulation too slow")
        self.assertGreater(self.wav_written_since(wav_before), 100000, "NES played no sound")

    def test_08c_nes_direct_framebuffer_and_replay(self):
        """InfoNES: frames straight into the frame buffer (forced on QEMU's rotated LCD) and a replay
        of the same input twice gives the same last frame."""
        import re
        ok, out = self.vm.exec_command(
            "cd /games/roms; DISPLAY=:0 SDL_VIDEODRIVER=x11 NES_DIRECTFB=force NES_SCALE=2i NES_EXIT_AFTER=200 "
            "NES_NOSOUND=1 /games/nes/nes retro_zaurus.nes; echo NESRET=$?", timeout=60.0)
        self.assertTrue(ok, out)
        self.assertIn("NESRET=0", out)
        m = re.search(r"frame buffer, (\d+) lines, (\d+) words written", out)
        self.assertIsNotNone(m, f"no direct frame buffer report:\n{out}")
        self.assertGreater(int(m.group(2)), 0, "nothing written to the frame buffer")
        ok, out = self.vm.exec_command(
            "dd if=/dev/zero of=/tmp/pad.rec bs=300 count=1 2>/dev/null; cd /games/roms; for i in 1 2; do "
            "DISPLAY=:0 SDL_VIDEODRIVER=x11 NES_NOSOUND=1 NES_REPLAY=/tmp/pad.rec /games/nes/nes "
            "retro_zaurus.nes 2>&1 | grep -e checksum -e '^nes: [0-9]'; done", timeout=90.0)
        self.assertTrue(ok, out)
        sums = re.findall(r"last frame checksum ([0-9a-f]+)", out)
        self.assertEqual(len(sums), 2, out)
        self.assertEqual(sums[0], sums[1], f"replays differ:\n{out}")
        self.assertRegex(out, r"nes: 30\d frames", "replay did not run its 300 frames")

    def test_08d_doom_timedemo_direct(self):
        """Doom (320x200, 256 colours) plays demo1 drawing straight into the frame buffer, with sound
        effects; then once more filling the screen (DOOM_SCALE=full)."""
        wav_before = self.recorded_pcm()
        ok, out = self.vm.exec_command(
            "mkdir -p /tmp/dm; cd /tmp/dm; DISPLAY=:0 DOOM_DIRECTFB=force /games/doom/doomgeneric "
            f"-iwad {profile.DOOM_WAD} -timedemo demo1 2>&1 | grep -e '^doom:' -e timed", timeout=180.0)
        self.assertTrue(ok, out)
        self.assertRegex(out, r"timed \d+ gametics in \d+ realtics")
        self.assertIn("frame buffer", out)
        self.assertRegex(out, r"doom: sound 11025 Hz stereo, [1-9]\d* updates", "no sound effects")
        self.assertGreater(self.wav_written_since(wav_before), 50000, "Doom played no sound")
        ok, out = self.vm.exec_command(
            "cd /tmp/dm; DISPLAY=:0 DOOM_SCALE=full DOOM_NOSOUND=1 /games/doom/doomgeneric "
            f"-iwad {profile.DOOM_WAD} -timedemo demo1 2>&1 | grep -e '^doom:' -e timed", timeout=180.0)
        self.assertTrue(ok, out)
        self.assertRegex(out, r"timed \d+ gametics in \d+ realtics")

    def test_09_sdl12_wscons_framebuffer(self):
        """Verify SDL 1.2 draws straight into the LCD framebuffer with X stopped (runs last: stops the desktop)."""
        ok, out = self.vm.exec_command(
            "/etc/rc.d/pdagui stop >/dev/null; sleep 3; SDL_VIDEODRIVER=wscons sdl12-selftest", timeout=60.0)
        self.assertTrue(ok, f"SDL 1.2 wscons self-test did not finish:\n{out}")
        self.assertRegex(out, r"SDL1\.2 OK video=wscons 640x480x16 audio=netbsd")

if __name__ == "__main__":
    unittest.main()
