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
| `bolt_receiver_C548_secondary_00.00_B013E.dfu` (5.03) | 70592 | Not readable: entropy about 7.95 in every 4 KB block |

The 32-byte header that precedes each image starts with `01 03` in the two unreadable files and
`02 01` in the two readable ones. The meaning of the header fields is unknown.

Observed for the two readable images: initial stack pointer `0x20001030`, reset handler at
`0x16d24` (`00.00_B0112`) and `0x16d2c` (`MPR05.03_B0020`), most exception vectors filled
with the same default handler.

Inferred: the processor belongs to the nRF52 family, from peripheral addresses used in the code
(`0x40001000` and others). The exact part is unknown.

Both readable images end with about 48 bytes that look random, then `03 00 00 00` and zeros.
The role of that tail is unknown.

Observed with Ghidra 12.2 headless on the host, image `00.00_B0112` loaded as a raw binary at
base 0 with the language `ARM:LE:32:Cortex`: 772 functions, all decompiled. Function offsets
below are file offsets of the carved image.

- `0x40001000` (RADIO on nRF52) is referenced in 16 functions, from `0xe604` to `0xf0fa`.
- `0xe730` (radio init) writes the prefix registers `0x40001510`: byte at offset `0x1f` taken from
  RAM `0x20001060`, bytes `[10]=0x65b`, `[9]=0x103`, `[8]=1`, `[0]=3`.
- `0xe9b6` maps a channel byte to the FREQUENCY register `0x40001508`. Below `0x0b` the result is
  `(4 + 2 * channel) & 0xff`, otherwise `(6 + 2 * channel) & 0xff`. Channels `0x25`, `0x26` and
  `0x27` map to `2`, `0x1a` and `0x50`.
- `0xebda` starts a transmit or receive: it enables the radio, sets the mode through `0x15414`
  (`3` for 1 Mbit/s, `4` for 2 Mbit/s) and waits 1000 or 2100 timer units.
- `0xfa38` and `0x11220` call `0xebda`.

- The chip identity checks read the factory configuration word at `0x10000130` and compare it
  against fixed values (`6`, `8`, `10`, `13`, `15`, `0xffffffff`). The family is consistent with an
  nRF52 part. The exact part is unknown.
- No cryptographic constant was found in the two readable images: seven known constants, each
  in three encodings, zero hits (`scripts/crypto_probe.py`). The BLE and pairing code with
  public key cryptography is therefore not in these two images in plain form.
- AES runs in the radio chip's hardware engine, which explains the missing AES tables in the
  code. Functions at `0x14c9c` and `0x14db4` in application `MPR05.03_B0020` drive the registers at
  `0x4000e000` and `0x4000e504` (ECB peripheral of the nRF52). Each call encrypts one 16-byte block
  with a 16-byte key. Both key and block are copied in reverse byte order before the call.
- `0xf6c4` derives three bytes from a key and a 6-byte record: it fills the rest of a 16-byte
  block with zeros, encrypts once and takes the last three bytes of the result. `0xf668` checks
  such a record. The records are the per-device entries at `0x20000ad2 + slot * 6 + 0x10b`.
- `0x10a10` applies the same single-block encryption to 16 bytes, key first. `0xdb0c` feeds the
  16 bytes copied from the factory device identifier into it, with two constants from the data
  area past the image end (`0x1b26a`, `0x1b2b0`). The constants are not in the image file.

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

## 6. Tools on the analysis host

Observed on the analysis host (a Manjaro desktop on the local network, not part of this repository):

- Ghidra 12.2 is unpacked in `/mnt/data/rea/tools/ghidra_12.2_PUBLIC`. It runs with
  `JAVA_HOME=/usr/lib/jvm/java-17-openjdk`.
- REA 6.10.1 runs in a container through `/mnt/data/rea/run-web-mcp-bolt.sh` (source:
  `scripts/run-web-mcp-bolt-host.sh`). It opens the raw image, but cannot decompile it.
- REA loads a raw ARM image only as the Ghidra language `ARM:LE:32:v7`. The receiver firmware is
  Thumb-only, so the decompilation runs directly in Ghidra with `ARM:LE:32:Cortex`.
- The REA plugin definition on the Mac points to the host launcher over ssh. A plugin update
  overwrites it.

Workflow, `scripts/ghidra_bolt_post.java` exports one C file per function and
`scripts/ghidra_annotate_literals.py` adds the values of literal-pool words:

```sh
cd /mnt/data/rea/tools/ghidra_12.2_PUBLIC/support
JAVA_HOME=/usr/lib/jvm/java-17-openjdk ./analyzeHeadless /mnt/data/rea/input/logi-bolt-c548 \
  ghidra-bolt-b0112 -import /mnt/data/rea/input/logi-bolt-c548/C548_00.00_B0112_img.bin \
  -processor ARM:LE:32:Cortex -cspec default -loader BinaryLoader -loader-baseAddr 0x0 \
  -scriptPath /mnt/data/rea/input/logi-bolt-c548 \
  -postScript ghidra_bolt_post.java /mnt/data/rea/output/logi-bolt-ghidra
python3 -I ghidra_annotate_literals.py C548_00.00_B0112_img.bin /mnt/data/rea/output/logi-bolt-ghidra 0
```

## 7. Not done yet

- Identify which image holds the BLE stack and where the link keys are stored.
- Explain the data tables at `0x1b2d0` and `0x1b30f`: the code reads them, but they lie past the
  end of the readable image (`0x1a590`), so they are not in this file.- A BLE scan with a device in Bolt mode. The host Bluetooth adapter found no device with
  Logitech manufacturer data in an 8 second scan, but the devices were offline.
- Radio capture between a device and the receiver. The host has no nRF24L01+ or nRF52 hardware.

## 8. Related public work

- https://github.com/decrazyo/unifying: open re-implementation of the Unifying protocol.
  Unifying is a different, older protocol and does not apply to Bolt.
- https://github.com/bilogic/logitech-unifying-device: ESP8266 and nRF24L01 Unifying devices.
  Also Unifying only.
