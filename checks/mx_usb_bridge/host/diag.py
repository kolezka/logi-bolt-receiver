"""Read the bridge counters from its USB feature report.

Usage: python3 -I diag.py /dev/hidrawN   (the hidraw node of the S3 bridge)
"""
import fcntl
import struct
import sys

STAGES = {1: "boot", 2: "wait", 3: "connected", 4: "encrypted", 5: "hid_found", 6: "subscribed", 7: "stopped"}
NAMES = "connects enc_ok notifies bad_len usb_sent usb_failed usb_unmounted disconnects".split()


def hidiocgfeature(size):
    return (3 << 30) | (size << 16) | (ord("H") << 8) | 0x07


buf = bytearray(33)
with open(sys.argv[1], "rb+", buffering=0) as f:
    n = fcntl.ioctl(f, hidiocgfeature(len(buf)), buf, True)
d = bytes(buf[1:])
version, stage, last_reason, fatal = d[0:4]
print("bytes", n, "version", version, "stage", STAGES.get(stage, stage), "last_reason", last_reason, "fatal", fatal)
print(dict(zip(NAMES, struct.unpack_from("<8H", d, 4))), "last_len", d[20])
