"""Read public SoftDevice build metadata from the two studied Bolt distribution files."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys


def inspect_file(path):
    data = path.read_bytes()
    if len(data) < 32 or data[:10] != b"\x02\x01MPR05_D0":
        raise ValueError("not a supported clear C548 package")
    base, length = struct.unpack_from(">II", data, 17)
    if base != 0x1000 or not 0x2018 <= length <= len(data) - 32:
        raise ValueError("invalid candidate body range")
    body = memoryview(data)[32:32 + length]
    info = body[0x2000:]
    if not 0x18 <= info[0] <= len(info) or struct.unpack_from("<I", info, 4)[0] != 0x51B1E5DB:
        raise ValueError("unrecognized SoftDevice information structure")
    size, = struct.unpack_from("<I", info, 8)
    fwid, = struct.unpack_from("<H", info, 12)
    variant, version = struct.unpack_from("<II", info, 16)
    major, rest = divmod(version, 1_000_000)
    minor, patch = divmod(rest, 1000)
    return {"file_sha256": hashlib.sha256(data).hexdigest(), "info_payload_offset": 0x2000,
            "sd_size_field": size, "fwid": f"0x{fwid:04x}", "variant_id": variant,
            "version": f"{major}.{minor}.{patch}"}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(inspect_file(args.file), sort_keys=True))
    except (OSError, ValueError) as error:
        print(f"Cannot decode metadata: {error}", file=sys.stderr)
        sys.exit(1)
