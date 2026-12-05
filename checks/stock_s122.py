# /// script
# requires-python = ">=3.10"
# dependencies = ["intelhex==2.3.0"]
# ///
"""Compare only the older C548 DFU body with the published Nordic 8.1.1 bytes."""
import argparse
import hashlib
import io
from pathlib import Path
import struct
import sys
import zipfile

from intelhex import IntelHex

ZIP_SHA = "2867d5ebc14a3064b6f47eac0e04b6221844b3d4455caaa7a58180cc297b997e"
MEMBER = "s122_nrf52_8.1.1_softdevice.hex"
START, END = 0x1000, 0x1B46C


def compare(dfu, reference):
    archive = reference.read_bytes()
    if hashlib.sha256(archive).hexdigest() != ZIP_SHA:
        raise ValueError("reference is not the measured Nordic 8.1.1 ZIP")
    with zipfile.ZipFile(io.BytesIO(archive)) as bundle:
        image = IntelHex(io.StringIO(bundle.read(MEMBER).decode("ascii")))
    if (START, END) not in image.segments():
        raise ValueError("expected contiguous, explicitly addressed stock interval")
    data = dfu.read_bytes()
    if len(data) < 32 or data[:10] != b"\x02\x01MPR05_D0":
        raise ValueError("expected a clear C548 DFU")
    base, size = struct.unpack_from(">II", data, 17)
    if (base, base + size) != (START, END) or len(data) < 32 + size:
        raise ValueError("declared DFU body does not span the complete 8.1.1 interval")
    stock = image.tobinarray(start=START, end=END - 1).tobytes()
    body = data[32:32 + size]
    different = sum(a != b for a, b in zip(body, stock, strict=True))
    print(f"body_bytes={size} explicitly_compared={len(stock)} different={different} "
          f"dfu_body_sha256={hashlib.sha256(body).hexdigest()}")
    return int(different != 0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dfu", type=Path)
    parser.add_argument("reference_zip", type=Path)
    args = parser.parse_args()
    try:
        sys.exit(compare(args.dfu, args.reference_zip))
    except (ValueError, OSError) as exc:
        sys.exit(f"Cannot compare: {exc}")
