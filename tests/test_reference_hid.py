# /// script
# requires-python = ">=3.10"
# dependencies = ["hid-tools==0.8"]
# ///
"""Offline descriptor checks. Run with: uv run tests/test_reference_hid.py"""

import unittest
from pathlib import Path

from hidtools.hid import ReportDescriptor

EVIDENCE = Path(__file__).resolve().parents[1] / "evidence"


class ReferenceHidTest(unittest.TestCase):
    def test_wire_lengths(self):
        expected = [({-1: 16}, {-1: 1}), ({2: 9, 3: 5, 4: 2}, {}),
                    ({16: 7, 17: 20}, {16: 7, 17: 20})]
        for interface, (inputs, outputs) in enumerate(expected):
            with self.subTest(interface=interface):
                desc = ReportDescriptor.from_bytes(list((EVIDENCE / f"rd{interface}.bin").read_bytes()))
                self.assertEqual({i: r.size for i, r in desc.input_reports.items()}, inputs)
                self.assertEqual({i: r.size for i, r in desc.output_reports.items()}, outputs)

    def test_modifier_press_and_release(self):
        desc = ReportDescriptor.from_bytes(list((EVIDENCE / "rd0.bin").read_bytes()))
        report = desc.input_reports[-1]
        for mask, expected in [(0, set()), (0x02, {0x000700e1}), (0x40, {0x000700e6}), (0, set())]:
            with self.subTest(mask=mask):
                frame = [mask] + [0] * (report.size - 1)
                active = {f.usage for f in report.fields if any(f.get_values(frame))}
                self.assertEqual(active, expected)


if __name__ == "__main__":
    unittest.main()
