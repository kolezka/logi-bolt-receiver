"""List Bluetooth Low Energy advertisers seen by bluetoothctl with their advertisement data.

Reads the address list produced by the scan step. Read-only: it queries device
information and never pairs or connects.
"""
import re
import subprocess

ansi = re.compile(r"\x1b\[[0-9;]*m")


def info(mac):
    out = subprocess.run(["bluetoothctl", "info", mac], capture_output=True, text=True,
                         timeout=20).stdout
    return ansi.sub("", out)


def main():
    macs = [line.split()[1] for line in open("/tmp/bolt_scan_devices.txt") if len(line.split()) > 1]
    print(f"devices: {len(macs)}")
    for mac in macs:
        text = info(mac)
        fields = []
        name = re.search(r"^\tName: (.+)$", text, re.M)
        if name:
            fields.append(f"name={name.group(1)}")
        mfg = re.search(r"ManufacturerData: (\S+)", text)
        if mfg:
            fields.append(f"mfg={mfg.group(1)}")
        appearance = re.search(r"Appearance: (0x[0-9a-f]+)", text)
        if appearance:
            fields.append(f"appearance={appearance.group(1)}")
        uuids = re.findall(r"UUID: .*?\((0000[0-9a-f]{4})-", text)
        if uuids:
            fields.append("uuids=" + ",".join(uuids[:6]))
        rssi = re.search(r"RSSI: (-?\d+)", text)
        if rssi:
            fields.append(f"rssi={rssi.group(1)}")
        print(mac, " ".join(fields) or "(no advertisement detail)")


if __name__ == "__main__":
    main()
