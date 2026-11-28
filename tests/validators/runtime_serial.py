"""
Runtime Serial & Kernel Execution Validator for NetBSD Zaurus OS Builds.
Boots the NetBSD headless serial VM and performs deep in-guest verification
of actual ELF binary executability, dynamic linker resolution (ldd),
and filesystem write integrity.
"""

import time
from pathlib import Path
from typing import Dict, Any, List, Tuple
from tests.framework import QemuVM
from tests import profile


class RuntimeSerialValidator:
    """Validates live boot, kernel subsystem attach, and runtime binary execution via serial."""

    def __init__(self, root_dir: Path):
        self.root_dir = root_dir
        self.kernel_serial = self.root_dir / "build" / "kernels" / "netbsd-ZAURUS_QEMU"
        self.cf_img = profile.IMAGE

    def run_all(self, timeout_boot: float = 25.0) -> Dict[str, Any]:
        """Boots a dedicated serial VM session and runs runtime execution validation."""
        report: Dict[str, Any] = {
            "kernel_boot": {},
            "storage_attach": {},
            "userland_init": {},
            "binary_execution": {},
            "library_resolution": {},
            "filesystem_rw": {},
            "passed": False,
        }

        vm = QemuVM(
            kernel_path=str(self.kernel_serial),
            drive_path=str(self.cf_img),
            cwd=str(self.root_dir),
        )

        try:
            vm.start_with_retry()

            # 1. Kernel Boot Checks (Search from start of boot output)
            ok_banner, line_banner, _ = vm.wait_for_pattern(r"NetBSD 10\.\d", timeout=15.0, start_idx=0)
            ok_cpu, line_cpu, _ = vm.wait_for_pattern(r"cpu0.*PXA27x.*XScale", timeout=8.0, start_idx=0)
            ok_mem, line_mem, _ = vm.wait_for_pattern(r"total memory = 65536 KB", timeout=8.0, start_idx=0)
            ok_uart, line_uart, _ = vm.wait_for_pattern(r"com0: console", timeout=8.0, start_idx=0)

            report["kernel_boot"] = {
                "passed": ok_banner and ok_cpu and ok_mem and ok_uart,
                "banner": line_banner,
                "cpu": line_cpu,
                "memory": line_mem,
                "console": line_uart,
            }

            # 2. Hardware and Storage Subsystem Checks
            ok_pcmcia, line_pcmcia, _ = vm.wait_for_pattern(r"pxapcic0 at pxaip0", timeout=20.0, start_idx=0)
            ok_wdc, line_wdc, _ = vm.wait_for_pattern(r"wdc0 at pcmcia", timeout=20.0, start_idx=0)
            # start_with_retry() returns only after the root shell prompt
            ok_wd0, line_wd0, _ = vm.wait_for_pattern(r"wd0 at atabus0", timeout=60.0, start_idx=0)
            ok_geom, line_geom, _ = vm.wait_for_pattern(r"wd0:.*1800 MB", timeout=20.0, start_idx=0)

            report["storage_attach"] = {
                "passed": ok_pcmcia and ok_wdc and ok_wd0 and ok_geom,
                "pcmcia": line_pcmcia,
                "ide_controller": line_wdc,
                "disk": line_geom,
            }

            # 3. Userland Init Checks
            ok_root, line_root, _ = vm.wait_for_pattern(r"root on wd0a", timeout=30.0, start_idx=0)
            # Kernels built with "root on wd0a type ffs" do not print the detected
            # root type, so ok_ffs is confirmed with mount(8) once the shell is up.
            ok_ffs, line_ffs = True, None
            ok_welcome, line_welcome, _ = vm.wait_for_pattern(r"Welcome to NetBSD", timeout=25.0, start_idx=0)
            ok_prompt, line_prompt, _ = vm.wait_for_pattern(r"zaurus-c860#", timeout=25.0, start_idx=0)

            report["userland_init"] = {
                "passed": ok_root and ok_ffs and (ok_welcome or ok_prompt),
                "root_device": line_root,
                "filesystem": line_ffs,
                "welcome_banner": line_welcome,
                "shell_prompt": ok_prompt,
            }

            if not ok_prompt:
                report["error"] = "Failed to reach root shell prompt 'zaurus-c860#'."
                return report

            ok_cmd, out_mount = vm.exec_command("mount", timeout=15.0)
            ok_ffs = "/dev/wd0a on / type ffs" in out_mount
            line_ffs = next((l for l in out_mount.splitlines() if "/dev/wd0a on /" in l), None)
            report["userland_init"]["passed"] = ok_root and ok_ffs and (ok_welcome or ok_prompt)
            report["userland_init"]["filesystem"] = line_ffs

            # Pacing and prompt sync before interactive command execution
            time.sleep(1.0)
            vm.send_input("\n")
            time.sleep(0.5)

            # 4. Deep Binary Execution Checks (Live in-guest invocation)
            # Test /usr/bin/pda_home
            ok_cmd, out_pda = vm.exec_command("/usr/bin/pda_home; echo RET=$?", timeout=15.0)
            pda_exec_ok = (
                "Cannot execute ELF binary" not in out_pda
                and "not found" not in out_pda
                and ("DISPLAY" in out_pda or "Cannot open X11 display" in out_pda or "RET=1" in out_pda)
            )

            # Test /usr/bin/pda_games (no DISPLAY: exits 1) and the save directory
            ok_cmd, out_games = vm.exec_command("env -u DISPLAY /usr/bin/pda_games; echo RET=$?; ls -ld /games/saves", timeout=15.0)
            games_exec_ok = (
                "cannot open X display" in out_games and "RET=1" in out_games
                and "/games/saves" in out_games and "No such file" not in out_games
            )

            # Test /games/nes/nes (no ROM: prints usage, exit 2 — X is busy with the desktop)
            ok_cmd, out_nes = vm.exec_command("/games/nes/nes; echo RET=$?", timeout=15.0)
            nes_exec_ok = (
                "Cannot execute ELF binary" not in out_nes
                and "not found" not in out_nes
                and "usage: nes" in out_nes and "RET=2" in out_nes
            )

            # Test /usr/bin/pda_player
            ok_cmd, out_player = vm.exec_command("/usr/bin/pda_player; echo RET=$?", timeout=15.0)
            player_exec_ok = (
                "Cannot execute ELF binary" not in out_player
                and "not found" not in out_player
                and ("Sharp Zaurus Audio Player" in out_player or "RET=0" in out_player)
            )

            # Test /games/doom/doomgeneric
            ok_cmd, out_doom = vm.exec_command(f"/games/doom/doomgeneric -iwad {profile.DOOM_WAD}; echo RET=$?", timeout=15.0)
            doom_exec_ok = (
                "Cannot execute ELF binary" not in out_doom
                and "not found" not in out_doom
                and ("DISPLAY" in out_doom or "RET=1" in out_doom)
            )

            report["binary_execution"] = {
                "passed": pda_exec_ok and games_exec_ok and nes_exec_ok and player_exec_ok and doom_exec_ok,
                "pda_home_executable": pda_exec_ok,
                "pda_games_executable": games_exec_ok,
                "pda_player_executable": player_exec_ok,
                "nes_executable": nes_exec_ok,
                "doom_executable": doom_exec_ok,
            }

            # 5. Dynamic Linker Library Resolution Checks (ldd)
            ok_cmd, out_ldd_pda = vm.exec_command("ldd /usr/bin/pda_home", timeout=15.0)
            pda_ldd_ok = "not found" not in out_ldd_pda and "libX11.so" in out_ldd_pda

            ok_cmd, out_ldd_player = vm.exec_command("ldd /usr/bin/pda_player", timeout=15.0)
            player_ldd_ok = "not found" not in out_ldd_player and "libc.so" in out_ldd_player

            ok_cmd, out_ldd_nes = vm.exec_command("ldd /games/nes/nes", timeout=15.0)
            nes_ldd_ok = "not found" not in out_ldd_nes and "libSDL" in out_ldd_nes

            ok_cmd, out_ldd_doom = vm.exec_command("ldd /games/doom/doomgeneric", timeout=15.0)
            doom_ldd_ok = "not found" not in out_ldd_doom and "libX11.so" in out_ldd_doom

            report["library_resolution"] = {
                "passed": pda_ldd_ok and nes_ldd_ok and player_ldd_ok and doom_ldd_ok,
                "pda_home_ldd_clean": pda_ldd_ok,
                "pda_player_ldd_clean": player_ldd_ok,
                "nes_ldd_clean": nes_ldd_ok,
                "doom_ldd_clean": doom_ldd_ok,
                "pda_libraries": [line.strip() for line in out_ldd_pda.split("\n") if "=>" in line],
            }

            # 6. Filesystem Read/Write Integrity Check
            ok_cmd, out_rw = vm.exec_command("touch /tmp/qa_rw_test && ls -l /tmp/qa_rw_test && rm /tmp/qa_rw_test; echo RET=$?", timeout=15.0)
            rw_ok = "qa_rw_test" in out_rw and "RET=0" in out_rw

            report["filesystem_rw"] = {
                "passed": rw_ok,
                "output": out_rw.strip(),
            }

            # Overall result
            report["passed"] = (
                report["kernel_boot"]["passed"]
                and report["storage_attach"]["passed"]
                and report["userland_init"]["passed"]
                and report["binary_execution"]["passed"]
                and report["library_resolution"]["passed"]
                and report["filesystem_rw"]["passed"]
            )

        finally:
            report["debug_output_tail"] = vm.output_lines[-20:] if vm.output_lines else []
            vm.stop()

        return report
