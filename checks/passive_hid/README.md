# Passive USB enumeration probe

This standalone ESP32-S3 application tests the native USB path before adding a radio. Linux should see a product named `Passive S3 HID probe` with one HID interface and the keyboard report descriptor from [`rd0.bin`](../../evidence/rd0.bin). It does not use Logitech's USB identity. It advertises report protocol only, not a boot keyboard. There is no Bluetooth stack enabled, button handler, or application code to submit interrupt IN reports. A host control request for the input report gets only zeroes (all keys released).

Build from this directory in ESP-IDF 5.4.2. The component manager needs access to its registry on the first build. Keep the repository layout intact: CMake generates the descriptor initializer from the checked-in evidence, not from a duplicate array.

```sh
idf.py set-target esp32s3
idf.py build
```

The ESP-IDF 5.4.2 build produced a 227,760-byte S3 application (SHA-256 `bcd7470ec85704adacbf33a1c71226c3fe0d1d09d0a74d975adc84a3c9d5d48e`). Offline inspection found one copy of the exact 67-byte descriptor and the probe's product string in that binary. `esptool image-info` validated its checksum. REA recognized the merged bootloader, partition table and application as an ESP flash image. These checks do not prove that the board enumerates. The board used for this project has two connections. `COM` is the UART bridge for identification and flashing; the separate native `USB` connector carries HID. Seeing the bridge or a serial console on either port does not pass this test. Preserve the existing firmware and verify the recovery path before any flash write.

On a physical ESP32-S3, Linux enumerated `Passive S3 HID probe` at 12 Mbit/s. The checker below passed: one `usbhid` interface and all 67 descriptor bytes equal to `rd0.bin`. The original receiver was connected separately with three HID interfaces. A separate `GET_REPORT(Input)` request to this probe returned 16 zero bytes (all keys released). The test initialized the payload buffer to `0xa5` so an unchanged buffer could not pass. This was a response on the control endpoint; no interrupt input or physical key events were tested.

On Linux, use `lsusb -t` to locate the native USB port. From the repository root, pass that device's sysfs path (replace `3-2` below). The checker reads cached kernel metadata, not `/dev/input` events. It does not pick the first keyboard it sees.

```sh
python3 -I checks/passive_hid/verify_usb.py /sys/bus/usb/devices/3-2
```

A pass means the product string matches, its sole interface is bound to `usbhid`, and the 67-byte report descriptor is byte-for-byte identical to the reference. It does not establish key delivery or Bolt compatibility. To run the checker tests without hardware: `python3 -I tests/test_passive_usb.py -v`.
