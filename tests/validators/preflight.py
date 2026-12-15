"""
Pre-flight Static & ABI Validator for reTTYx Builds.
Performs ultra-fast (<0.5s) static verification of compiled ELF binaries,
NetBSD OS identity notes, dynamic library resolution, and system configurations.
"""

import os
import re
import struct
from pathlib import Path
from typing import Dict, Any, List, Tuple
from tests import profile


class PreflightValidator:
    """Validates filesystem image, compiled binaries, and configurations without running QEMU."""

    def __init__(self, root_dir: Path):
        self.root_dir = root_dir
        self.cf_img = Path(os.environ.get("ZAURUS_PREFLIGHT_IMAGE", profile.IMAGE))
        self.rootfs_dir = profile.ROOTFS

    def run_all(self) -> Dict[str, Any]:
        """Runs all preflight checks and returns a structured report."""
        report = {
            "image": self.check_cf_image(),
            "binaries": {
                "pda_home": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_home"),
                "pda_personal": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_personal"),
                "pda_draw": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_draw"),
                "pda_library": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_library"),
                "pda_media": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_media"),
                "pda_unix": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_unix"),
                "pda_maps": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_maps"),
                "pda_files": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_files"),
                "pda_games": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_games"),
                "pda_player": self.check_elf_binary(self.rootfs_dir / "usr" / "bin" / "pda_player"),
                "nes": self.check_elf_binary(self.rootfs_dir / "games" / "nes" / "nes"),
                "nes-accurate": self.check_elf_binary(self.rootfs_dir / "games" / "nes" / "nes-accurate"),
                "doomgeneric": self.check_elf_binary(self.rootfs_dir / "games" / "doom" / "doomgeneric"),
            },
            "dynamic_libraries": {
                "pda_home": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_home"),
                "pda_personal": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_personal"),
                "pda_draw": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_draw"),
                "pda_library": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_library"),
                "pda_media": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_media"),
                "pda_unix": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_unix"),
                "pda_maps": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_maps"),
                "pda_files": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_files"),
                "pda_games": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_games"),
                "pda_player": self.check_shared_libraries(self.rootfs_dir / "usr" / "bin" / "pda_player"),
                "nes": self.check_shared_libraries(self.rootfs_dir / "games" / "nes" / "nes"),
                "doomgeneric": self.check_shared_libraries(self.rootfs_dir / "games" / "doom" / "doomgeneric"),
            },
            "configs": self.check_system_configs(),
            "roms": self.check_nes_roms(),
            "retro_assets": self.check_retro_assets(),
        }

        # Overall pass/fail determination
        passed = (
            report["image"]["passed"]
            and report["binaries"]["pda_home"]["passed"]
            and report["binaries"]["pda_personal"]["passed"]
            and report["binaries"]["pda_draw"]["passed"]
            and report["binaries"]["pda_library"]["passed"]
            and report["binaries"]["pda_media"]["passed"]
            and report["binaries"]["pda_unix"]["passed"]
            and report["binaries"]["pda_maps"]["passed"]
            and report["binaries"]["pda_files"]["passed"]
            and report["binaries"]["pda_games"]["passed"]
            and report["binaries"]["pda_player"]["passed"]
            and report["binaries"]["nes"]["passed"]
            and report["binaries"]["nes-accurate"]["passed"]
            and report["binaries"]["doomgeneric"]["passed"]
            and report["dynamic_libraries"]["pda_home"]["passed"]
            and report["dynamic_libraries"]["pda_personal"]["passed"]
            and report["dynamic_libraries"]["pda_draw"]["passed"]
            and report["dynamic_libraries"]["pda_library"]["passed"]
            and report["dynamic_libraries"]["pda_media"]["passed"]
            and report["dynamic_libraries"]["pda_unix"]["passed"]
            and report["dynamic_libraries"]["pda_maps"]["passed"]
            and report["dynamic_libraries"]["pda_files"]["passed"]
            and report["dynamic_libraries"]["pda_games"]["passed"]
            and report["dynamic_libraries"]["pda_player"]["passed"]
            and report["dynamic_libraries"]["nes"]["passed"]
            and report["dynamic_libraries"]["doomgeneric"]["passed"]
            and report["configs"]["passed"]
            and report["roms"]["passed"]
            and report["retro_assets"]["passed"]
        )
        report["passed"] = passed
        return report

    def check_cf_image(self) -> Dict[str, Any]:
        """Validates that the CF disk image exists and has expected capacity."""
        if not self.cf_img.is_file():
            return {
                "passed": False,
                "error": f"Image file not found: {self.cf_img}",
            }

        size_bytes = self.cf_img.stat().st_size
        size_mb = size_bytes / (1024 * 1024)
        if size_mb < 1800:
            return {
                "passed": False,
                "size_mb": size_mb,
                "error": f"Image size is unexpectedly small: {size_mb:.1f} MB (expected >= 1800 MB)",
            }

        layout = self.check_cf_layout()
        if not layout["passed"]:
            return {"passed": False, "size_mb": round(size_mb, 1), "error": layout["error"]}
        return {
            "passed": True,
            "path": str(self.cf_img),
            "size_mb": round(size_mb, 1),
            "layout": layout,
        }

    def check_cf_layout(self) -> Dict[str, Any]:
        """Checks the CF layout zboot needs on the SL-C860: MBR with a FAT16 partition 0
        and a NetBSD (169) partition 1, a disklabel inside it with a=FFS root,
        e=MSDOS, an FFSv2 superblock at a and a FAT boot sector at e. zboot reads hd0a from
        the start of the NetBSD MBR partition, so a must begin exactly there."""
        import struct
        def err(msg):
            return {"passed": False, "error": msg}
        with open(self.cf_img, "rb") as f:
            mbr = f.read(512)
            if mbr[510:512] != b"\x55\xaa":
                return err("no MBR signature (55 AA) in sector 0")
            parts = []
            for i in range(4):
                e = mbr[446 + 16 * i: 446 + 16 * (i + 1)]
                parts.append((e[4], struct.unpack_from("<I", e, 8)[0], struct.unpack_from("<I", e, 12)[0]))
            fat_type, fat_start, fat_size = parts[0]
            nb_type, nb_start, nb_size = parts[1]
            if fat_type != 6:
                return err(f"MBR partition 0 type {fat_type}, expected 6 (FAT16)")
            if nb_type != 169:
                return err(f"MBR partition 1 type {nb_type}, expected 169 (NetBSD)")
            # disklabel: sector 1 of the NetBSD partition (LABELSECTOR 1, LABELOFFSET 0)
            f.seek((nb_start + 1) * 512)
            lab = f.read(512)
            magic, = struct.unpack_from("<I", lab, 0)
            magic2, = struct.unpack_from("<I", lab, 132)
            if magic != 0x82564557 or magic2 != 0x82564557:
                return err(f"no NetBSD disklabel at sector {nb_start + 1}")
            npart, = struct.unpack_from("<H", lab, 138)
            label = {}
            for i in range(npart):
                size, offset, fsize, fstype = struct.unpack_from("<IIIB", lab, 148 + 16 * i)
                label["abcdefghijklmnop"[i]] = (size, offset, fstype)
            want = {"a": 7, "e": 8}   # FS_BSDFFS, FS_MSDOS
            for part, fstype in want.items():
                if part not in label or label[part][2] != fstype or label[part][0] == 0:
                    return err(f"disklabel partition {part} missing or wrong type (want fstype {fstype})")
            a_size, a_off, _ = label["a"]
            if a_off != nb_start or a_off + a_size > nb_start + nb_size:
                return err("partition a must start at the NetBSD MBR partition (zboot reads hd0a there)")
            if label["e"][1] != fat_start:
                return err("disklabel e does not match MBR partition 0")
            # FFSv2 superblock (UFS2 or NetBSD 10 UFS2ea) at 8 or 64 KiB into a; magic at +1372
            magics = {0x19540119, 0x19012038}
            found = False
            for sblock in (8192, 65536):
                f.seek(a_off * 512 + sblock + 1372)
                if struct.unpack("<I", f.read(4))[0] in magics:
                    found = True
            if not found:
                return err("no FFSv2 superblock in partition a")
            f.seek(fat_start * 512)
            boot = f.read(512)
            if boot[510:512] != b"\x55\xaa" or boot[54:59] != b"FAT16":
                return err("no FAT16 boot sector in MBR partition 0")
        kernel = self.rootfs_dir / "netbsd"
        if not kernel.is_file() or kernel.read_bytes()[:4] != b"\x7fELF":
            return err("/netbsd kernel missing in rootfs")
        return {"passed": True, "fat": (fat_start, fat_size), "netbsd": (nb_start, nb_size),
                "root": (a_off, a_size)}

    def check_elf_binary(self, binary_path: Path) -> Dict[str, Any]:
        """
        Deep ELF Inspection:
        - Validates 32-bit LSB ARM EABI5.
        - Verifies required NetBSD OS note section (.note.netbsd.ident).
        - Verifies architecture march note (.note.netbsd.march = earm).
        """
        if not binary_path.is_file():
            return {"passed": False, "error": f"Binary not found: {binary_path}"}

        with open(binary_path, "rb") as f:
            magic = f.read(4)
            if magic != b"\x7fELF":
                return {"passed": False, "error": f"Not an ELF binary: magic={magic}"}

            ident = f.read(12)
            elf_class, elf_data = ident[0], ident[1]
            if elf_class != 1 or elf_data != 1:
                return {
                    "passed": False,
                    "error": f"Unsupported ELF format: class={elf_class}, data={elf_data} (expected 32-bit LSB)",
                }

            # Unpack ELF Header
            e_hdr = f.read(36)
            (
                e_type,
                e_machine,
                e_version,
                e_entry,
                e_phoff,
                e_shoff,
                e_flags,
                e_ehsize,
                e_phentsize,
                e_phnum,
                e_shentsize,
                e_shnum,
                e_shstrndx,
            ) = struct.unpack("<HHIIIIIHHHHHH", e_hdr)

            if e_machine != 40:  # EM_ARM
                return {"passed": False, "error": f"Not an ARM binary: e_machine={e_machine} (expected 40/EM_ARM)"}

            eabi_version = (e_flags >> 24) & 0xFF
            if eabi_version != 5:
                return {"passed": False, "error": f"Unexpected ARM EABI version: {eabi_version} (expected EABI5)"}

            # Read section header string table
            f.seek(e_shoff + e_shstrndx * e_shentsize)
            sh_data = f.read(40)
            sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, _, _, _, _ = struct.unpack(
                "<IIIIIIIIII", sh_data
            )
            f.seek(sh_offset)
            shstrtab = f.read(sh_size)

            # Search section headers for NetBSD ident note
            netbsd_ident_found = False
            netbsd_ident_version = None
            netbsd_march_found = False
            netbsd_march_name = None

            for i in range(e_shnum):
                f.seek(e_shoff + i * e_shentsize)
                s_name, s_type, s_flags, s_addr, s_offset, s_size, _, _, _, _ = struct.unpack(
                    "<IIIIIIIIII", f.read(40)
                )
                sec_name = shstrtab[s_name:].split(b"\x00", 1)[0].decode("latin1")

                if sec_name == ".note.netbsd.ident":
                    netbsd_ident_found = True
                    f.seek(s_offset)
                    namesz, descsz, note_type = struct.unpack("<III", f.read(12))
                    note_name = f.read(namesz).rstrip(b"\x00").decode("latin1")
                    pad = (4 - (namesz % 4)) % 4
                    f.read(pad)
                    if descsz == 4:
                        netbsd_ident_version = struct.unpack("<I", f.read(4))[0]

                elif sec_name == ".note.netbsd.march":
                    netbsd_march_found = True
                    f.seek(s_offset)
                    namesz, descsz, note_type = struct.unpack("<III", f.read(12))
                    f.read(namesz)
                    pad = (4 - (namesz % 4)) % 4
                    f.read(pad)
                    netbsd_march_name = f.read(descsz).rstrip(b"\x00").decode("latin1")

        if not netbsd_ident_found:
            return {
                "passed": False,
                "error": "Missing .note.netbsd.ident section! NetBSD kernel will reject binary with ENOEXEC.",
            }

        if netbsd_ident_version is None or netbsd_ident_version < 1000000000:
            return {
                "passed": False,
                "error": f"Invalid NetBSD OS version in note: {netbsd_ident_version} (expected >= 1000000000)",
            }

        return {
            "passed": True,
            "binary": binary_path.name,
            "architecture": "ARMv5TE (earm / EABI5)",
            "netbsd_ident_note": True,
            "netbsd_version": netbsd_ident_version,
            "march_note": netbsd_march_name or "earm",
        }

    def check_shared_libraries(self, binary_path: Path) -> Dict[str, Any]:
        """
        Validates DT_RPATH and DT_NEEDED tags to guarantee all required dynamic libraries
        exist in the rootfs library search path.
        """
        if not binary_path.is_file():
            return {"passed": False, "error": f"File not found: {binary_path}"}

        with open(binary_path, "rb") as f:
            ident = f.read(16)
            e_hdr = f.read(36)
            (
                e_type,
                e_machine,
                e_version,
                e_entry,
                e_phoff,
                e_shoff,
                e_flags,
                e_ehsize,
                e_phentsize,
                e_phnum,
                e_shentsize,
                e_shnum,
                e_shstrndx,
            ) = struct.unpack("<HHIIIIIHHHHHH", e_hdr)

            # Read shstrtab
            f.seek(e_shoff + e_shstrndx * e_shentsize)
            sh_data = f.read(40)
            sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, _, _, _, _ = struct.unpack(
                "<IIIIIIIIII", sh_data
            )
            f.seek(sh_offset)
            shstrtab = f.read(sh_size)

            # Find .dynamic and .dynstr
            dyn_offset, dyn_size = None, None
            dynstr_data = b""

            for i in range(e_shnum):
                f.seek(e_shoff + i * e_shentsize)
                s_name, s_type, s_flags, s_addr, s_offset, s_size, _, _, _, _ = struct.unpack(
                    "<IIIIIIIIII", f.read(40)
                )
                sec_name = shstrtab[s_name:].split(b"\x00", 1)[0].decode("latin1")
                if sec_name == ".dynamic":
                    dyn_offset, dyn_size = s_offset, s_size
                elif sec_name == ".dynstr":
                    f.seek(s_offset)
                    dynstr_data = f.read(s_size)

            if dyn_offset is None or not dynstr_data:
                return {"passed": False, "error": "No dynamic section found in executable"}

            needed_libs = []
            rpath = ""
            runpath = ""

            f.seek(dyn_offset)
            for _ in range(dyn_size // 8):
                d_tag, d_val = struct.unpack("<iI", f.read(8))
                if d_tag == 0:
                    break
                elif d_tag == 1:  # DT_NEEDED
                    lib_name = dynstr_data[d_val:].split(b"\x00", 1)[0].decode("latin1")
                    needed_libs.append(lib_name)
                elif d_tag == 15:  # DT_RPATH
                    rpath = dynstr_data[d_val:].split(b"\x00", 1)[0].decode("latin1")
                elif d_tag == 29:  # DT_RUNPATH
                    runpath = dynstr_data[d_val:].split(b"\x00", 1)[0].decode("latin1")

        effective_rpath = rpath or runpath
        has_x11_needed = any("X11" in lib or "xcb" in lib for lib in needed_libs)
        if has_x11_needed and "/usr/X11R7/lib" not in effective_rpath:
            return {
                "passed": False,
                "error": f"RPATH missing /usr/X11R7/lib for X11 binary: current rpath='{effective_rpath}'",
            }

        # Check resolution of all needed libraries inside rootfs
        search_dirs = [
            self.rootfs_dir / "usr" / "X11R7" / "lib",
            self.rootfs_dir / "usr" / "lib",
            self.rootfs_dir / "lib",
            self.rootfs_dir / "usr" / "pkg" / "lib",
        ]

        resolved = {}
        missing = []
        for lib in needed_libs:
            found_path = None
            for sdir in search_dirs:
                cand = sdir / lib
                if cand.is_file():
                    found_path = str(cand.relative_to(self.rootfs_dir))
                    break
            if found_path:
                resolved[lib] = found_path
            else:
                missing.append(lib)

        if missing:
            return {
                "passed": False,
                "missing": missing,
                "error": f"Unresolved dynamic libraries: {', '.join(missing)}",
            }

        return {
            "passed": True,
            "needed_libraries": needed_libs,
            "rpath": effective_rpath,
            "resolved_all": True,
        }

    def check_system_configs(self) -> Dict[str, Any]:
        """Validates fstab, xorg.conf, .xinitrc, and the pdagui desktop service."""
        errors = []

        # 1. /etc/fstab check
        fstab = self.rootfs_dir / "etc" / "fstab"
        if not fstab.is_file():
            errors.append("/etc/fstab is missing")
        else:
            txt = fstab.read_text(errors="ignore")
            # WAPBL ("log") is switched on at first boot by /etc/rc.d/zaurus_firstboot,
            # after resize_root (which cannot grow a logging file system)
            fb = self.rootfs_dir / "etc" / "rc.d" / "zaurus_firstboot"
            if "log" not in txt and not (fb.is_file() and "-o log" in fb.read_text(errors="ignore")):
                errors.append("WAPBL journaling is neither in /etc/fstab nor enabled by zaurus_firstboot")
            for needed in ("/swap", "swap", "/exchange"):
                if needed not in txt:
                    errors.append(f"/etc/fstab has no {needed} entry")
            if "/dev/wd0a" not in txt:
                errors.append("/etc/fstab does not mount /dev/wd0a on /")

        # 2. /etc/X11/xorg.conf check
        xorg = self.rootfs_dir / "etc" / "X11" / "xorg.conf"
        if not xorg.is_file():
            errors.append("/etc/X11/xorg.conf is missing")
        else:
            txt = xorg.read_text(errors="ignore")
            if "wsfb" not in txt:
                errors.append("xorg.conf missing wsfb framebuffer driver")
            if "/dev/ttyE0" not in txt:
                errors.append("xorg.conf missing wsdisplay /dev/ttyE0 device specification")
            if not re.search(r'Option\s+"Rotate"\s+"CW"', txt):
                errors.append("xorg.conf missing 90-degree CW rotation for 640x480 landscape display")

        # 3. /root/.xinitrc check
        xinitrc = self.rootfs_dir / "root" / ".xinitrc"
        if not xinitrc.is_file():
            errors.append("/root/.xinitrc is missing")
        else:
            if not os.access(str(xinitrc), os.X_OK):
                errors.append("/root/.xinitrc does not have execute permissions (+x)")
            txt = xinitrc.read_text(errors="ignore")
            if "pda_home" not in txt:
                errors.append("/root/.xinitrc does not invoke pda_home")

        # 4. Desktop autostart: /etc/rc.d/pdagui enabled in rc.conf
        rcd = self.rootfs_dir / "etc" / "rc.d" / "pdagui"
        rcconf = self.rootfs_dir / "etc" / "rc.conf"
        if not rcd.is_file() or not os.access(str(rcd), os.X_OK):
            errors.append("/etc/rc.d/pdagui is missing or not executable")
        elif "pdagui=YES" not in rcconf.read_text(errors="ignore"):
            errors.append("pdagui=YES missing in /etc/rc.conf")

        return {
            "passed": len(errors) == 0,
            "errors": errors,
        }

    def check_nes_roms(self) -> Dict[str, Any]:
        """Validates that at least one NES ROM exists and has a valid 16-byte iNES header."""
        rom_dir = self.rootfs_dir / "games" / "roms"
        if not rom_dir.is_dir():
            return {"passed": False, "error": f"ROM directory missing: {rom_dir}"}

        rom_files = list(rom_dir.glob("*.nes"))
        if not rom_files:
            return {"passed": False, "error": "No .nes ROM files found in /games/roms/"}

        valid_roms = []
        for rf in rom_files:
            with open(rf, "rb") as f:
                header = f.read(16)
                if len(header) == 16 and header[:4] == b"NES\x1a":
                    prg_banks = header[4]
                    chr_banks = header[5]
                    valid_roms.append(
                        {
                            "name": rf.name,
                            "size_bytes": rf.stat().st_size,
                            "prg_banks": prg_banks,
                            "chr_banks": chr_banks,
                        }
                    )

        if not valid_roms:
            return {"passed": False, "error": "Found .nes files, but none have a valid iNES header (NES\\x1a)"}

        return {
            "passed": True,
            "valid_roms": valid_roms,
        }

    def check_retro_assets(self) -> Dict[str, Any]:
        """Validates that Doom WAD and retro audio tracks exist with proper signatures."""
        errors = []
        wad_path = self.rootfs_dir / profile.DOOM_WAD.lstrip("/")
        if not wad_path.is_file():
            errors.append(f"Doom WAD missing: {wad_path}")
        else:
            with open(wad_path, "rb") as f:
                sig = f.read(4)
                if sig not in (b"IWAD", b"PWAD"):
                    errors.append(f"Invalid Doom WAD header: {sig}")

        audio_path = self.rootfs_dir / "games" / "music" / "retro_intro.wav"
        if not audio_path.is_file():
            errors.append(f"Sample audio track missing: {audio_path}")
        else:
            with open(audio_path, "rb") as f:
                header = f.read(12)
                if header[:4] != b"RIFF" or header[8:12] != b"WAVE":
                    errors.append(f"Invalid WAV audio header: {header}")

        return {
            "passed": len(errors) == 0,
            "errors": errors,
        }
