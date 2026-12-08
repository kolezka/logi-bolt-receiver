"""Exercise the Linux USB inspection CLI using files, not hardware."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
VERIFY = ROOT / "checks/passive_hid/verify_usb.py"


class PassiveUsbTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.device = Path(tmp.name) / "1-1"
        self.iface = self.device / "1-1:1.0"
        self.report = self.iface / "0003:0000:0000.0001/report_descriptor"
        self.report.parent.mkdir(parents=True)
        self.reference = (ROOT / "evidence/rd0.bin").read_bytes()
        self.report.write_bytes(self.reference)
        (self.device / "product").write_text("Passive S3 HID probe\n")
        (self.iface / "bInterfaceClass").write_text("03\n")
        driver = Path(tmp.name) / "drivers/usbhid"
        driver.mkdir(parents=True)
        (self.iface / "driver").symlink_to(driver)

    def check_cli(self, status, message):
        result = subprocess.run([sys.executable, "-I", str(VERIFY), str(self.device)],
                                capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, status, result.stderr)
        self.assertIn(message, result.stderr if status else result.stdout)
        if status:
            self.assertEqual(result.stdout, "")

    def test_exact_descriptor(self):
        self.check_cli(0, "67-byte keyboard descriptor matches")

    def test_not_original_receiver(self):
        (self.device / "product").write_text("Logi Bolt Receiver\n")
        self.check_cli(1, "not the passive probe")

    def test_missing_descriptor(self):
        self.report.unlink()
        self.check_cli(1, "expected one HID report descriptor, got 0")

    def test_same_size_wrong_descriptor(self):
        self.report.write_bytes(self.reference[:-1] + bytes([self.reference[-1] ^ 1]))
        self.check_cli(1, "report descriptor differs from the reference")

    def test_extra_interface(self):
        (self.device / "1-1:1.1").mkdir()
        self.check_cli(1, "expected one USB interface, got 2")

    def test_serial_interface(self):
        (self.iface / "bInterfaceClass").write_text("02\n")
        self.check_cli(1, "interface is not USB HID")

    def test_no_driver(self):
        (self.iface / "driver").unlink()
        self.check_cli(1, "No such file or directory")


if __name__ == "__main__":
    unittest.main()
