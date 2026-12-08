# MX Keys Mini on a physical ESP32-S3

**2026-12-08: the keyboard authenticated the S3 on Easy-Switch channel 1, and the S3 read its complete 258-byte HID report map.** This verifies the keyboard-to-receiver BLE link. No physical input report was read or forwarded in this trial. Reconnect after power loss and latency relative to Bolt have not been measured.

The intended path is `keyboard → BLE → ESP32-S3 → USB HID → computer`. The computer should not need Bluetooth. We started by asking whether the proprietary Bolt pairing path could be reproduced. The practical goal is now responsiveness comparable to the original receiver, not protocol identity. [Firmware research](findings.md) and the [reference Bolt pairing workflow](bolt-pairing.md) document the separate compatibility question.

## What ran on hardware

These were separate firmware builds and experiments, not one integrated receiver.

| Stage | Observed result | Limit |
|---|---|---|
| Native USB | Linux bound `usbhid` to the S3. Its 67-byte keyboard report descriptor matched the original receiver fixture; a control read returned 16 neutral input bytes. [USB probe](https://github.com/kolezka/logi-bolt-receiver/pull/3) | No physical key or interrupt transfer was tested. |
| Radio controls | On the same physical S3, the lab advertisement was absent, present, then absent across transmitter off/on/off trials. A separate controlled peer test read the expected GATT value for the matching peer and service. [Radio controls](https://github.com/kolezka/logi-bolt-receiver/pull/4), [GATT link](https://github.com/kolezka/logi-bolt-receiver/pull/5) | Neither trial used an MX keyboard. The [bench authentication work](https://github.com/kolezka/logi-bolt-receiver/pull/6) is distinct from the physical keyboard result below. |
| Original Bolt reference | All three Easy-Switch channels reported paired. Channel 2 was active through receiver slot 5. Channel 1 was explicitly available for replacement. With its LED blinking, the original receiver reported `MX Keys Mini` and authentication metadata in USB notification `0x4f`. Discovery cancellation was acknowledged. | A receiver slot is not a keyboard channel. No pair command was sent by the original Bolt; `0x4f` is not an over-the-air packet. |
| S3 discovery | During a 90-second active BLE scan the S3 received the exact complete local name `MX Keys Mini`. Scan completed normally (`reason=0`, 9,958 reports across all advertisers, name matched, lab marker not seen). | Name matching selects a candidate; it does not authenticate one. The report count is not a device count. |
| S3 authentication and HID discovery | The operator confirmed a code on the keyboard. The S3 reported `Authenticated link`; its firmware required encryption, authentication, and a 16-byte key before querying the HID service. `descriptor complete` followed, and the saved descriptor length and digest were checked independently on the host. | This was fresh, user-confirmed BLE pairing. It did not establish proprietary Bolt compatibility, persistent reconnect, or USB delivery. |

The original Bolt on channel 2 is the comparison device. The spare C6 was not part of the successful keyboard trial. A ROM identity read after automatic USB reset worked on that board; reopening its port did not reliably verify manual recovery. No C6 trial firmware was needed for these results.

## Build and report fingerprints

The S3 was programmed through its serial bridge. Native USB HID was tested separately on the native USB port. The scan and authentication builds used ESP-IDF 5.4.2. Only the application was replaced for these two trials; its readback and the unchanged bootloader and partition table were verified. The hashes below identify tested artifacts, not a promise that another build environment will produce the same binary.

| Artifact | SHA-256 |
|---|---|
| Active discovery S3 application | `6e3d5481032313ceba04077c36b0578f478f30873004ff2dfb96b5c32ee4ed25` |
| Authentication and HID discovery S3 application (523,696 bytes) | `87733f9d479c073c516599fd02b45fd39f4dcbeb3024d7406d1ee07c9b007a8d` |
| BLE HID report map (258 bytes) | `19e3045c5a12c76762c13df56872abc47a7ea078f8763ea8b879f2c99e5d7eb0` |
| Original USB keyboard descriptor ([fixture](../evidence/rd0.bin), 67 bytes) | `9894cee1062a2bc506b14b5b8433620f55afd7062fee45e942873d35689e6ac9` |

The keyboard exposed nine Report characteristics and a Boot Keyboard Input characteristic. In report protocol, the map declares these **payload** sizes (bytes, excluding a report ID):

| Report ID | Input | Output | Feature |
|---|---:|---:|---:|
| 1 | 7 | 1 | |
| 3 | 4 | | |
| 4 | 1 | | |
| 5 | 1 | | |
| 9 | | | 48 |
| 11 | 2 | | |
| 17 | 19 | 19 | |

Input report 1 declares eight one-bit modifiers (keyboard usages `0xe0` through `0xe7`) and six one-byte key usages. **There is no reserved byte after the modifiers.** The existing [keyboard conversion core](../prototype/main/keyboard_bridge.c) expects an eight-byte boot report with that reserved byte. Do not pass this seven-byte payload to it as if it were a boot report. Identify the input characteristic by its Report Reference (ID 1, input), then translate the declared layout or explicitly adapt it before using the core.

## Next hardware acceptance tests

1. Reboot the S3 without erasing bond storage. Select channel 1 with a short press, not a long press. Verify an authenticated connection to the stored peer without another code. The fresh-pairing probe alone does not implement this reconnect test.
2. Subscribe to the verified keyboard input characteristic. On the computer, identify the S3's native USB HID interface separately from the original Bolt. Require one agreed physical Shift press **and release** to arrive through that interface. Check that disconnecting with a key held releases it. Do not record normal typing.
3. Only then measure responsiveness against channel 2 on the original Bolt: same keyboard, host, physical actuation reference and timestamp method; report sample counts, median, p95, missed releases and first key after idle separately. The receiver's 1 ms USB polling interval is not end-to-end keyboard latency.

No passkeys, bond keys, private addresses, saved host names, flash backups, raw serial logs or keystrokes are included here.
