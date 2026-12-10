"""Log key press and release from the bridge input device. Only modifier names are recorded.

Usage: python3 -I events.py SECONDS
The window is checked after each event, so stop the logger yourself if no key arrives.
"""
import struct
import sys
import time

DEV = "/dev/input/by-id/usb-Receiver_research_S3_BLE_keyboard_bridge_LAB-BRIDGE-event-kbd"
MODS = {29: "LEFTCTRL", 42: "LEFTSHIFT", 54: "RIGHTSHIFT", 56: "LEFTALT",
        97: "RIGHTCTRL", 100: "RIGHTALT", 125: "LEFTMETA", 126: "RIGHTMETA"}
FMT = "llHHi"
SZ = struct.calcsize(FMT)

end = time.monotonic() + float(sys.argv[1])
with open(DEV, "rb", buffering=0) as f:
    print(time.strftime("%H:%M:%S"), "watching", flush=True)
    while time.monotonic() < end:
        sec, usec, typ, code, val = struct.unpack(FMT, f.read(SZ))
        if typ == 1 and val in (0, 1):
            print(f"{sec}.{usec:06d}", MODS.get(code, "other key"), "press" if val else "release", flush=True)
