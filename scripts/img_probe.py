"""Probe a raw Cortex-M image: vector table and disassembly at given file offsets.

usage: img_probe.py <image> [0xADDR:COUNT ...]   (COUNT instructions, decode starts at 0xADDR)
"""
import struct, sys
from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB, CS_MODE_MCLASS

img = open(sys.argv[1], "rb").read()
vals = struct.unpack_from("<16I", img, 0)
print(f"SP=0x{vals[0]:08x} Reset=0x{vals[1]:08x}")
md = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
for spec in sys.argv[2:]:
    a, _, cnt = spec.partition(":")
    a, cnt = int(a, 0), int(cnt or 30)
    print(f"--- code at 0x{a:x}")
    for i, ins in enumerate(md.disasm(img[a:], a)):
        if i >= cnt:
            break
        print(f"0x{ins.address:06x}  {ins.mnemonic} {ins.op_str}")
