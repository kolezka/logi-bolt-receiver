"""Characterize the installed Solaar 1.1.20 host logic; no device lookup or transport."""
import io
from contextlib import redirect_stdout
from itertools import count
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

from logitech_receiver import notifications
from logitech_receiver.hidpp10_constants import BoltPairingError, NotificationFlag, Registers
from logitech_receiver.receiver import Pairing
from solaar.cli import pair


class ModelReceiver:
    isDevice = False
    receiver_kind = "bolt"

    def __init__(self):
        self.pairing = Pairing()
        self.handle = -1
        self.discover = Mock()
        self.pair_device = Mock(side_effect=AssertionError("unexpected pairing request"))
        self.changed = Mock()
        self.register_new_device = Mock(return_value=object())

    def __iter__(self):
        return iter(())


class SolaarPairingTest(unittest.TestCase):
    def setUp(self):
        self.receiver = ModelReceiver()

    def status(self, address, error=0, slot=0):
        event = SimpleNamespace(sub_id=Registers.PAIRING_STATUS_NOTIFICATION, address=address,
                                data=bytes([error]) + bytes(6) + bytes([slot]))
        self.assertTrue(notifications.process(self.receiver, event))

    def discovery_fragment(self, counter, fragment, name=b"Fixture"):
        data = bytearray(16)
        data[0:2] = bytes([counter >> 8, fragment])
        if fragment == 0:
            data[3] = 1
            data[6:12] = bytes(range(1, 7))  # Synthetic identity, never sent to a device.
            data[14] = 1
        else:
            data[2] = len(name)
            data[3:3 + len(name)] = name
        event = pair.base.make_notification(0x11, 0xff, bytes([Registers.DEVICE_DISCOVERY_NOTIFICATION,
                                                               counter & 0xff]) + data)
        return notifications.process(self.receiver, event)

    def test_name_and_identity_join_in_either_order_without_pairing(self):
        for order in [(0, 1), (1, 0)]:
            with self.subTest(order=order):
                self.receiver = ModelReceiver()
                for fragment in order:
                    self.assertTrue(self.discovery_fragment(0x0123, fragment))
                state = self.receiver.pairing
                self.assertEqual((state.counter, state.device_name), (0x0123, "Fixture"))
                self.assertEqual((state.device_address, state.device_authentication), (bytes(range(1, 7)), 1))
                self.receiver.pair_device.assert_not_called()
                self.receiver.register_new_device.assert_not_called()

    def test_interleaved_name_is_not_attributed_to_selected_candidate(self):
        self.assertTrue(self.discovery_fragment(0x0123, 0))
        self.discovery_fragment(0x0223, 1, b"Other")
        self.assertIsNone(self.receiver.pairing.device_name)
        self.assertTrue(self.discovery_fragment(0x0123, 1))
        self.assertEqual(self.receiver.pairing.device_name, "Fixture")
        self.receiver.register_new_device.assert_not_called()

    def test_new_discovery_window_starts_without_previous_candidate(self):
        self.assertTrue(self.discovery_fragment(0x0123, 0))
        self.assertTrue(self.discovery_fragment(0x0123, 1))
        opened = pair.base.make_notification(0x10, 0xff, bytes([Registers.DISCOVERY_STATUS_NOTIFICATION, 0, 0, 0, 0]))
        self.assertTrue(notifications.process(self.receiver, opened))
        state = self.receiver.pairing
        self.assertTrue(state.discovering)
        self.assertEqual((state.counter, state.device_address, state.device_authentication, state.device_name),
                         (None, None, None, None))
        self.assertTrue(self.discovery_fragment(0x0224, 1, b"Next"))
        self.assertEqual((state.counter, state.device_name), (0x0224, "Next"))
        self.receiver.register_new_device.assert_not_called()

    def test_completion_registers_reported_slot(self):
        self.status(0)
        self.assertTrue(self.receiver.pairing.lock_open)
        self.status(2, slot=3)
        self.assertFalse(self.receiver.pairing.lock_open)
        self.receiver.register_new_device.assert_called_once_with(3)
        self.assertIs(self.receiver.pairing.new_device, self.receiver.register_new_device.return_value)
        self.assertIsNone(self.receiver.pairing.error)

    def test_closed_window_alone_does_not_register(self):
        self.status(0)
        self.status(1, slot=3)
        self.assertFalse(self.receiver.pairing.lock_open)
        self.assertIsNone(self.receiver.pairing.error)
        self.assertIsNone(self.receiver.pairing.new_device)
        self.receiver.register_new_device.assert_not_called()

    def test_timeout_beats_completion_status(self):
        self.status(0)
        self.status(2, error=BoltPairingError.DEVICE_TIMEOUT, slot=3)
        self.assertEqual(self.receiver.pairing.error, BoltPairingError.DEVICE_TIMEOUT.label)
        self.assertIsNone(self.receiver.pairing.new_device)
        self.receiver.register_new_device.assert_not_called()

    def test_cli_no_candidate_can_print_paired_device(self):
        output = io.StringIO()
        ticks = count(0, 60)
        with (patch.object(pair, "time", side_effect=lambda: next(ticks)),
              patch.object(pair._hidpp10, "get_notification_flags", return_value=NotificationFlag.WIRELESS),
              patch.object(pair._hidpp10, "set_notification_flags", side_effect=AssertionError("unexpected write")),
              patch.object(pair.base, "read", side_effect=AssertionError("unexpected read")), redirect_stdout(output)):
            pair.run([self.receiver], SimpleNamespace(receiver=None), None, None)
        self.receiver.discover.assert_called_once()
        self.receiver.pair_device.assert_not_called()
        self.receiver.register_new_device.assert_not_called()
        self.assertIsNone(self.receiver.pairing.new_device)
        self.assertIn("No Bolt-compatible device requested pairing.", output.getvalue().splitlines())
        self.assertEqual(output.getvalue().splitlines()[-1], "Paired device")


if __name__ == "__main__":
    unittest.main()
