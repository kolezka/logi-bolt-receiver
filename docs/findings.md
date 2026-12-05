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
| `0xB5/51` | Long reply received; device-specific payload omitted |

The later register survey also received successful short replies for `0xC0` and `0xD0` with zero-valued payloads. Its matcher treats error and success frames alike even though they echo the register at different offsets. Do not interpret its `no reply` rows as silence or unsupported registers.

### USB reference for the ESP32 prototype

The three report descriptors read from Linux sysfs matched the saved files byte for byte by SHA-256. These are **USB report-protocol** sizes, not Bluetooth report lengths or USB boot-protocol lengths. Each interrupt IN endpoint advertises 64 bytes and a 1 ms polling interval at full speed; neither number states how often a peripheral sends input.

| USB interface / IN endpoint | Input reports, including ID if present | Output reports |
|---|---|---|
| 0 / `0x81`, keyboard | 16 bytes, no ID: 8 modifier bits and 120 key bits | 1 byte: 5 LED bits and padding |
| 1 / `0x82`, mouse and controls | ID `0x02`: 9 bytes (buttons, X/Y, wheel, pan); `0x03`: 5 bytes (consumer); `0x04`: 2 bytes (system) | None in this descriptor |
| 2 / `0x83`, vendor | ID `0x10`: 7 bytes; `0x11`: 20 bytes | Same IDs and lengths |

`uv run tests/test_reference_hid.py -v` checks the saved descriptors and decodes synthetic modifier press/release frames in memory. It does not open a device. In particular, bit 1 of byte 0 is Left Shift and bit 6 is Right Alt. `hid-parser` 0.1.0 agreed on lengths but reversed those two single-bit fixtures; the test uses `hid-tools` 0.8.

For a keyboard-only prototype, decode the paired peripheral's own BLE report map and emit a keyboard report matching the prototype's USB descriptor. A standard 8-byte boot keyboard report is not interchangeable with the receiver's 16-byte report bitmap. The first test does not need the vendor interface.

