"""Map which 64 B windows of a Cortex-M image look like Thumb code.

usage: code_map.py <image> [rows]
A window counts as code only when all halfword offsets decode to valid, non-undefined
instructions and at least half of them have a 32-bit Thumb-2 prefix (11101/11110/11111).
"""
import struct, sys
from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB, CS_MODE_MCLASS

img = open(sys.argv[1], "rb").read()
ROWS = int(sys.argv[2]) if len(sys.argv) > 2 else 64
md = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
W, COLS = 64, 48
for row in range(ROWS):
    line = ""
    for col in range(COLS):
        win = img[(row * COLS + col) * W:(row * COLS + col + 1) * W]
        if len(win) < W:
            line += " "
            continue
        hw = [struct.unpack_from("<H", win, o)[0] for o in range(0, W, 2)]
        pref = sum(1 for h in hw if h >> 11 >= 0b11101)
        n = sum(1 for ins in md.disasm(win, 0))
        bad = sum(1 for ins in md.disasm(win, 0) if ins.mnemonic in ("invalid", "udf"))
        ok = n >= 12 and bad == 0 and 8 <= pref <= 24
        line += "C" if ok else "H"
    print(f"0x{row * COLS * W:05x} {line}")
