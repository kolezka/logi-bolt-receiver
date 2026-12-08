"""Check one Linux USB sysfs device without opening its keyboard input stream."""
import argparse
from pathlib import Path
import sys

REFERENCE = Path(__file__).resolve().parents[2] / "evidence" / "rd0.bin"


def verify(device, reference):
    product = (device / "product").read_text().strip()
    if product != "Passive S3 HID probe":
        raise ValueError(f"not the passive probe: product {product!r}")
    interfaces = list(device.glob(f"{device.name}:*"))
    if len(interfaces) != 1:
        raise ValueError(f"expected one USB interface, got {len(interfaces)}")
    iface = interfaces[0]
    if (iface / "bInterfaceClass").read_text().strip() != "03":
        raise ValueError("interface is not USB HID")
    if (iface / "driver").resolve(strict=True).name != "usbhid":
        raise ValueError("not bound to usbhid")
    reports = list(iface.glob("0003:*/report_descriptor"))
    if len(reports) != 1:
        raise ValueError(f"expected one HID report descriptor, got {len(reports)}")
    descriptor = reports[0].read_bytes()
    if len(descriptor) != 67 or descriptor != reference.read_bytes():
        raise ValueError("report descriptor differs from the reference")
    return "Passive S3 HID probe: one usbhid interface, 67-byte keyboard descriptor matches."


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device", type=Path, help="USB device directory, e.g. /sys/bus/usb/devices/3-2")
    args = parser.parse_args()
    try:
        print(verify(args.device, REFERENCE))
    except (OSError, UnicodeError, ValueError) as error:
        sys.exit(f"USB verification failed: {error}")
