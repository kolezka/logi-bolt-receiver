# Keyboard bridge core

This prototype converts standard **eight-byte boot keyboard input** into the unnumbered 16-byte report described by `../evidence/rd0.bin`. The boot report is a test input contract, not an observation of what an MX Keys Mini sends in Bluetooth report mode. Do not select this decoder based on length. A BLE host must explicitly negotiate boot protocol and subscribe to the boot keyboard input characteristic, or parse the device's report map and use a separate decoder.

In the pinned ESP-IDF v5.4.2 source, the BLE notification subscription loops in [Bluedroid](https://github.com/espressif/esp-idf/blob/v5.4.2/components/esp_hid/src/ble_hidh.c#L312-L322) and [NimBLE](https://github.com/espressif/esp-idf/blob/v5.4.2/components/esp_hid/src/nimble_hidh.c#L623-L632) both filter on `ESP_HID_PROTOCOL_MODE_REPORT`. Do not wire those input events directly into `kb_on_boot`. The next adapter should use `esp_hidh_dev_report_maps_get` and the event's map index and report ID to choose a verified layout. The USB descriptor from the dongle is not the Bluetooth report map of the keyboard.

## Verified build

The reference build used ESP-IDF 5.4.2 (official Linux amd64 image digest `sha256:4666cc8e769710b8f2346ba683b6ec1dd9550e2e4fe12fed5ca6e6591290f372`). Eight offline tests passed. Removing neutral-on-disconnect, dropping the neutral-before-reconnect check and shifting the last usage range each failed the corresponding test in separate copies of the C source. The application was 180976 bytes. REA 6.10.1 identified the merged 2 MiB file as an ESP flash image, SHA-256 `255f9c069498fecb5bcdb7b61271787020d80b59eb7c45f21cb80c4ea6d7c262`. Espressif QEMU booted that file and the application logged the in-memory press and disconnect check; the runner exited 0. This digest identifies that build, not all builds of this project.

## Transport contract

- One keyboard, one ordered USB IN endpoint, one serialized event loop. Construct a `kb_bridge` with a transport callback and `release_pending` initially false. The callback must copy the frame before returning true. On false it must have sent nothing.
- `kb_on_boot` sends the modifiers and supported key usages. `KB_BUSY` means the input was not accepted. The caller must retain it and retry in order, not silently coalesce a press and a release. `KB_INVALID` leaves the previous report unchanged. `KB_SENT_WITH_UNMAPPED_KEYS` means representable keys were sent but some usages do not exist in the reference USB descriptor.
- On loss of the BLE connection, cancel all buffered inputs from that connection, then call `kb_disconnect`. It queues a neutral report even if the device never sent a key-up. If busy, call `kb_flush` when USB can accept a transfer. The bridge sends the neutral frame before accepting input from a new connection. On USB reset the endpoint adapter must discard obsolete transfers and resynchronize the keyboard state. There is no concurrent or multi-keyboard adapter here.
- This project has no Bluetooth or USB driver and does not change any pairings. `app_main` checks the press and disconnect paths in memory. It does not generate input on the computer. Mouse, LEDs and vendor commands are not implemented.

## Run

From the repository root:

```sh
uv run tests/test_reference_hid.py -v
uv run tests/test_keyboard_bridge.py -v
```

The second suite builds the C core with the host compiler and decodes accepted frames using the recorded descriptor. Set `CC` to the compiler executable if needed. To cross-compile the in-memory smoke app with ESP-IDF 5.4.2 (no board needed):

```sh
cd prototype
idf.py set-target esp32s3
idf.py build
```

To boot the tested file with Espressif QEMU, start in `prototype/` with the ESP-IDF environment active:

```sh
(cd build && esptool.py --chip esp32s3 merge_bin -o smoke-flash.bin --fill-flash-size 2MB @flash_args)
python3 ../tests/run_qemu_smoke.py build/smoke-flash.bin
```

The runner requires the application to print `In-memory press and disconnect passed; no radio or USB transport`. It uses disposable emulated eFuse data and a flash snapshot. On a read-only container filesystem, provide writable temporary directories at `/tmp` and `/var/tmp`. A boot log alone is not a pass. Neither compilation nor this test proves pairing, RF, USB enumeration, or Bolt compatibility.
