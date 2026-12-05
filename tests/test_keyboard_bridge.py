# /// script
# requires-python = ">=3.10"
# dependencies = ["hid-tools==0.8"]
# ///
"""Exercise the C bridge through its transport callback and the measured descriptor."""
import ctypes as c
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

from hidtools.hid import ReportDescriptor

ROOT = Path(__file__).resolve().parents[1]
BYTE = c.POINTER(c.c_uint8)
SEND = c.CFUNCTYPE(c.c_bool, c.c_void_p, BYTE)
SENT, BUSY, INVALID, UNMAPPED = range(4)
NEUTRAL = bytes(16)


class Bridge(c.Structure):
    _fields_ = [("send", SEND), ("ctx", c.c_void_p), ("release_pending", c.c_bool)]


class KeyboardBridgeTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        library = Path(work.name) / "bridge.so"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-fPIC", "-shared", str(ROOT / "prototype/main/keyboard_bridge.c"),
                        "-o", str(library)], check=True)
        cls.lib = c.CDLL(str(library))
        cls.lib.kb_on_boot.argtypes = [c.POINTER(Bridge), BYTE, c.c_size_t]
        cls.lib.kb_on_boot.restype = c.c_int
        for fn in (cls.lib.kb_disconnect, cls.lib.kb_flush):
            fn.argtypes = [c.POINTER(Bridge)]
            fn.restype = c.c_bool
        raw = (ROOT / "evidence/rd0.bin").read_bytes()
        cls.report = ReportDescriptor.from_bytes(list(raw)).input_reports[-1]

    def setUp(self):
        self.ready = True
        self.frames = []

        @SEND
        def send(ctx, data):
            if self.ready:
                self.frames.append(bytes(data[:16]))
            return self.ready

        self.b = Bridge(send, None, False)

    def push(self, data):
        return self.lib.kb_on_boot(c.byref(self.b), (c.c_uint8 * len(data))(*data), len(data))

    def active(self):
        return {f.usage for f in self.report.fields if any(f.get_values(self.frames[-1]))}

    def test_usage_bits_match_reference(self):
        usages = list(range(4, 0x74)) + list(range(0x87, 0x8c)) + list(range(0x90, 0x93))
        for usage in usages:
            with self.subTest(usage=usage):
                self.assertEqual(self.push([0, 0, usage, 0, 0, 0, 0, 0]), SENT)
                self.assertEqual(self.active(), {0x70000 + usage})
        for i in range(8):
            self.assertEqual(self.push([1 << i, 0, 0, 0, 0, 0, 0, 0]), SENT)
            self.assertEqual(self.active(), {0x700e0 + i})

    def test_disconnect_emits_neutral_after_chord(self):
        self.assertEqual(self.push([2, 0, 4, 5, 0, 0, 0, 0]), SENT)
        self.assertEqual(self.active(), {0x700e1, 0x70004, 0x70005})
        self.assertTrue(self.lib.kb_disconnect(c.byref(self.b)))
        self.assertEqual(self.frames[1:], [NEUTRAL])

    def test_busy_disconnect_blocks_reconnected_input_until_release(self):
        self.assertEqual(self.push([2, 0, 0, 0, 0, 0, 0, 0]), SENT)
        self.ready = False
        self.assertFalse(self.lib.kb_disconnect(c.byref(self.b)))
        alt = [0x40, 0, 0, 0, 0, 0, 0, 0]
        self.assertEqual(self.push(alt), BUSY)
        self.assertEqual(self.frames, [b'\x02' + bytes(15)])
        self.ready = True
        self.assertEqual(self.push(alt), SENT)
        self.assertEqual(self.frames[1:], [NEUTRAL, b'\x40' + bytes(15)])
        self.assertTrue(self.lib.kb_flush(c.byref(self.b)))
        self.assertEqual(len(self.frames), 3)

    def test_busy_release_recovers_without_new_ble_input(self):
        self.assertEqual(self.push([2, 0, 4, 0, 0, 0, 0, 0]), SENT)
        self.ready = False
        self.assertFalse(self.lib.kb_disconnect(c.byref(self.b)))
        self.ready = True
        self.assertTrue(self.lib.kb_flush(c.byref(self.b)))
        self.assertEqual(self.frames[1:], [NEUTRAL])

    def test_error_or_wrong_format_does_not_replace_state(self):
        self.assertEqual(self.push([2, 0, 0, 0, 0, 0, 0, 0]), SENT)
        inputs = [[], [0] * 7, [0] * 9, [0, 7] + [0] * 6]
        inputs += [[0, 0, 4, u, 0, 0, 0, 0] for u in (1, 2, 3)]
        for frame in inputs:
            with self.subTest(frame=frame):
                self.assertEqual(self.push(frame), INVALID)
        self.assertEqual(self.frames, [b'\x02' + bytes(15)])
        self.assertEqual(self.push([0] * 8), SENT)
        self.assertEqual(self.frames[-1], NEUTRAL)

    def test_unrepresentable_usage_keeps_other_keys(self):
        self.assertEqual(self.push([0, 0, 0x74, 4, 0, 0, 0, 0]), UNMAPPED)
        self.assertEqual(self.active(), {0x70004})


if __name__ == "__main__":
    unittest.main()
