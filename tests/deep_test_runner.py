#!/usr/bin/env python3
"""
Deep Test Runner & Build Verification Framework for NetBSD Zaurus OS.
Executes multi-tier automated validation:
  Tier 1: Pre-flight Static & ABI Verification (<0.5s)
  Tier 2: Runtime Serial, Kernel & Live Binary Execution (~15s)
  Tier 3: Live GUI Autostart, Framebuffer Rendering & UI Interaction (~35s)
"""

import os
import sys
import time
import json
import atexit
import signal
import argparse
import subprocess
from pathlib import Path

# Add project root to sys.path
ROOT_DIR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT_DIR))

from tests import profile
from tests.validators.preflight import PreflightValidator
from tests.validators.runtime_serial import RuntimeSerialValidator
from tests.validators.gui_framebuffer import GuiFramebufferValidator

# Terminal ANSI Styling
GREEN = "\033[92m"
RED = "\033[91m"
YELLOW = "\033[93m"
CYAN = "\033[96m"
BOLD = "\033[1m"
DIM = "\033[2m"
RESET = "\033[0m"


def cleanup():
    """Ensure no background QEMU instances of this run linger after tests. Only
    our own children: a killall also stopped the QEMUs of other test runs on the
    machine (other checkouts, the update checks) in the middle of their tests."""
    try:
        subprocess.run(["pkill", "-9", "-P", str(os.getpid()), "qemu-system-arm"], capture_output=True)
    except Exception:
        pass


atexit.register(cleanup)
signal.signal(signal.SIGINT, lambda s, f: (cleanup(), sys.exit(130)))
signal.signal(signal.SIGTERM, lambda s, f: (cleanup(), sys.exit(143)))


def pmark(cond: bool) -> str:
    return f"{GREEN}PASS{RESET}" if cond else f"{RED}FAIL{RESET}"

