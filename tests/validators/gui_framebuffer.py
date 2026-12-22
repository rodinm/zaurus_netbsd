"""
Live GUI & Framebuffer Validator for reTTYx Builds.
Boots the QEMU kernel (netbsd-ZAURUS_QEMU, desktop on the LCD), verifies automatic
GUI startup without user input, validates framebuffer color palettes, and
tests interactive UI application launching (xterm / NES picker) via QEMU monitor.
"""

import os
import time
import subprocess
from pathlib import Path
from typing import Dict, Any, Tuple, Optional
from tests import profile


class GuiFramebufferValidator:
    """Validates live X11 GUI autostart, framebuffer rendering, and interactive UI input."""

    def __init__(self, root_dir: Path):
        self.root_dir = root_dir
        self.kernel_glass = self.root_dir / "build" / "kernels" / "netbsd-ZAURUS_QEMU"
        self.cf_img = profile.IMAGE
        self.sd_img = self.root_dir / "images" / "zaurus_sd.img"
        self.qemu_bin = self._find_qemu_bin()
        self.artifact_dir = profile.report_dir()
        self.artifact_dir.mkdir(parents=True, exist_ok=True)

    def _find_qemu_bin(self) -> str:
        local_qemu = self.root_dir / "tools" / "qemu-8.2.2" / "build" / "qemu-system-arm"
        if local_qemu.is_file() and os.access(str(local_qemu), os.X_OK):
            return str(local_qemu)
        return "qemu-system-arm"

    def run_all(self, boot_wait_secs: float = 35.0) -> Dict[str, Any]:
        """Boots GUI VM, checks autostart rendering, tests keyboard interaction, and halts."""
        report: Dict[str, Any] = {
            "autostart_rendering": {},
            "interactive_launch": {},
            "return_to_dashboard": {},
            "passed": False,
        }

        ppm_initial = str(self.artifact_dir / "qa_gui_initial.ppm")
        ppm_terminal = str(self.artifact_dir / "qa_gui_terminal.ppm")
        ppm_restored = str(self.artifact_dir / "qa_gui_restored.ppm")

        for p in [ppm_initial, ppm_terminal, ppm_restored]:
            if os.path.exists(p):
                os.remove(p)

        proc, initial_analysis = self._start_gui_vm(ppm_initial)

        try:
            # 1. Boot, autologin and X11 autostart were awaited by _start_gui_vm()
            report["autostart_rendering"] = initial_analysis

            if not initial_analysis.get("is_pda_ui_valid", False):
                self._save_failure_artifact(ppm_initial, "failed_autostart.png")
                report["error"] = "GUI failed to render Sharp Zaurus PDA Home Dashboard automatically on boot."
                return report
            else:
                self._save_failure_artifact(ppm_initial, "pda_verified_autostart.png")

            report["desktop_controls"] = self._check_desktop_controls(proc)
            if not report["desktop_controls"]["passed"]:
                return report

            # 2. Game catalog: '1' opens pda_games; Down + Enter starts the first NES game
            #    (Doom is first; without gamedata/nes it is the test ROM), 5 saves its state into /games/saves, Q returns to the
            #    catalog, which must now mark the game with a green SAVE badge; Q again
            #    returns to the dashboard.
            report["game_catalog"] = self._check_game_catalog(proc, ppm_initial)
            if not report["game_catalog"].get("passed"):
                return report

            # 3. Files: shortcuts, nnn in the active folder, back to the dashboard
            report["file_manager"] = self._check_file_manager(proc)
            if not report["file_manager"].get("passed"):
                return report

            # 4. Test Interactive UI: Press '3' to launch System Terminal (xterm)
            time.sleep(1.0)
            proc.stdin.write("sendkey 3\n")
            proc.stdin.flush()
            time.sleep(1.0)
            proc.stdin.write("sendkey kp_3\n")
            proc.stdin.flush()
            time.sleep(4.0)

            # Dump screen with terminal open
            proc.stdin.write(f"screendump \"{ppm_terminal}\"\n")
            proc.stdin.flush()
            time.sleep(2.0)

            terminal_analysis = self.analyze_framebuffer(ppm_terminal)
            terminal_launched = (
                terminal_analysis.get("unique_colors", 0) >= 3
                and terminal_analysis.get("card_pct_num", 0) < initial_analysis.get("card_pct_num", 0)
            )

            if terminal_launched:
                report["terminal_tabs"] = self._check_tabs(proc)
                terminal_launched = report["terminal_tabs"]["passed"]

            report["interactive_launch"] = {
                "passed": terminal_launched,
                "action": "Quick Launch Key [ 3 ] (System Terminal)",
                "terminal_opened": terminal_launched,
                "colors": terminal_analysis.get("unique_colors", 0),
            }

            # 4. Test Return to Dashboard: Send 'exit' or Ctrl+D to close xterm.
            #    Ctrl-U first: the kp_3 above may have reached the xterm already
            #    (X starts fast now) and typed a "3" on the command line.
            proc.stdin.write("sendkey ctrl-u\n")
            proc.stdin.flush()
            time.sleep(0.2)
            for ch in "exit\n":
                if ch == "\n":
                    proc.stdin.write("sendkey ret\n")
                else:
                    proc.stdin.write(f"sendkey {ch}\n")
                proc.stdin.flush()
                time.sleep(0.05)

            time.sleep(3.0)

            # Dump screen after terminal closed
            proc.stdin.write(f"screendump \"{ppm_restored}\"\n")
            proc.stdin.flush()
            time.sleep(2.0)

            restored_analysis = self.analyze_framebuffer(ppm_restored)
            report["return_to_dashboard"] = {
                "passed": restored_analysis.get("is_pda_ui_valid", False),
                "dashboard_restored": restored_analysis.get("is_pda_ui_valid", False),
            }

            # 5. Fallout (only when the image has the game's data): catalog, intro
            #    movies skipped with Space, main menu, E quits, Q home again
            report["fallout"] = self._check_fallout(proc)

            # Overall determination
            report["passed"] = (
                report["autostart_rendering"].get("is_pda_ui_valid", False)
                and report["game_catalog"].get("passed", False)
                and report["file_manager"].get("passed", False)
                and report["interactive_launch"].get("passed", False)
                and report["return_to_dashboard"].get("passed", False)
                and report["fallout"].get("passed", False)
            )

        finally:
            try:
                proc.kill()
                proc.wait(timeout=2.0)
            except Exception:
                pass

        return report

    def _sendkeys(self, proc: subprocess.Popen, keys, pause: float = 0.4):
        for k in keys:
            proc.stdin.write(f"sendkey {k}\n")
            proc.stdin.flush()
            time.sleep(pause)

    @staticmethod
    def _changed_fraction(ppm_a: str, ppm_b: str) -> float:
        """Share of pixels that differ between two screendumps of the same size."""
        try:
            a, b = Path(ppm_a).read_bytes(), Path(ppm_b).read_bytes()
        except OSError:
            return 0.0
        if len(a) != len(b) or not a:
            return 0.0
        pixels = len(a) // 3
        changed = sum(1 for i in range(0, len(a) - 2, 3) if a[i:i + 3] != b[i:i + 3])
        return changed / pixels

    def _check_desktop_controls(self, proc: subprocess.Popen) -> Dict[str, Any]:
        """Dismiss the power dialog and cycle the terminal sizes on the desktop."""
        def capture(key, name):
            path = str(self.artifact_dir / (name + ".ppm"))
            self._sendkeys(proc, [key], pause=0.6)
            self._screendump(proc, path, settle=0.5)
            return path

        dialog = capture("6", "power_dialog")
        back = capture("q", "power_cancel")
        cancelled = (self._changed_fraction(dialog, back) > 0.1
                     and self.analyze_framebuffer(back).get("is_pda_ui_valid", False))
        if not cancelled:
            return {"passed": False, "cancelled": False}

        # After the first T, selection stays on Terminal. Only the active
        # size badge and possibly the clock or status should change.
        shots = [capture("t", f"font_{n}") for n in range(4)]
        cycled = (all(self._changed_fraction(shots[i], shots[j]) > 0.005
                      for i, j in ((0, 1), (1, 2), (0, 2)))
                  and self._changed_fraction(shots[0], shots[3]) < 0.005)
        self._sendkeys(proc, ["t", "t"])
        return {"passed": cycled, "cancelled": True, "font_cycle": cycled}

    def _capture_keys(self, proc, name, keys, delay=1.0):
        path = str(self.artifact_dir / (name + ".ppm"))
        self._sendkeys(proc, keys, pause=0.25)
        time.sleep(delay)
        self._screendump(proc, path, settle=0.5)
        return path

    @staticmethod
    def _pixel(path, x, y):
        # QEMU P6, 640x480 RGB. Sample solid fills away from labels.
        data = Path(path).read_bytes().split(b"\n", 3)[3]
        offset = 3 * (640 * y + x)
        return tuple(data[offset:offset + 3])

    def _check_tabs(self, proc):
        second = self._capture_keys(proc, "second_tab", ["ctrl-u", "ctrl-t"], 2)
        typed = self._capture_keys(proc, "prefix", ["p", "w"])
        choices = self._capture_keys(proc, "completion", ["tab"])
        first = self._capture_keys(proc, "first_tab", ["ctrl-u", "ctrl-p"])
        self._save_failure_artifact(choices, "terminal_completion.png")
        # Default 9x18 profile with the reTTYx Z860 header. The active tab is teal and the inactive one dark.
        switched = (self._pixel(second, 140, 7)[1] < 100 < self._pixel(second, 205, 7)[1]
                    and self._pixel(first, 205, 7)[1] < 100 < self._pixel(first, 140, 7)[1])
        # 'pw' has several completions. Look for the list below the MOTD and prompt.
        def output(path):
            return Path(path).read_bytes().split(b"\n", 3)[3][185*640*3:205*640*3]
        completed = sum(a != b for a, b in zip(output(typed), output(choices))) > 300
        self._sendkeys(proc, ["e", "x", "i", "t", "ret"], pause=0.2)
        time.sleep(1)
        return {"passed": switched and completed, "switched": switched, "completed": completed}

    def _check_file_manager(self, proc):
        files = self._capture_keys(proc, "files", ["2"], 2)
        roms = self._capture_keys(proc, "roms", ["2"])
        manager = self._capture_keys(proc, "manage", ["m"], 3)
        restored = self._capture_keys(proc, "files_restored", ["q"], 2)
        home = self._capture_keys(proc, "files_back", ["q"], 2)
        self._save_failure_artifact(files, "files.png")
        self._save_failure_artifact(manager, "nnn_files.png")
        # The orange place button moves from Games to ROMs and survives nnn.
        opened = (self._pixel(files, 12, 58)[0] > 200
                  and self._pixel(roms, 12, 58)[0] < 100
                  and self._pixel(roms, 118, 58)[0] > 200)
        managed = (self._changed_fraction(roms, manager) > 0.25
                   and self._changed_fraction(roms, restored) < 0.01)
        back = self.analyze_framebuffer(home).get("is_pda_ui_valid", False)
        return {"passed": opened and managed and back, "files_opened": opened,
                "manager_restored": managed, "dashboard_restored": back}

    @staticmethod
    def _fallout_menu_share(ppm_path: str) -> float:
        """Share of yellow (button text) pixels where Fallout's main menu has its
        buttons (x 420-610, y 30-240 of 640x480): ~0.12 there, 0 in the movies,
        the loading screens and the game."""
        try:
            with open(ppm_path, "rb") as f:
                f.readline()
                width, height = map(int, f.readline().split())
                f.readline()
                data = f.read()
        except (OSError, ValueError):
            return 0.0
        if (width, height) != (640, 480):
            return 0.0
        yellow = total = 0
        for y in range(30, 240, 2):
            for x in range(420, 610, 2):
                i = (y * width + x) * 3
                r, g, b = data[i], data[i + 1], data[i + 2]
                total += 1
                if r > 170 and g > 130 and b < 90 and r > b + 100:
                    yellow += 1
        return yellow / total

    def _check_fallout(self, proc: subprocess.Popen) -> Dict[str, Any]:
        """Fallout from the catalog up to its main menu and back (skipped without
        the game's data in build/rootfs/games/fallout1)."""
        rootfs = profile.ROOTFS
        if not (rootfs / "games" / "fallout1" / "master.dat").is_file():
            return {"passed": True, "skipped": True}
        ppm_menu = str(self.artifact_dir / "qa_gui_fallout.ppm")
        ppm_back = str(self.artifact_dir / "qa_gui_fallout_back.ppm")
        ppm_home = str(self.artifact_dir / "qa_gui_fallout_home.ppm")

        # the NES game played above is now first in the catalog, then Doom, Fallout
        self._sendkeys(proc, ["1"], pause=3.0)
        self._sendkeys(proc, ["down", "down", "ret"])
        t0 = time.time()
        share = 0.0
        while time.time() - t0 < 240:
            time.sleep(8.0)
            self._screendump(proc, ppm_menu)
            share = self._fallout_menu_share(ppm_menu)
            if share > 0.05:
                break
            self._sendkeys(proc, ["spc"])       # skips the movie that plays
        menu_secs = time.time() - t0
        self._save_failure_artifact(ppm_menu, "fallout_main_menu.png")

        self._sendkeys(proc, ["e"], pause=12.0)  # Exit
        self._screendump(proc, ppm_back)
        back = self.analyze_framebuffer(ppm_back)
        self._save_failure_artifact(ppm_back, "fallout_back_in_catalog.png")
        catalog_ok = (back.get("background_pct_num", 0) >= 15.0
                      and back.get("orange_accent_pixels", 0) > 1000)
        self._sendkeys(proc, ["q"])
        time.sleep(3.0)
        self._screendump(proc, ppm_home)
        home = self.analyze_framebuffer(ppm_home)

        result = {
            "main_menu": share > 0.05,
            "menu_yellow_share": round(share, 3),
            "menu_after_secs": round(menu_secs),
            "catalog_restored": catalog_ok,
            "dashboard_restored": home.get("is_pda_ui_valid", False),
        }
        result["passed"] = result["main_menu"] and catalog_ok and result["dashboard_restored"]
        return result

    def _check_game_catalog(self, proc: subprocess.Popen, ppm_dashboard: str) -> Dict[str, Any]:
        """Open the catalog, play the NES test ROM, save its state, come back."""
        ppm_catalog = str(self.artifact_dir / "qa_gui_catalog.ppm")
        ppm_nes = str(self.artifact_dir / "qa_gui_nes.ppm")
        ppm_saved = str(self.artifact_dir / "qa_gui_catalog_saved.ppm")
        ppm_home = str(self.artifact_dir / "qa_gui_home_again.ppm")

        self._sendkeys(proc, ["1"])
        time.sleep(3.0)
        self._screendump(proc, ppm_catalog)
        catalog = self.analyze_framebuffer(ppm_catalog)
        self._save_failure_artifact(ppm_catalog, "pda_games_catalog.png")
        # the catalog has the dashboard's palette: check that the screen changed a lot
        # and still shows the UI (not a black or broken frame)
        changed = self._changed_fraction(ppm_dashboard, ppm_catalog)
        catalog_ok = (changed > 0.10
                      and catalog.get("background_pct_num", 0) >= 15.0
                      and catalog.get("orange_accent_pixels", 0) > 1000)

        # PC games that have their data come first in the catalog (Doom with
        # doom1.wad and/or Freedoom, Fallout when the image has its data), then
        # the NES ROMs, then the grey games: go down to the first ROM
        rootfs = profile.ROOTFS
        pc_games = sum((rootfs / f).is_file() for f in (
            "games/doom/doom1.wad", "games/doom/freedoom1.wad", "games/fallout1/master.dat"))
        self._sendkeys(proc, ["down"] * pc_games + ["ret"])
        time.sleep(6.0)
        self._screendump(proc, ppm_nes)
        nes = self.analyze_framebuffer(ppm_nes)
        self._save_failure_artifact(ppm_nes, "pda_games_nes.png")
        nes_ok = nes.get("background_pct_num", 100) < 10.0     # the game covers the catalog

        # QEMU's spitz keyboard loses Esc and turns F5 into Right: use 5 (save) and Q (quit)
        self._sendkeys(proc, ["5"], pause=2.0)
        self._sendkeys(proc, ["q"])
        time.sleep(3.0)
        self._screendump(proc, ppm_saved)
        saved = self.analyze_framebuffer(ppm_saved)
        self._save_failure_artifact(ppm_saved, "pda_games_saved.png")
        save_badge = saved.get("green_pixels", 0) - catalog.get("green_pixels", 0)

        self._sendkeys(proc, ["q"])
        time.sleep(3.0)
        self._screendump(proc, ppm_home)
        home = self.analyze_framebuffer(ppm_home)

        result = {
            "catalog_opened": catalog_ok,
            "catalog_changed_pct": round(changed * 100, 1),
            "nes_started": nes_ok,
            "save_badge_pixels": save_badge,
            "dashboard_restored": home.get("is_pda_ui_valid", False),
        }
        result["passed"] = catalog_ok and nes_ok and save_badge > 800 and result["dashboard_restored"]
        return result

    def _qemu_cmd(self) -> list:
        cmd = [
            self.qemu_bin,
            "-M", "spitz",
            "-m", "64M",
            "-display", "none",
            "-rotate", "90",
            "-monitor", "stdio",
            # host audio backend that consumes the emulated WM8750's samples
            # (guest audio blocks without one; "none" does not consume)
            "-audiodev", f"wav,id=snd0,path={self.artifact_dir}/gui-audio.wav", "-machine", "audiodev=snd0",
            "-kernel", str(self.kernel_glass),
            "-drive", f"file={self.cf_img},if=ide,format=raw,snapshot=on,file.locking=off",
        ]
        if self.sd_img.is_file():
            cmd.extend(["-drive", f"file={self.sd_img},if=sd,format=raw,snapshot=on,file.locking=off"])
        return cmd

    def _screendump(self, proc: subprocess.Popen, path: str, settle: float = 1.5):
        if os.path.exists(path):
            os.remove(path)
        proc.stdin.write(f"screendump \"{path}\"\n")
        proc.stdin.flush()
        time.sleep(settle)

    def _start_gui_vm(self, ppm_path: str, max_attempts: int = 4, stall_timeout: float = 20.0,
                      boot_timeout: float = 90.0) -> Tuple[subprocess.Popen, Dict[str, Any]]:
        """Starts the GLASS VM and waits for the PDA dashboard, restarting QEMU if
        the boot stalls.

        In QEMU spitz a large share of boots stall forever (lost CF/microdrive
        interrupt): mostly right after "uhub0", sometimes later during rc. The
        GLASS kernel has no serial output, so a stall is detected as a screen
        that stays unchanged for stall_timeout seconds without showing the
        dashboard. Returns the running process and the last screen analysis
        (is_pda_ui_valid is False if every attempt timed out)."""
        analysis: Dict[str, Any] = {}
        for attempt in range(1, max_attempts + 1):
            # Use DEVNULL for stdout/stderr to avoid OS pipe buffer stalling
            proc = subprocess.Popen(
                self._qemu_cmd(),
                stdin=subprocess.PIPE,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                text=True,
                preexec_fn=os.setsid,
            )
            deadline = time.time() + boot_timeout
            last_frame, last_change = b"", time.time()
            stalled = False
            while time.time() < deadline:
                time.sleep(3.0)
                self._screendump(proc, ppm_path)
                analysis = self.analyze_framebuffer(ppm_path)
                if analysis.get("is_pda_ui_valid", False):
                    return proc, analysis
                try:
                    frame = Path(ppm_path).read_bytes()
                except OSError:
                    frame = b""
                if frame != last_frame:
                    last_frame, last_change = frame, time.time()
                elif time.time() - last_change > stall_timeout:
                    stalled = True
                    break
            reason = "stalled" if stalled else "timed out"
            print(f"[gui] boot {reason} (attempt {attempt}/{max_attempts}), restarting QEMU")
            if attempt == max_attempts:
                return proc, analysis
            proc.kill()
            proc.wait(timeout=2.0)
        raise AssertionError("unreachable")

    def analyze_framebuffer(self, ppm_path: str) -> Dict[str, Any]:
        """Performs deep pixel and color histogram analysis of captured framebuffer."""
        if not os.path.exists(ppm_path):
            return {
                "is_pda_ui_valid": False,
                "error": f"Screendump file not created: {ppm_path}",
            }

        with open(ppm_path, "rb") as f:
            magic = f.readline().strip()
            dim_line = f.readline().strip()
            maxval = f.readline().strip()
            data = f.read()

        dims = dim_line.split()
        if len(dims) != 2:
            return {"is_pda_ui_valid": False, "error": f"Invalid PPM dimensions: {dim_line}"}

        width, height = int(dims[0]), int(dims[1])
        total_pixels = width * height

        color_hist: Dict[Tuple[int, int, int], int] = {}
        for i in range(0, len(data), 3):
            rgb = (data[i], data[i + 1], data[i + 2])
            color_hist[rgb] = color_hist.get(rgb, 0) + 1

        unique_colors = len(color_hist)

        # Color Metrics:
        black_count = color_hist.get((0, 0, 0), 0)
        black_pct = (black_count * 100.0) / total_pixels

        # Slate-900 Dashboard Background: (8, 20, 40)
        bg_count = sum(cnt for c, cnt in color_hist.items() if c[0] < 20 and 15 <= c[1] <= 25 and 35 <= c[2] <= 45)
        bg_pct = (bg_count * 100.0) / total_pixels

        # Slate-800 Card Bodies: (24, 40, 56)
        card_count = sum(cnt for c, cnt in color_hist.items() if 20 <= c[0] <= 30 and 35 <= c[1] <= 45 and 50 <= c[2] <= 62)
        card_pct = (card_count * 100.0) / total_pixels

        # Accent Orange (Badge & Retro NES Card): (248, 112, 16) or (192, 64, 8)
        orange_count = sum(cnt for c, cnt in color_hist.items() if c[0] >= 180 and 50 <= c[1] <= 130 and c[2] <= 30)

        # Cyan / Emerald Highlights:
        cyan_count = sum(cnt for c, cnt in color_hist.items() if c[0] <= 70 and c[1] >= 170 and c[2] >= 200)

        # Emerald (pda_games PLAY button, SAVE badges): (16, 185, 129)
        green_count = sum(cnt for c, cnt in color_hist.items() if c[0] <= 40 and 170 <= c[1] <= 200 and 115 <= c[2] <= 145)

        is_valid = (
            width == 640
            and height == 480
            and unique_colors >= 8
            and black_pct < 50.0
            and card_pct >= 25.0
            and bg_pct >= 15.0
            and orange_count > 1000
        )

        return {
            "resolution": f"{width}x{height}",
            "unique_colors": unique_colors,
            "black_percentage": f"{black_pct:.1f}%",
            "background_slate900": f"{bg_pct:.1f}%",
            "cards_slate800": f"{card_pct:.1f}%",
            "card_pct_num": card_pct,
            "background_pct_num": bg_pct,
            "green_pixels": green_count,
            "orange_accent_pixels": orange_count,
            "cyan_highlight_pixels": cyan_count,
            "is_pda_ui_valid": is_valid,
        }

    def _save_failure_artifact(self, ppm_path: str, artifact_name: str):
        """Converts failed screendump to PNG and stores in test_reports directory."""
        dest_png = self.artifact_dir / artifact_name
        try:
            subprocess.run(["sips", "-s", "format", "png", ppm_path, "--out", str(dest_png)], capture_output=True)
        except Exception:
            pass
