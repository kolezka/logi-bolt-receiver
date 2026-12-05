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
