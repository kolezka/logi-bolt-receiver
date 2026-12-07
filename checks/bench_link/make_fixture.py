"""Generate private build inputs for a single owned, public-address Linux bench adapter."""
import argparse
import json
from pathlib import Path
import re
import secrets
from uuid import uuid4


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, help='Must not already exist. Never publish its files or the resulting binary.')
    parser.add_argument('adapter', help='Public Bluetooth address of the owned fixture')
    args = parser.parse_args()
    if not re.fullmatch(r'(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}', args.adapter):
        parser.error('expected a public adapter address')
    service, characteristic = uuid4(), uuid4()
    value = secrets.token_bytes(12)
    args.directory.mkdir(mode=0o700)
    fields = {'BENCH_ADDRESS': bytes.fromhex(args.adapter.replace(':', ''))[::-1],
              'BENCH_SERVICE': service.bytes[::-1], 'BENCH_CHARACTERISTIC': characteristic.bytes[::-1],
              'BENCH_VALUE': value}
    header = ''.join('#define ' + name + ' {' + ','.join(map(str, raw)) + '}\n' for name, raw in fields.items())
    (args.directory / 'bench_fixture.h').write_text(header)
    (args.directory / 'peripheral.json').write_text(json.dumps({'service': str(service), 'characteristic': str(characteristic), 'value': value.hex()}))


if __name__ == '__main__':
    main()
