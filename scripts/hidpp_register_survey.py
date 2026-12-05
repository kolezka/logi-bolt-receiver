"""Read-only HID++ 1.0 register survey of a Logitech receiver.

Usage: hidpp_register_survey.py [<hidraw path>] [--registers 0xNN,...]

Only reads. It sends short HID++ 1.0 register reads (report 0x10, register read
function 0x81) and never writes a register. Default device: /dev/hidraw2.
"""
import os
import select
import sys
import time


def parse_args(argv):
    path = "/dev/hidraw2"
    regs = None
    rest = list(argv)
    while rest:
        a = rest.pop(0)
        if a == "--registers":
            regs = [int(x, 0) for x in rest.pop(0).split(",") if x]
        elif a.startswith("/dev/"):
            path = a
    return path, regs


def query(fd, reg, sub=0x81):
    req = bytes([0x10, 0xFF, sub, reg]) + b"\x00\x00\x00"
    os.write(fd, req)
    end = time.time() + 0.5
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.1)
        if not r:
            continue
        d = os.read(fd, 64)
        if d[1] == 0xFF and d[2] in (sub, 0x8F) and d[3] == reg:
            return d
    return None


def main():
    path, regs = parse_args(sys.argv[1:])
    if regs is None:
        regs = list(range(0x00, 0x100))
    fd = os.open(path, os.O_RDWR)
    try:
        print(f"device: {path}")
        for reg in regs:
            d = query(fd, reg)
            value = d.hex(" ") if d else "no reply"
            print(f"reg 0x{reg:02x}: {value}")
    finally:
        os.close(fd)


if __name__ == "__main__":
    main()
