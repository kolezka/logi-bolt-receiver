"""Read Easy-Switch status from one already-paired MX Keys Mini. Never change hosts."""
import argparse
import hashlib
from pathlib import Path

MANAGEMENT_DESCRIPTOR = 'd0eeed76ea11ef958a199263e9be1a5399e7365c45d5c2726d1e6778140912ee'


class Unavailable(Exception):
    pass


def read_channels(request):
    def reply(data, minimum):
        if not isinstance(data, bytes) or len(data) < minimum:
            raise Unavailable('missing or short keyboard reply')
        return data

    feature = reply(request(0x0000, 0x18, 0x15), 3)[0]
    if not 1 <= feature < 0x80:
        raise Unavailable('no usable HOSTS_INFO feature index')
    flags, _, count, current = reply(request(feature << 8), 4)[:4]
    if not flags & 1 or count != 3 or current >= count:
        raise Unavailable('unsupported keyboard channel layout')
    states = []
    for index in range(count):
        data = reply(request((feature << 8) | 0x10, index), 6)
        if data[0] != index or data[1] not in (0, 1):
            raise Unavailable('invalid channel status or unexpected index')
        states.append(bool(data[1]))
    if not states[current]:
        raise Unavailable('active channel did not report a pairing')
    return current, states


def main():
    from logitech_receiver import base
    from logitech_receiver.receiver import create_receiver

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('slot', type=int, choices=range(1, 7), help='receiver device slot, NOT an Easy-Switch channel')
    args = parser.parse_args()
    devices = [d for d in base.receivers() if d.vendor_id.lower() == '046d' and d.product_id.lower() == 'c548']
    if len(devices) != 1:
        raise Unavailable('expected exactly one Bolt receiver')
    hid = Path('/sys/class/hidraw') / Path(devices[0].path).name / 'device' / 'report_descriptor'
    if hashlib.sha256(hid.read_bytes()).hexdigest() != MANAGEMENT_DESCRIPTOR:
        raise Unavailable('wrong management interface')
    receiver = create_receiver(base, devices[0])
    if receiver is None:
        raise Unavailable('could not open receiver')
    try:
        if receiver.device_codename(args.slot) != 'MX Keys Mini':
            raise Unavailable('slot not identified as MX Keys Mini')
        protocol = base.ping(receiver.handle, args.slot, long_message=True)
        if not protocol or protocol < 2.0:
            raise Unavailable('keyboard not reachable; channel states unknown')
        current, states = read_channels(lambda fn, *args_: base.request(receiver.handle, args.slot, fn, *args_, protocol=protocol, long_message=True))
        for i, state in enumerate(states):
            print(f'Channel {i + 1}: {"paired" if state else "reported unpaired"}' + (' (current)' if i == current else ''))
    finally:
        receiver.close()


if __name__ == '__main__':
    try:
        main()
    except Unavailable as exc:
        raise SystemExit(str(exc))