Espressif lists ESP32-S3 for both the [BLE HID host](https://github.com/espressif/esp-idf/tree/v5.4.2/examples/bluetooth/esp_hid_host) and [USB HID device](https://github.com/espressif/esp-idf/tree/v5.4.2/examples/peripherals/usb/device/tusb_hid) examples in ESP-IDF v5.4.2. The examples are separate, not a tested bridge. Do not count the USB demo's automatic keystroke or the BLE demo's connection to the last scan result as a pass. Select the intended peripheral and require a physical press and release visible on the prototype's USB input device, including after reconnecting.

## 2. Radio link

Observed, from Logitech's product page
(https://www.logitech.com/en-us/business/work-setups/logi-bolt-wireless-technology.html):

- Logi Bolt is based on Bluetooth Low Energy 5.0 or higher.
- The receiver connection uses Security Mode 1, Security Level 4 (Secure Connections Only).
- A direct Bluetooth connection uses a 6-digit passkey for keyboards and Just Works for mice.
- Devices are pre-paired to their receiver in the factory.
- Logitech describes Bolt as a closed system: the receiver connects only with Logi Bolt products.

Unknown: whether a device in Bolt mode accepts pairing with a receiver other than a genuine Bolt receiver. A successful ordinary Bluetooth pairing or an advertisement seen during a scan does not answer that question.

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
- The constant probe found none of its seven patterns in either readable image. This does not establish that BLE or pairing code is absent.
- In the distribution file named `bolt_receiver_C548_app_MPR05.03_B0020.dfu`, one routine sets the two high address bits to `01`, applies a single 16-byte hardware cipher operation, and places three result bytes in a six-byte address. This is consistent with generating a Bluetooth LE resolvable private address. It is not evidence that the value used to generate the address is a link encryption key.

**Address check for `MPR05.03_B0020`.** Host REA 6.10.1 opened the carved image with SHA-256 `9cce951d5c59e64312a52153ebfb52967f109e16dd1303205519482ed3501410`. The vector at file offset 4 contains `0x16d2d`. After masking the Thumb bit, a load base of `0x1000` maps reset to file offset `0x15d2c`. Independent Thumb disassembly on the host shows startup code that writes MSP there. A zero base points instead into a conditional path that already expects a valid argument. This supports `0x1000` for this image; absolute pointers must not be compared directly with file size. The earlier conclusion that constants were missing from the file is withdrawn. This is file analysis, not a read of flash from the attached receiver.

**Independent check on `00.00_B0112`.** With a load base of `0x1000`, its reset vector `0x16d25` maps to payload offset `0x15d24`. Both readable packages start their reset code with the same eight bytes at their respective offsets. In the older image the nonzero mapping reaches stack-pointer initialization, whereas the zero mapping lands on an argument check. These observations support the same load base for both readable packages; they do not establish the layout of the opaque packages.

### Nordic stack metadata in both readable images

The two payloads identify the same Nordic SoftDevice variant, S122. This is stronger evidence than matching radio register addresses. At payload offset `0x2000`, the structure length is 44 bytes. The field positions and widths match Nordic's [S122 SDK header, distributed in an SDK mirror](https://github.com/greenlsi/nrf5-sdk/blob/main/components/softdevice/s122/headers/nrf_sdm.h): the firmware ID is 16 bits, the variant ID is 32 bits and the version is `major * 1000000 + minor * 1000 + patch`. The header defines `SD_VARIANT_ID` as 122. The [Nordic S122 product listing](https://www.nordicsemi.com/Products/Development-software/S122) describes a Bluetooth LE central stack.

| Distribution file | Variant ID | Version field | Decoded version | Firmware ID |
|---|---:|---:|---|---|
| `00.00_B0112.dfu` | 122 | 8001001 | 8.1.1 | `0x0112` |
| `bolt_receiver_C548_app_MPR05.03_B0020.dfu` | 122 | 8001002 | 8.1.2 | `0x013e` |

Both report a SoftDevice size field of `0x1c000`. An independent word read from each carved file on the analysis host matched the variant and version. As a separate byte-content check, split the older candidate body (107628 bytes beginning at DFU byte 32) into 1681 non-overlapping 64-byte windows, excluding its short tail. Of these, 1297 occurred verbatim somewhere in the newer body (107636 bytes from byte 32). This compares data and instructions together; it is not a function similarity percentage.

**Implication for the receiver project:** the newer file is named `app`, yet it contains metadata identifying a revision of the same BLE central stack as the older file. Use contents, not filenames, to classify components. These self-reported fields do not authenticate either file, prove a byte-for-byte match to a stock Nordic release, establish where all Logitech-specific code lives, or show that an ESP32 can complete Bolt pairing. Radio routines in these files should not be labelled a proprietary pairing protocol on the strength of the radio operations alone.

To reproduce without a receiver, run `python3 -I scripts/softdevice_info.py <local-distribution-file>` for each readable DFU. The script prints the complete input hash and public build metadata, refuses unsupported formats and does not print unique-string fields. No vendor firmware is included here.

### Cross-check: which file contains the radio stack?

**Reference:** Logitech Firmware Update Tool 3.2.276959 for macOS, ZIP SHA-256 `6bc9abd5c856b66414eb3e06193fd8a27eba2bb11de913d4177080ab24554f25`. Its updater binary distinguishes `FWEntity_MainApplication` from `FWEntity_Softdevice` in its diagnostic strings. Its Qt resource tree contains 47 `.dfu` files across multiple device and receiver models, including C548. All 47 extracted files matched the corresponding resource bytes in the original ZIP.

For each resource, take the candidate body from file byte 32 using the big-endian length at byte 21. Check for the little-endian Nordic marker `0x51b1e5db` at **body** offset `0x2004` before reading the firmware ID (FWID) at `0x200c`. Only then compare the ID with the filename. The filename was not used to select the bodies.

| First two file bytes | DFU files | Marker at tested offset | Name `00.00_B` + four hex digits matching FWID |
|---|---:|---:|---:|
| `02 01` | 21 | 21 | 21 |
| `01 03` | 18 | 0 | Not applicable |
| `01 01` | 8 | 0 | Not applicable |

The 21 matches are not 21 independent stack builds: they contain **five distinct candidate bodies** by SHA-256. One is S122 `0x0112`, from C548. A missing marker at this offset does not classify an opaque image.

**Comparison:** in the [third-party 5.03 release](https://github.com/FelixStopa/BoltUpdateTool/releases/tag/firmware-5.03), the member labelled `app_MPR05.03_B0020` contains the S122 structure and FWID `0x013e`. The *other* member carries `00.00_B013E` in its name but has prefix `01 03` and no marker at the tested offset. Its candidate address field is `0x1c000`, the same value as the size field in both C548 SoftDevice structures. This makes the opaque member a **candidate** for the main application, not a decoded or authenticated copy of it. The comparison does not imply the updater flashed files to the wrong place. Do not rename or flash files to test the inference.

### Exact stock match for the older C548 body

**Result:** all **107,628 of 107,628 bytes** of the declared `00.00_B0112.dfu` body match the corresponding addressed bytes of Nordic's public S122 8.1.1 release. No missing addresses, zero mismatches. This is stronger than the metadata comparison above. The old radio routines in this interval are present in the stock Nordic stack. They are not evidence of a Logitech-specific pairing implementation.

| Input | SHA-256 |
|---|---|
| [Nordic 8.1.1 ZIP](https://nsscprodmedia.blob.core.windows.net/prod/software-and-other-downloads/softdevices/s122/s122nrf52811.zip), linked from the [official listing](https://www.nordicsemi.com/Products/Development-software/S122/Download) | `2867d5ebc14a3064b6f47eac0e04b6221844b3d4455caaa7a58180cc297b997e` |
| `s122_nrf52_8.1.1_softdevice.hex` in that ZIP | `a88b375f02426a2002bb4f699cc337bf9bbb4e7aea3854bf0f31cb9cc91ed2ca` |
| Logitech `00.00_B0112.dfu` | `c34e24afefa129973747553c8bb060fcad07c3a198208733c8fcd63cbf141820` |
| Each compared byte sequence | `0f1cd89cbe99ab52ec1fde5b44063582260855c47d7c9d83b3c50229d5105854` |

The HEX explicitly covers `[0x1000, 0x1b46c)`. Compare it with the DFU beginning at file byte 32. The 32-byte wrapper and 292 trailing DFU bytes are outside the claim, as are 2,904 other addressed bytes in the Nordic HEX below `0x1000`. An independent check used GNU binutils on the analysis host to inspect the HEX sections, convert them, and compare the interval with `cmp`. The aligned comparison passed; shifting the DFU start by one byte failed. REA identified the previously carved file on that host; the file comparison was done by the two independent decoders, not by REA or a flash dump.

To reproduce, supply your own copies: `uv run checks/stock_s122.py 00.00_B0112.dfu s122_nrf52_8.1.1.zip`. The check pins the reference ZIP, requires the complete addressed interval, and compares the body, not the wrapper. No vendor files are in the repository.

**Limit:** the newer clear file identifies **8.1.2**, not 8.1.1. It is not covered by this stock-match result. Comparing different revisions cannot identify proprietary additions. The opaque application candidate and the peripheral's behavior during fresh Bolt pairing remain unverified.

## 4. Update procedure

Observed, from the README of https://github.com/FelixStopa/BoltUpdateTool:

- Runtime mode: USB `046D:C548`, HID++ 1.0, vendor interface usage page `0xFF00` usage `0x0001`.
- The updater prepares DFU mode through register `0xF5`.
- Bootloader mode: USB `046D:AB07`, HID++ 2.0, DFU feature `0x00D0`.
- The bootloader rejects images with status `0x27` when the package is incompatible, damaged
  or a downgrade.

## 5. ESP32 receiver: what blocks it

- The [ESP32-S3 security-profile probe](../checks/central_profile/README.md) builds with ESP-IDF 5.4.2 and runs in QEMU. The linked NimBLE configuration requested LE Secure Connections Only and level 4. The real target compiler rejected separate profile changes enabling legacy pairing, enabling debug keys, disabling SC-only, or lowering level 4 to 3. This checks software settings, not the security or compatibility of a radio link.
- A new receiver can establish its own bond if the peripheral accepts fresh pairing. Whether a Logitech device will accept the prototype in Bolt mode is unknown. The existing bond is not needed to test fresh pairing.
- The acceptance test for a replacement is fresh pairing through the Bolt receiver workflow, physical input over the prototype's USB port and input again after reconnecting without re-pairing. Direct Bluetooth pairing with a computer is neither required nor sufficient. The [host-side reference](bolt-pairing.md) separates software tests from evidence that needs physical hardware.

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

- Rebuild any absolute cross-reference analysis using the supported `0x1000` mapping for the two readable packages. The base-zero Ghidra export above records the historical first run, not the validated mapping.
- Test one awake peripheral on a spare channel. The earlier eight-second BLE scan, while the paired devices were offline, does not answer the compatibility question.
- Verify the new slot, physical input and reconnection after fresh Bolt pairing. Until then, report emulator and USB format checks separately from Bolt interoperability.

## 8. Related public work

- https://github.com/decrazyo/unifying: open re-implementation of the Unifying protocol.
  Unifying is a different, older protocol and does not apply to Bolt.
- https://github.com/bilogic/logitech-unifying-device: ESP8266 and nRF24L01 Unifying devices.
  Also Unifying only.
