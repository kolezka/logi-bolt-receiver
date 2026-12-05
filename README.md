# logi-bolt-receiver

Reverse engineering notes on the Logi Bolt USB receiver (USB `046d:c548`) and on building a
receiver replacement on an ESP32.

Status: early. Nothing here is a working replacement. Every claim is labelled as observed,
inferred or unknown.

## Contents

| Path | What |
|---|---|
| `docs/findings.md` | Findings so far, with sources and open questions |
| `evidence/` | Report descriptors read from the receiver and a read-only HID++ probe script |
| `scripts/` | Firmware extraction and image inspection helpers |

## Not included

- Firmware images. They are Logitech's software and are not redistributable here. The download
  sources are listed in `docs/findings.md`.
- Capture files or memory dumps containing pairing keys.
- Serial numbers of the receiver under test.

## Licence

Original scripts and notes in this repository may be used under the MIT licence. Logitech and
Logi Bolt are trademarks of Logitech, which is not affiliated with this project.
