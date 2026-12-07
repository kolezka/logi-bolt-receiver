# Single-peer BLE link check

Can an ESP32-S3 connect to an owned Linux test peripheral, read one known value and disconnect? This is a GAP/GATT transport test, not Bolt discovery or pairing. It does not expose USB HID or use the keyboard. Pairing and persistent bond storage must be disabled. A service UUID plus a public address selects the fixture; neither authenticates it.

## Physical result (2026-12-07)

The same S3 firmware and Linux adapter ran both trials on separate boots. With a different service UUID advertised, the S3 finished its scan without requesting a connection and the peripheral received no reads. With the expected UUID, the S3 requested one connection, reported an established link, matched the 12-byte fixture value and reported disconnection. The Linux characteristic received exactly one read request. Both trials ended with the advertisement released; BlueZ reported zero active advertising instances afterward.

The 446,432-byte application built with ESP-IDF 5.4.2 and passed flash readback on the S3. Host REA recognized the merged image as `esp-flash-image`. Only the application was replaced; the installed bootloader and partition table still matched their pre-test copies. This test did not use an MX device, perform authenticated pairing, verify reconnection with a stored bond, or generate keyboard input.

## Procedure

Use a spare, owned Linux Bluetooth adapter with a public address, BlueZ, Python D-Bus and GLib. Do not start the peripheral if that adapter is already advertising. Build in ESP-IDF 5.4.2 with `IDF_TARGET=esp32s3`.

1. Run `python3 make_fixture.py /private/path/fixture OWN_ADAPTER_ADDRESS` with the adapter's actual public address. This creates a fresh service UUID, characteristic UUID and 12-byte test value. Export `LINK_FIXTURE_DIR` as the absolute directory containing `bench_fixture.h` before running `idf.py build`. Keep the generated files, build and UART logs private: the compiled application contains the adapter address.
2. Verify the board, flash backup, installed partition layout and application readback before testing. Use COM for logs and reset. Do not change any keyboard channel.
3. Run `python3 peripheral.py /private/path/fixture/peripheral.json --wrong-service` on the test host. After `fixture: ready`, boot the S3 once. Require `finished without a fixture` and no read at the host. The address and connectability match; only the advertised service UUID differs. Wait for `fixture: released` or stop the helper with SIGTERM before the next trial.
4. Repeat without `--wrong-service`. The S3 must report one request, link establishment, `fixture value matched` and `disconnected: fixture=matched`. Require exactly one `fixture: read requested` at the Linux application and release of its advertisement. A missing marker, timeout, host reset, or unconfirmed teardown is not a pass. If the adapter advertises with a private address, the public-address check will not select it; do not broaden the filter to arbitrary devices.

One 12-second passive scan starts per boot. Only a connectable advertisement from the configured public address with the complete matching service UUID can trigger one connection attempt. The board performs one read of the fixture characteristic by UUID, compares the returned bytes and terminates the link. The application does not send an ATT write, initiate pairing or log nearby advertisers. The fixture's cleartext value is synthetic test data, not a credential.