class DeepTestRunner:
    """Executes configured validation tiers and formats rich reports."""

    def __init__(self, root_dir: Path):
        self.root_dir = root_dir
        self.reports_dir = profile.report_dir()
        self.reports_dir.mkdir(parents=True, exist_ok=True)
        self.results = {}

    def run_tier1_preflight(self) -> bool:
        print(f"\n{BOLD}{CYAN}=== Tier 1: Pre-flight Static & ABI Verification ==={RESET}")
        print(f"{DIM}Inspecting CF disk image, ARM EABI5, NetBSD ident notes, and shared libraries...{RESET}")
        t0 = time.time()
        validator = PreflightValidator(self.root_dir)
        res = validator.run_all()
        duration = time.time() - t0

        self.results["tier1_preflight"] = res
        self.results["tier1_duration"] = duration

        # Print itemized report
        img = res["image"]
        print(f"  [{pmark(img['passed'])}] 1.9GB CompactFlash Image Structure ({img.get('size_mb', 0)} MB)")

        pda_elf = res["binaries"]["pda_home"]
        print(f"  [{pmark(pda_elf['passed'])}] PDA Home ELF Header & NetBSD Ident Note (OS v{pda_elf.get('netbsd_version', 'N/A')})")

        player_elf = res["binaries"]["pda_player"]
        print(f"  [{pmark(player_elf['passed'])}] PDA Player ELF Header & NetBSD Ident Note (OS v{player_elf.get('netbsd_version', 'N/A')})")

        nes_elf = res["binaries"]["nes"]
        print(f"  [{pmark(nes_elf['passed'])}] NES emulator ELF Header & NetBSD Ident Note (OS v{nes_elf.get('netbsd_version', 'N/A')})")

        doom_elf = res["binaries"]["doomgeneric"]
        print(f"  [{pmark(doom_elf['passed'])}] Doom ELF Header & NetBSD Ident Note (OS v{doom_elf.get('netbsd_version', 'N/A')})")

        all_libs_ok = all(lib_res.get("passed", False) for lib_res in res["dynamic_libraries"].values())
        print(f"  [{pmark(all_libs_ok)}] Shared Library Resolution (All binaries dynamically resolved)")

        cfg = res["configs"]
        print(f"  [{pmark(cfg['passed'])}] System Configs (/etc/fstab WAPBL, /etc/X11/xorg.conf, .xinitrc, autostart)")

        roms = res["roms"]
        print(f"  [{pmark(roms['passed'])}] NES ROM Assets & iNES 16-byte Headers")

        retro_assets = res.get("retro_assets", {"passed": True})
        print(f"  [{pmark(retro_assets['passed'])}] Doom WAD & Chiptune Audio Assets ({os.path.basename(profile.DOOM_WAD)}, retro_intro.wav)")

        status_str = f"{GREEN}PASSED{RESET}" if res["passed"] else f"{RED}FAILED{RESET}"
        print(f"  {BOLD}Tier 1 Result:{RESET} {status_str} ({duration:.2f}s)")
        return res["passed"]

    def run_tier2_runtime_serial(self) -> bool:
        print(f"\n{BOLD}{CYAN}=== Tier 2: Runtime Serial, Kernel & Live In-Guest Execution ==={RESET}")
        print(f"{DIM}Booting NetBSD serial VM to test live kernel attach and actual ELF binary execution...{RESET}")
        t0 = time.time()
        validator = RuntimeSerialValidator(self.root_dir)
        res = validator.run_all()
        duration = time.time() - t0

        self.results["tier2_runtime_serial"] = res
        self.results["tier2_duration"] = duration

        kb = res.get("kernel_boot", {})
        print(f"  [{pmark(kb.get('passed', False))}] Kernel Early Boot (Banner, PXA270 CPU, 64MB RAM, com0 UART)")

        st = res.get("storage_attach", {})
        print(f"  [{pmark(st.get('passed', False))}] Hardware Storage Subsystem (PCMCIA, IDE wdc0, wd0 1800MB)")

        ui = res.get("userland_init", {})
        print(f"  [{pmark(ui.get('passed', False))}] Userland Init (Root mount wd0a FFS, Hostname, autologin shell)")

        be = res.get("binary_execution", {})
        print(f"  [{pmark(be.get('passed', False))}] Live Binary Execution (Kernel executes pda_home, pda_player, Doom, NES)")

        lr = res.get("library_resolution", {})
        print(f"  [{pmark(lr.get('passed', False))}] In-Guest ldd Dynamic Resolution (0 missing libraries)")

        rw = res.get("filesystem_rw", {})
        print(f"  [{pmark(rw.get('passed', False))}] Filesystem Read/Write Integrity (/tmp scratch creation)")

        status_str = f"{GREEN}PASSED{RESET}" if res.get("passed") else f"{RED}FAILED{RESET}"
        print(f"  {BOLD}Tier 2 Result:{RESET} {status_str} ({duration:.2f}s)")
        return bool(res.get("passed", False))

    def run_tier3_gui_framebuffer(self) -> bool:
        print(f"\n{BOLD}{CYAN}=== Tier 3: Live GUI Autostart & Framebuffer Deep Analysis ==={RESET}")
        print(f"{DIM}Booting netbsd-ZAURUS_QEMU (desktop on the emulated LCD) to test zero-interaction GUI boot & UI events...{RESET}")
        t0 = time.time()
        validator = GuiFramebufferValidator(self.root_dir)
        res = validator.run_all()
        duration = time.time() - t0

        self.results["tier3_gui_framebuffer"] = res
        self.results["tier3_duration"] = duration

        ar = res.get("autostart_rendering", {})
        print(f"  [{pmark(ar.get('is_pda_ui_valid', False))}] GUI Zero-Interaction Autostart ({ar.get('unique_colors', 0)} colors, {ar.get('cards_slate800', '0%')} cards)")

        controls = res.get("desktop_controls", {})
        print(f"  [{pmark(controls.get('passed', False))}] Cancel shutdown and cycle terminal fonts")

        gc = res.get("game_catalog", {})
        print(f"  [{pmark(gc.get('passed', False))}] Game Catalog: open, play NES, save state, back "
              f"(catalog={gc.get('catalog_opened')}, nes={gc.get('nes_started')}, "
              f"save badge={gc.get('save_badge_pixels')} px, home={gc.get('dashboard_restored')})")

        il = res.get("interactive_launch", {})
        print(f"  [{pmark(il.get('passed', False))}] Interactive App Launch ({il.get('action', 'Terminal')})")

        rd = res.get("return_to_dashboard", {})
        print(f"  [{pmark(rd.get('passed', False))}] Exit App & Return to Dashboard (Clean focus & redraw)")

        fo = res.get("fallout", {})
        if fo.get("skipped"):
            print(f"  [{pmark(True)}] Fallout: skipped (no game data in the image)")
        else:
            print(f"  [{pmark(fo.get('passed', False))}] Fallout: catalog, movies skipped, main menu, back "
                  f"(menu={fo.get('main_menu')} after {fo.get('menu_after_secs')} s, "
                  f"catalog={fo.get('catalog_restored')}, home={fo.get('dashboard_restored')})")

        status_str = f"{GREEN}PASSED{RESET}" if res.get("passed") else f"{RED}FAILED{RESET}"
        print(f"  {BOLD}Tier 3 Result:{RESET} {status_str} ({duration:.2f}s)")
        return bool(res.get("passed", False))

    def print_final_summary(self, total_duration: float):
        print(f"\n{BOLD}======================================================================{RESET}")
        print(f"{BOLD}                NetBSD Zaurus Deep Test Summary Report                 {RESET}")
        print(f"{BOLD}======================================================================{RESET}")

        t1_ok = self.results.get("tier1_preflight", {}).get("passed")
        t2_ok = self.results.get("tier2_runtime_serial", {}).get("passed")
        t3_ok = self.results.get("tier3_gui_framebuffer", {}).get("passed")

        def fmt(status):
            if status is None:
                return f"{DIM}SKIPPED{RESET}"
            return f"{GREEN}PASSED{RESET}" if status else f"{RED}FAILED{RESET}"

        print(f"  Tier 1: Pre-flight Static & ABI Verification  [{fmt(t1_ok)}] ({self.results.get('tier1_duration', 0):.2f}s)")
        print(f"  Tier 2: Runtime Serial & In-Guest Execution   [{fmt(t2_ok)}] ({self.results.get('tier2_duration', 0):.2f}s)")
        print(f"  Tier 3: GUI Autostart & Framebuffer Live UI   [{fmt(t3_ok)}] ({self.results.get('tier3_duration', 0):.2f}s)")
        print(f"{BOLD}----------------------------------------------------------------------{RESET}")

        all_ok = all(s is True for s in [t1_ok, t2_ok, t3_ok] if s is not None)
        overall_status = f"{GREEN}{BOLD}BUILD VERIFIED: 100% OPERATIONAL{RESET}" if all_ok else f"{RED}{BOLD}BUILD VERIFICATION FAILED{RESET}"
        print(f"  Overall Status: {overall_status}")
        print(f"  Total Duration: {total_duration:.2f} seconds")
        print(f"{BOLD}======================================================================{RESET}\n")

        # Save machine-readable JSON
        json_path = self.reports_dir / "deep_test_latest.json"
        with open(json_path, "w") as f:
            json.dump(self.results, f, indent=2)
        print(f"Detailed JSON report saved to: {json_path}")


