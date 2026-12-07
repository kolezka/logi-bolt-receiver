"""The live reader and these fixtures use the same complete read path."""
import unittest
from keyboard_channels import Unavailable, read_channels


class KeyboardChannels(unittest.TestCase):
    def probe(self, change=None):
        replies = {(0, 0x18, 0x15): bytes((5, 0, 0)), (0x500,): bytes((1, 0, 3, 0))}
        for i, status in enumerate([1, 0, 1]):
            replies[(0x510, i)] = bytes((i, status, 0, 0, 0, 0))
        replies.update(change or {})
        calls = []
        def request(*args):
            calls.append(args)
            return replies[args]
        result = read_channels(request)
        self.assertEqual(calls, [(0, 0x18, 0x15), (0x500,), (0x510, 0), (0x510, 1), (0x510, 2)])
        return result

    def test_paired_current_and_unpaired(self):
        self.assertEqual(self.probe(), (0, [True, False, True]))

    def test_no_reply_is_not_a_free_channel(self):
        with self.assertRaisesRegex(Unavailable, 'missing or short'):
            self.probe({(0x510, 2): None})

    def test_corrupt_or_inconsistent_is_not_a_free_channel(self):
        for reply, expected in [(b'\0', 'short'), (bytes([1, 0, 0, 0, 0, 0]), 'unexpected index'),
                                (bytes([0, 4, 0, 0, 0, 0]), 'invalid channel status'),
                                (bytes(6), 'active channel')]:
            with self.subTest(expected=expected), self.assertRaisesRegex(Unavailable, expected):
                self.probe({(0x510, 0): reply})


if __name__ == '__main__':
    unittest.main()
