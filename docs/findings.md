# Findings

Last updated: 2026-12-05. Labels: **observed** means measured or read directly. **inferred** means
deduced from evidence. **unknown** means not established.

## 1. Receiver under test

Observed on the test host with `lsusb`, `fwupdmgr` and a HID++ probe.

| Property | Value |
|---|---|
| Product | Logi Bolt Receiver |
| USB ID | `046d:c548` |
| Application firmware | `MPR05.01_B0010` |
| Bootloader | `BOT30.01_B0010` |
| USB speed | Full Speed |
| Interfaces | 3 HID interfaces: keyboard (67 byte descriptor), mouse/consumer/system (133 byte), vendor usage page `0xFF00` (54 byte) |
| Paired devices | 5 of 6 slots taken (MX Keys Mini x4, MX Master 4), all offline when read |

The vendor interface declares HID++ reports `0x10` and `0x11`. The descriptors are stored in
`evidence/rd0.bin`, `evidence/rd1.bin` and `evidence/rd2.bin`.

HID++ register reads over `/dev/hidraw` gave:

| Register | Reply |
|---|---|
| `0x00` notifications | wireless |
| `0x02` connection state | 5 devices |
| `0xF1` firmware info | error `0x02` (unsupported) |
| `0xB5/03`, `0xB5/50` | error `0x0B` |
| `0xB5/51` | `11 ff 83 b5 51 41 69 b3 5e 6c e6 6f 01 00 01 14 01 00 00 00`, not decoded |

The serial number and the content of register `0xB5/51` are left out of this repository.

## 2. Radio link

Observed, from Logitech's product page
(https://www.logitech.com/en-us/business/work-setups/logi-bolt-wireless-technology.html):

- Logi Bolt is based on Bluetooth Low Energy 5.0 or higher.
- The receiver connection uses Security Mode 1, Security Level 4 (Secure Connections Only).
- A direct Bluetooth connection uses a 6-digit passkey for keyboards and Just Works for mice.
- Devices are pre-paired to their receiver in the factory.
- Logitech describes Bolt as a closed system: the receiver connects only with Logi Bolt products.

Unknown: whether a device in Bolt mode accepts pairing with a host that is not a genuine Bolt
receiver. An ESP32 acting as a BLE central would answer this in a short test.

## 3. Firmware images

Sources:

- Logitech Firmware Update Tool 3.2.276959:
  https://download01.logi.com/web/ftp/pub/techsupport/keyboards/FirmwareUpdateTool_3.2.276959.zip
  (linked from https://support.logi.com/hc/en-us/articles/7084623084823-Firmware-Update-Tool).
  The Bolt images are embedded as Qt resources in the macOS application binary.
- Unofficial Bolt firmware package 5.03, from https://github.com/FelixStopa/BoltUpdateTool
  (release asset `Firmware_5.03.zip`, SHA-256
  `a9ca9bcf00acf27f11b0f006417a2c6e3ac74701b2236cc41b7bffac261ced39`).

Images are not stored here.

| File | Size (bytes) | Content |
|---|---|---|
| `MPR05.01_B0010.dfu` (tool 3.2.276959) | 66272 | Not readable: entropy 7.997 over the whole file |
| `00.00_B0112.dfu` (tool 3.2.276959) | 107952 | Cortex-M vector table and Thumb code from offset 32, high-entropy tail |
| `bolt_receiver_C548_app_MPR05.03_B0020.dfu` (5.03) | 107968 | Cortex-M vector table and Thumb code from offset 32, layout close to `00.00_B0112` |
| `bolt_receiver_C548_secondary_00.00_B013E.dfu` (5.03) | 70560 | Not readable: entropy about 7.95 in every 4 KB block |

Observed for the two readable images: initial stack pointer `0x20001030`, reset handler at
`0x16d24` (`00.00_B0112`) and `0x16d2c` (`MPR05.03_B0020`), most exception vectors filled
with the same default handler.

Inferred: the processor belongs to the nRF52 family, from peripheral addresses used in the code
(`0x40001000` and others). The exact part is unknown.

Unknown: the role of each image (application, radio stack, bootloader). The naming of the 5.03
package suggests an application image and a secondary image, but this was not confirmed.

## 4. Update procedure

Observed, from the README of https://github.com/FelixStopa/BoltUpdateTool:

- Runtime mode: USB `046D:C548`, HID++ 1.0, vendor interface usage page `0xFF00` usage `0x0001`.
- The updater prepares DFU mode through register `0xF5`.
- Bootloader mode: USB `046D:AB07`, HID++ 2.0, DFU feature `0x00D0`.
- The bootloader rejects images with status `0x27` when the package is incompatible, damaged
  or a downgrade.

## 5. ESP32 receiver: what blocks it

Inferred, not tested:

- BLE itself is available on ESP32 with NimBLE in ESP-IDF.
- A replacement Bolt receiver needs the Secure Connections Level 4 bond that each device shares
  with its original receiver. No way to obtain or recreate that bond has been found.
- A separate route is an ESP32 acting as a Bluetooth HID host, with devices in their normal
  Bluetooth mode. Not tested.

## 6. Not done yet

- Disassembly of the pairing and key storage code in the readable images.
- A BLE scan with a device in Bolt mode.
- Radio capture between a device and the receiver.

## 7. Related public work

- https://github.com/decrazyo/unifying: open re-implementation of the Unifying protocol.
  Unifying is a different, older protocol and does not apply to Bolt.
- https://github.com/bilogic/logitech-unifying-device: ESP8266 and nRF24L01 Unifying devices.
  Also Unifying only.
