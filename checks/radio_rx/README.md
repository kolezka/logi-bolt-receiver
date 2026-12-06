# Passive radio control

This standalone ESP32-S3 bench test asks one question: does a known BLE advertisement reach the board? It does not discover Bolt devices, pair, present a USB keyboard, or test a key press. Do not select or change an Easy-Switch slot. Use the board's COM/UART bridge to read the application log.

Build from this directory with `IDF_TARGET=esp32s3 idf.py build` in ESP-IDF 5.4.2. The firmware enables the NimBLE observer role only. On sync it opens one passive 30-second scan per boot. The application records a boolean match; it does not print peer addresses, names, RSSI or payloads. A failed initialization, interrupted window or host reset invalidates that run.

## Hardware procedure

1. With the test advertiser **off**, reset the board. Require `passive window started` and `window complete: marker=not seen`. If the marker appears, the positive control will not distinguish the intended transmitter.
2. Repeat after arranging a short, non-connectable legacy advertisement from a lab-owned transmitter within the scan window. Include one complete 128-bit service UUID list (AD type `0x07`) containing only `bf6f0041-ecb9-47a4-9c77-b232f35f394b`. Put it in the primary advertisement, not the scan response. This public marker is a fixture, not device authentication.
3. Require `test marker received` and `window complete: marker=seen` on that boot. Stop the test advertisement. A `not seen` result alone is inconclusive; check the transmitter independently before diagnosing the board.

From the repository root, `uv run python -I tests/test_radio_marker.py -v` tests the real C matcher with valid and malformed synthetic advertisements. A successful build or parser test is not a hardware result. Even a passing over-the-air control demonstrates reception only, not Bolt compatibility.
