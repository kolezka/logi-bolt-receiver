import os, select, sys, time
fd = os.open("/dev/hidraw2", os.O_RDWR)
def q(sub, reg, params=b"\x00\x00\x00"):
    req = bytes([0x10, 0xFF, sub, reg]) + params[:3].ljust(3, b"\x00")
    os.write(fd, req)
    end = time.time() + 1.0
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.2)
        if not r: continue
        d = os.read(fd, 64)
        if d[1] == 0xFF and d[2] in (sub, 0x8F) and (d[3] == reg or d[2] == 0x8F):
            return d
    return None
probes = [("fw F1/01 major", 0x81, 0xF1, b"\x01"), ("fw F1/02 build", 0x81, 0xF1, b"\x02"),
          ("fw F1/03 ?", 0x81, 0xF1, b"\x03"), ("fw F1/04 bootldr", 0x81, 0xF1, b"\x04"),
          ("notif 00", 0x81, 0x00, b""), ("conn 02", 0x81, 0x02, b""),
          ("unique id B5/03 (long)", 0x83, 0xB5, b"\x03"), ("pair info B5/50 (long)", 0x83, 0xB5, b"\x50"),
          ("pair info B5/51 (long)", 0x83, 0xB5, b"\x51")]
for name, sub, reg, p in probes:
    d = q(sub, reg, p)
    print(f"{name:26s}", d.hex(" ") if d else "no reply")
