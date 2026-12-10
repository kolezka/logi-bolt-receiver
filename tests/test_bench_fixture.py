"""Check both consumers' fixture inputs using a synthetic adapter address."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from uuid import UUID

SCRIPT = Path(__file__).resolve().parents[1] / 'checks/bench_link/make_fixture.py'


class BenchFixtureTest(unittest.TestCase):
    def run_tool(self, dest, addr='02:34:56:78:9a:bc'):
        return subprocess.run([sys.executable, '-I', str(SCRIPT), str(dest), addr], capture_output=True, text=True)

    def test_wire_fields_and_fresh_runs(self):
        with tempfile.TemporaryDirectory() as d:
            specs = []
            for i in range(2):
                dest = Path(d) / str(i)
                result = self.run_tool(dest)
                self.assertEqual(result.returncode, 0, result.stderr)
                fields = dict(line.split()[1:] for line in (dest/'bench_fixture.h').read_text().splitlines())
                fields = {k: bytes(map(int, v.strip('{}').split(','))) for k, v in fields.items()}
                spec = json.loads((dest/'peripheral.json').read_text())
                self.assertEqual(fields, {'BENCH_ADDRESS': bytes.fromhex('bc9a78563402'),
                                          'BENCH_SERVICE': UUID(spec['service']).bytes[::-1],
                                          'BENCH_CHARACTERISTIC': UUID(spec['characteristic']).bytes[::-1],
                                          'BENCH_VALUE': bytes.fromhex(spec['value'])})
                self.assertEqual(len(fields['BENCH_VALUE']), 12)
                specs.append(spec)
            self.assertTrue(all(specs[0][key] != specs[1][key] for key in specs[0]))

    def test_invalid_identity_does_not_create_directory(self):
        with tempfile.TemporaryDirectory() as d:
            dest = Path(d)/'invalid'
            result = self.run_tool(dest, '00:01')
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('expected a public adapter address', result.stderr)
            self.assertFalse(dest.exists())

    def test_existing_fixture_survives(self):
        with tempfile.TemporaryDirectory() as d:
            dest = Path(d)/'fixture'
            self.assertEqual(self.run_tool(dest).returncode, 0)
            before = {p.name: p.read_bytes() for p in dest.iterdir()}
            result = self.run_tool(dest)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('FileExistsError', result.stderr)
            self.assertEqual({p.name: p.read_bytes() for p in dest.iterdir()}, before)


if __name__ == '__main__':
    unittest.main()
