"""Exercise the metadata CLI with synthetic packages, not vendor firmware."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

TOOL = Path(__file__).resolve().parents[1] / "scripts/softdevice_info.py"


class SoftDeviceInfoTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / "fixture.dfu"
        self.data = bytearray(32 + 0x2100)
        self.data[:10] = b"\x02\x01MPR05_D0"
        struct.pack_into(">II", self.data, 17, 0x1000, 0x2100)
        self.info = 32 + 0x2000
        struct.pack_into("<IIIIII", self.data, self.info, 0xffffff2c, 0x51b1e5db,
                         0x1c000, 0xface0355, 122, 8_002_017)

    def invoke(self):
        return subprocess.run([sys.executable, "-I", str(TOOL), str(self.file)],
                              capture_output=True, text=True, check=False)

    def test_valid_decodes_widths_version_and_file_identity(self):
        self.file.write_bytes(self.data)
        result = self.invoke()
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout), {
            "fwid": "0x0355", "variant_id": 122, "version": "8.2.17", "sd_size_field": 0x1c000,
            "info_payload_offset": 0x2000, "file_sha256": hashlib.sha256(self.data).hexdigest()})

    def test_missing_is_a_read_error(self):
        result = self.invoke()
        self.assertEqual(result.returncode, 1)
        self.assertIn("No such file or directory", result.stderr)
        self.assertEqual(result.stdout, "")

    def test_malformed_packages_are_not_successful_empty_results(self):
        for offset, value, reason in [(0, 1, "not a supported"), (17, 1, "invalid candidate body"),
                                      (21, 1, "invalid candidate body"),
                                      (self.info, 6, "unrecognized SoftDevice"),
                                      (self.info + 4, 0, "unrecognized SoftDevice")]:
            with self.subTest(offset=offset):
                damaged = self.data.copy()
                damaged[offset] = value
                self.file.write_bytes(damaged)
                result = self.invoke()
                self.assertEqual(result.returncode, 1)
                self.assertIn(reason, result.stderr)
                self.assertEqual(result.stdout, "")


if __name__ == "__main__":
    unittest.main()
