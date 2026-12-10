# MX Keys Mini to USB keyboard bridge (ESP32-S3)

Prototype that connects to one MX Keys Mini over Bluetooth LE and presents a
USB boot keyboard on the S3 native USB port. It is a plain Bluetooth bridge,
not a Logi Bolt receiver.

Built with ESP-IDF 5.4.2 (`espressif/idf` container, `idf.py build`).
`checks/mx_resume` is the earlier reconnect-only test it grew from.

## Behaviour

- One saved bond: reconnects with the stored key (encryption only, never a new
  pairing), subscribes to every notifying HID report, maps report ID 1
  (modifiers + 6 keys, 7 bytes) to an 8-byte USB boot report and reconnects
  after a disconnect. A release-all report is sent on disconnect.
- Empty bond store: scans for `MX Keys Mini` in pairing mode and shows a
  6-digit passkey on the wired UART. See known issues.
- Security: Secure Connections only, level 4, no legacy pairing, no debug keys.
- The UART log shows handles, lengths and counters, never key codes or keys.

## Results on hardware (2026-12-10)

| Check | Result |
| --- | --- |
| Fresh pairing on channel 1 (with `mx_central` firmware) | authenticated, encrypted, bonded |
| Reconnect with saved bond | encrypted and authenticated after a reset |
| Subscriptions | all 7 notifying reports accepted |
| Key reports, central role only | 0 reports in every trial |
| Key reports, GATT server enabled | 12 reports for 3x Shift and 3x Ctrl |
| USB output to Linux | 3x Shift and 3x Ctrl press/release, in order |
| Bridge counters after two rounds | 1 connect, 0 disconnects, 24 USB reports sent, 0 failed |

USB check: the S3 native port enumerated as `303a:4004`
"Receiver research S3 BLE keyboard bridge". `host/events.py` read the events
from that input device (not from the Bolt receiver) and `host/diag.py` read the
counters through the feature report. The full chain MX Keys Mini → BLE → S3 →
USB → Linux works. Only Shift and Ctrl were tested.

The keyboard sent no key reports until the bridge also ran a GATT server
(`CONFIG_BT_NIMBLE_ROLE_PERIPHERAL=y` plus `ble_svc_gap_init` and
`ble_svc_gatt_init`). That was the only functional change between the silent
and the working build; a revert test has not been run.

## Known issues

- In-firmware pairing fails: `ble_sm_inject_io` returns 8 (`BLE_HS_ENOTSUP`)
  right after the passkey is shown. The same passkey flow in `mx_central` works,
  so pair with that firmware and then flash this one. Cause not found yet.
- Latency against the Bolt receiver is not measured.
- Reconnect after a power loss and keys other than Shift and Ctrl are not
  tested yet.
