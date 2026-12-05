# logi-bolt-receiver

Reverse engineering notes on the Logi Bolt USB receiver (USB `046d:c548`) and on building a
receiver replacement on an ESP32.

Goal: fresh pairing with a Bolt peripheral through the prototype, followed by USB input and reconnection. Direct Bluetooth pairing with a computer is not a prerequisite or a substitute. The keyboard core has run in an ESP32-S3 emulator; nothing here is a working Bolt replacement.

## Contents

| Path | What |
|---|---|
| `docs/findings.md` | Findings so far, with sources and open questions |
| `evidence/` | Report descriptors read from the receiver and a read-only HID++ probe script |
| `scripts/` | Firmware extraction and image inspection helpers |
| [Host-side Bolt pairing](docs/bolt-pairing.md) | What Solaar requests and what counts as success |
| [Keyboard prototype](prototype/README.md) | Tested report translation and a bootable ESP32-S3 smoke app without radio or USB drivers |
| [Central security profile](checks/central_profile/README.md) | No-radio ESP32-S3 build and emulator check for LE Secure Connections settings |
| [Stock S122 comparison](docs/findings.md#exact-stock-match-for-the-older-c548-body) | Byte-level identification of the older published firmware body |
| `tests/`, `checks/` | Offline descriptor, bridge and Solaar host checks |

## Not included

- Firmware images. They are Logitech's software and are not redistributable here. The download
  sources are listed in `docs/findings.md`.
- Capture files or memory dumps containing pairing keys.
- Serial numbers of the receiver under test.

## Licence

Original scripts and notes in this repository may be used under the MIT licence. Logitech and
Logi Bolt are trademarks of Logitech, which is not affiliated with this project.
