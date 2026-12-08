"""Exercise the firmware's exact advertisement matcher without a radio."""
import ctypes
from pathlib import Path
import subprocess
import tempfile
import unittest
from uuid import UUID


ROOT = Path(__file__).resolve().parents[1]
UUID_BYTES = UUID('bf6f0041-ecb9-47a4-9c77-b232f35f394b').bytes
MARKER = b'\x11\x07' + UUID_BYTES[::-1]
FLAGS = b'\x02\x01\x06'


class MarkerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(tmp.cleanup)
        library = Path(tmp.name) / 'matcher.so'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        str(ROOT / 'checks/radio_rx/main/marker.c'), '-o', str(library)], check=True)
        cls.match = ctypes.CDLL(str(library)).has_test_marker
        cls.match.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
        cls.match.restype = ctypes.c_bool

    def test_marker_is_a_complete_service_list(self):
        for packet in (MARKER, FLAGS + MARKER, MARKER + FLAGS):
            with self.subTest(packet=packet):
                self.assertTrue(self.match(packet, len(packet)))

    def test_other_advertisements_are_not_the_control(self):
        for packet in (b'', FLAGS, b'\x11\xff' + UUID_BYTES[::-1], b'\x11\x07' + UUID_BYTES,
                       MARKER[:-1] + bytes([MARKER[-1] ^ 1])):
            with self.subTest(packet=packet):
                self.assertFalse(self.match(packet, len(packet)))

    def test_malformed_data_never_passes_even_after_a_marker(self):
        for packet in (MARKER[:-1], MARKER + b'\x02\x01', b'\x00' + MARKER, MARKER + b'\x00',
                       MARKER + b'\x0d\x09' + b'A' * 12):
            with self.subTest(packet=packet):
                self.assertFalse(self.match(packet, len(packet)))


if __name__ == '__main__':
    unittest.main()