def main():
    parser = argparse.ArgumentParser(description="Deep Test Framework for NetBSD Zaurus OS Builds")
    parser.add_argument("--fast", "-f", action="store_true", help="Run Tier 1 (Preflight) + Tier 2 (Serial Runtime) (~15s)")
    parser.add_argument("--preflight", "-p", action="store_true", help="Run Tier 1 Pre-flight only (<0.5s)")
    parser.add_argument("--serial", "-s", action="store_true", help="Run Tier 2 Serial Runtime only (~15s)")
    parser.add_argument("--gui", "-g", action="store_true", help="Run Tier 3 Live GUI & Framebuffer only (~35s)")
    parser.add_argument("--all", "-a", action="store_true", help="Run all 3 tiers (Full End-to-End Suite)")
    args = parser.parse_args()

    # Default to --all if no specific mode passed
    if not (args.fast or args.preflight or args.serial or args.gui or args.all):
        args.all = True

    print(f"\n{BOLD}{GREEN}======================================================================{RESET}")
    print(f"{BOLD}{GREEN}      NetBSD 10.2 (Sharp Zaurus) - Deep Build Verification Framework   {RESET}")
    print(f"{BOLD}{GREEN}======================================================================{RESET}")

    runner = DeepTestRunner(ROOT_DIR)
    t_start = time.time()
    success = True

    if args.preflight:
        success = runner.run_tier1_preflight()
    elif args.serial:
        success = runner.run_tier2_runtime_serial()
    elif args.gui:
        success = runner.run_tier3_gui_framebuffer()
    elif args.fast:
        s1 = runner.run_tier1_preflight()
        s2 = runner.run_tier2_runtime_serial()
        success = s1 and s2
    elif args.all:
        s1 = runner.run_tier1_preflight()
        s2 = runner.run_tier2_runtime_serial()
        s3 = runner.run_tier3_gui_framebuffer()
        success = s1 and s2 and s3

    t_total = time.time() - t_start
    runner.print_final_summary(t_total)

    sys.exit(0 if success else 1)


if __name__ == "__main__":
    main()
