# Logi Bolt receiver research

This project studies the Logi Bolt USB receiver (`046d:c548`) to find out whether an ESP32-S3 can replace it for an MX Keys Mini. **The prototype is not a working receiver.** It translates keyboard reports in memory but does not pair with a Bolt peripheral or send input to a computer.

A replacement must pair with the keyboard on a spare channel, leaving the original pairing intact. The computer must then receive a physical key press and release through the prototype's USB port, both before and after a power cycle, without pairing again. Connecting the keyboard to the computer's own Bluetooth does not count.

## What the evidence shows

| Question | Result | Evidence |
|---|---|---|
| What does the receiver expose over USB? | Three HID interfaces: keyboard, mouse and system controls, and a vendor interface for HID++. The keyboard input report is 16 bytes with no report ID. | [Measured report layouts](docs/findings.md#usb-reference-for-the-esp32-prototype) · [Raw descriptors](evidence/) |
| Does a physical ESP32-S3 enumerate as a USB keyboard? | Yes. Linux bound one `usbhid` interface on the S3 and read the same 67 descriptor bytes as the receiver's keyboard interface. The probe sends no key events and does not start the radio. | [Physical USB test and verifier](checks/passive_hid/README.md) |
| Is the older radio firmware specific to Bolt? | All 107,628 bytes of the body of `00.00_B0112.dfu` match Nordic S122 8.1.1. The wrapper and trailer were not compared. The newer body identifies as 8.1.2 but has no verified byte-for-byte match. | [Sources, hashes and comparison](docs/findings.md#exact-stock-match-for-the-older-c548-body) |
| What counts as successful pairing? | Solaar can print `Paired device` even when it registered no device. A new slot, physical input and reconnection are stronger evidence. | [Pairing sequence and hardware test](docs/bolt-pairing.md) |
| What runs on the ESP32-S3 emulator? | One app converts an eight-byte boot keyboard report to the measured USB layout and releases held keys on disconnect. A separate app checks the linked Secure Connections Only configuration at security level 4. Neither starts the radio or USB. | [Keyboard core](prototype/README.md) · [Security profile](checks/central_profile/README.md) |

## Run the checks without a receiver

From the repository root, with `uv`, Python 3.10+ and a C compiler (`cc`):

```sh
uv run tests/test_reference_hid.py -v
uv run tests/test_keyboard_bridge.py -v
uv run tests/test_softdevice_info.py -v
uv run python -I tests/test_passive_usb.py -v
```

These check the saved USB descriptors, keyboard press and release behavior, and firmware metadata parsing against synthetic packages. They do not open a USB device, change a pairing or require vendor firmware. To build and boot the keyboard app in QEMU, follow the [ESP-IDF 5.4.2 instructions](prototype/README.md#run).

## Firmware and licence

Vendor firmware is not redistributed. The [research notes](docs/findings.md) list download sources and hashes for readers who want to repeat the comparisons. Receiver serial numbers and captures containing pairing keys are outside the scope of the published evidence.

The original scripts and notes may be used under the MIT licence. Logitech and Logi Bolt are trademarks of Logitech. This project is independent of Logitech.
