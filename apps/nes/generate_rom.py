#!/usr/bin/env python3
"""
Generate minimal valid homebrew NES ROM (Mapper 0 / NROM) for testing InfoNES on Zaurus.
"""

import sys
import struct
from pathlib import Path

def generate_rom(output_path: Path):
    header = struct.pack('<4sBBBB8s', b'NES\x1a', 1, 1, 0, 0, b'\x00' * 8)

    # PRG ROM (16384 bytes)
    prg = bytearray(16384)

    # 6502 code at $8000
    code = bytes([
        0x78,             # SEI
        0xD8,             # CLD
        0xA9, 0x00,       # LDA #$00
        0x8D, 0x00, 0x20, # STA $2000
        0x8D, 0x01, 0x20, # STA $2001

        # Set palette: PPUADDR = $3F00
        0xA9, 0x3F,
        0x8D, 0x06, 0x20,
        0xA9, 0x00,
        0x8D, 0x06, 0x20,

        # Write palette data: bg = black (0x0f), colors = cyan (0x2c), orange (0x27), white (0x30)
        0xA9, 0x0F, 0x8D, 0x07, 0x20,
        0xA9, 0x2C, 0x8D, 0x07, 0x20,
        0xA9, 0x27, 0x8D, 0x07, 0x20,
        0xA9, 0x30, 0x8D, 0x07, 0x20,

        # Enable BG and sprites: PPUMASK = $1E, PPUCTRL = $80
        0xA9, 0x1E,
        0x8D, 0x01, 0x20,
        0xA9, 0x80,
        0x8D, 0x00, 0x20,

        # Infinite loop
        0x4C, 0x1E, 0x80  # JMP $801E
    ])

    prg[0:len(code)] = code

    # Reset & Interrupt Vectors at $3FFA-$3FFF (addresses $FFFA-$FFFF)
    prg[0x3FFA:0x3FFA + 6] = struct.pack('<HHH', 0x8000, 0x8000, 0x8000)

    # CHR ROM (8192 bytes) - simple pattern blocks
    chr_rom = bytearray(8192)
    for i in range(16, 256):
        chr_rom[i * 16]     = 0xFF
        chr_rom[i * 16 + 7] = 0xFF
        for r in range(1, 7):
            chr_rom[i * 16 + r] = 0x81

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with open(output_path, 'wb') as f:
        f.write(header + prg + chr_rom)

    print(f"Generated NES ROM at {output_path} ({len(header + prg + chr_rom)} bytes)")

if __name__ == '__main__':
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("retro_zaurus.nes")
    generate_rom(out)
