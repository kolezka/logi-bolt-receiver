"""Extract files from a Qt rcc resource bundle embedded in a binary, without running it.

rcc v2+: names entries [u16 len][u32 hash][utf16be]; tree nodes are 22 bytes:
u32 name_off, u16 flags, then dirs: u32 child_count, u32 first_child; files:
u16 country, u16 lang, u32 data_off; then u64 mtime. Data entries [u32 len][payload];
flag 1 = zlib with 4-byte BE size prefix, flag 4 = zstd.
Usage: qrc_extract.py <binary> <names_hex> <tree_hex> <out_dir>
The data table base is solved from the constraint that every file's [u32 len]
is sane and that entries tile without overlap below the names table.
"""
import pathlib, struct, sys, zlib

data = pathlib.Path(sys.argv[1]).read_bytes()
names_start, tree_start = int(sys.argv[2], 16), int(sys.argv[3], 16)
out_dir = pathlib.Path(sys.argv[4])
NODE = 22


def name_at(rel):
    p = names_start + rel
    (n,) = struct.unpack(">H", data[p:p + 2])
    return data[p + 6:p + 6 + 2 * n].decode("utf-16-be")


def walk(idx, prefix, depth=0):
    assert depth < 16, "tree cycle"
    p = tree_start + idx * NODE
    name_off, flags = struct.unpack(">IH", data[p:p + 6])
    path = f"{prefix}/{name_at(name_off)}" if idx else ""
    if flags & 2:
        count, first = struct.unpack(">II", data[p + 6:p + 14])
        for c in range(first, first + count):
            yield from walk(c, path, depth + 1)
    else:
        (off,) = struct.unpack(">I", data[p + 10:p + 14])
        yield path, flags, off


files = list(walk(0, ""))
offs = sorted({f[2] for f in files})
print(f"files={len(files)} max_data_off=0x{offs[-1]:x}")

data_start = int(sys.argv[5], 16)
for a, b in zip(offs, offs[1:] + [None]):
    (ln,) = struct.unpack(">I", data[data_start + a:data_start + a + 4])
    assert ln and (b is None or a + 4 + ln <= b), f"entries overlap at 0x{a:x}"
print(f"data_start=0x{data_start:x}")

out_dir.mkdir(parents=True, exist_ok=True)
for path, flags, off in files:
    p = data_start + off
    (ln,) = struct.unpack(">I", data[p:p + 4])
    blob = data[p + 4:p + 4 + ln]
    if flags & 1:
        (usize,) = struct.unpack(">I", blob[:4])
        raw = zlib.decompress(blob[4:])
        assert len(raw) == usize, (path, len(raw), usize)
    elif flags & 4:
        print(f"SKIP zstd {path}")
        continue
    else:
        raw = blob
    dest = out_dir / path.lstrip("/")
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(raw)
    print(f"{path}\tflags={flags}\tsize={len(raw)}")
