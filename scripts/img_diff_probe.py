"""Search Cortex-M images for radio and crypto signature constants.

usage: img_diff_probe.py <image> [<image> ...]
Patterns: BLE access address, AES S-box, CRC-32 polynomials, plain protocol names.
A built buffer holding every pattern must be found once each, or the search is invalid.
"""
import struct
import sys

PATTERNS = {
    "ble_aa_le": bytes.fromhex("71917d6b"),
    "ble_aa_be": bytes.fromhex("6b7d9171"),
    "ble_presync_le": bytes.fromhex("d6be898e"),
    "ble_presync_be": bytes.fromhex("8e89bed6"),
    "aes_sbox": bytes.fromhex("637c777bf26b6fc5"),
    "aes_inv_sbox": bytes.fromhex("52096ad53036a538"),
    "crc32_reflected": bytes.fromhex("2083b8ed"),
    "crc32_straight": bytes.fromhex("04c11db7"),
    "ascii_ble": b"BLE",
    "ascii_esb": b"ESB",
    "ascii_softdevice": b"SoftDevice",
}


def hits(hay, needle):
    out, i = [], hay.find(needle)
    while i != -1 and len(out) < 8:
        out.append(i)
        i = hay.find(needle, i + 1)
    return out


# Positive control: each pattern sits once at a known offset, framed by a filler byte
# that never appears in the patterns.
filler = b"\x00\xff"
control, expected = b"", {}
for n, p in PATTERNS.items():
    expected[n] = [len(control) + len(filler)]
    control += filler + p + filler
bad = {n: hits(control, p) for n, p in PATTERNS.items() if hits(control, p) != expected[n]}
print("control:", "ok" if not bad else f"INVALID, got {bad}")
if bad:
    sys.exit(2)

for path in sys.argv[1:]:
    d = open(path, "rb").read()
    print(f"== {path} len={len(d)}")
    for n, p in PATTERNS.items():
        h = hits(d, p)
        if h:
            print(f"  {n:18s} {[hex(x) for x in h]}")
    for o in range(0, len(d) - 3, 2):
        pass
    a = [hex(struct.unpack_from("<I", d, o)[0]) for o in range(0, 0x40, 4)]
    print("  first 16 vector words:", " ".join(a))
