"""Annotate Ghidra decompiled C for a raw image: add the stored word next to each DAT_ label.

Usage: ghidra_annotate_literals.py <image.bin> <decompiled dir> <image base in Ghidra>
Writes <name>.ann.c next to each fn_*.c. Labels are kept; the word is a comment only.
"""
import glob
import os
import re
import struct
import sys

image, directory, base = open(sys.argv[1], "rb").read(), sys.argv[2], int(sys.argv[3], 16)
label = re.compile(r"DAT_([0-9a-f]{8})")
annotated = 0


def word(name):
    offset = int(name, 16) - base
    if 0 <= offset <= len(image) - 4:
        return struct.unpack_from("<I", image, offset)[0]
    return None


for path in sorted(glob.glob(os.path.join(directory, "fn_*.c"))):
    text = open(path).read()
    values = {}
    for name in label.findall(text):
        if name not in values:
            value = word(name)
            values[name] = "" if value is None else " /*=0x%x*/" % value
    out = label.sub(lambda m: "DAT_" + m.group(1) + values[m.group(1)], text)
    annotated += sum(1 for v in values.values() if v)
    open(path[:-2] + ".ann.c", "w").write(out)

print("annotated label uses with a stored word: %d" % annotated)
