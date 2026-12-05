# Secure Connections build probe

This standalone ESP32-S3 app checks a prerequisite for a Bolt receiver, not Bolt interoperability. It uses the real NimBLE types and linked configuration in ESP-IDF **v5.4.2**. It does not initialize a Bluetooth controller, discover a peer, emit USB input, or store a bond.

The build requires the central role, security manager, LE Secure Connections, SC-only mode, and security level 4. Legacy pairing and debug keys must be off. On startup it checks the linked `ble_hs_cfg` values for SC, SC-only and level 4. In memory, one synthetic `ble_gap_sec_state` with encryption, authentication, bonding and a 16-byte key passes. Clearing each flag separately or shortening the key must fail. `bonded` in a fixture is not evidence that a device stored or restored a real bond.

In this IDF version, `ble_gap_sec_state` reports link properties but has no per-link SC bit. Setting a build option is not a measurement of a connection. A real adapter needs a trusted confirmation UI, a freshly authenticated intended peer and a reconnect test before admitting its input. In the pinned NimBLE port, the defaults for `BLE_SM_IO_CAP` and `BLE_SM_MITM` are `BLE_HS_IO_NO_INPUT_OUTPUT` and `0`. This probe does not override them or initiate pairing. A board without a screen must not advertise a usable display until a trusted host UI can actually show the prompt. Solaar's Bolt CLI shows a keyboard prompt or a mouse-button sequence on the computer; that observation is not a specification of the radio handshake.

The 224,640-byte test application was cross-built for ESP32-S3. Its sealed 2 MiB QEMU flash had SHA-256 `76d7646ee297fb0ab315096664fcf6862ad45273b9bb53b0c67a7c180e3e8305`. Four independent preprocessing controls with the target compiler rejected level 3, SC-only off, legacy on and debug keys on at the intended diagnostic. The original configuration passed before and after the controls.

From this directory, in the v5.4.2 ESP-IDF environment:

```sh
idf.py set-target esp32s3
idf.py build
(cd build && esptool.py --chip esp32s3 merge_bin -o profile-flash.bin --fill-flash-size 2MB @flash_args)
python3 ../../tests/run_qemu_smoke.py --project central-profile build/profile-flash.bin
```

The required application marker is `profile: SC-only configuration and synthetic link checks passed; radio not started`. A ROM banner, a compiler success or the keyboard demo's marker is not a pass. No board is required. The tested SDK image digest is recorded in [the keyboard prototype notes](../../prototype/README.md).
