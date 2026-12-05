# What counts as a paired Bolt device?

A successful replacement must complete fresh pairing with a Bolt peripheral and deliver its physical input over USB after reconnecting. A pass in the USB emulator or an ordinary Bluetooth connection to a computer does not demonstrate this. The receiver's existing bonds do not have to be moved or extracted to test a new pairing.

## Host-side sequence

Source: installed Solaar 1.1.20 (distribution package `1.1.20-2`). This is **client behavior**, not a radio trace. The source references are [the CLI](https://github.com/pwr-Solaar/Solaar/blob/1.1.20/lib/solaar/cli/pair.py), [the receiver methods](https://github.com/pwr-Solaar/Solaar/blob/1.1.20/lib/logitech_receiver/receiver.py) and [the notification handlers](https://github.com/pwr-Solaar/Solaar/blob/1.1.20/lib/logitech_receiver/notifications.py).

| Stage | What the client does or observes | What this does not prove |
|---|---|---|
| Discovery | `BoltReceiver.discover()` starts the receiver's discovery window. Solaar joins the identity and name fragments for one discovery counter. | A candidate is not a bond. An acknowledged request is not a discovered device. |
| Pair request | The CLI passes the selected candidate and its advertised authentication method to `pair_device()`. | The return from the register write does not prove user confirmation or success. |
| User confirmation | Solaar describes the keyboard or mouse confirmation requested for that candidate and waits for further receiver events. | A prompt alone does not establish that the user acted or that the radio link authenticated. |
| Completion | In the pairing-status handler, a successful completion triggers registration of the reported slot. An error clears the new-device result. The CLI has a separate connection-notification path as well. | Closing the window is not sufficient. Neither a CLI message nor a simulated slot proves a new bond on hardware. |

## Seven tests with no receiver access

[`checks/solaar_pairing.py`](../checks/solaar_pairing.py) calls the installed Solaar code with an in-memory receiver. Three discovery tests pass synthetic fragments through `base.make_notification` and the real receiver dispatcher. Three status tests use the dispatcher, and one runs the CLI with a simulated discovery timeout. Hardware discovery, HID traffic and real passkeys are not used.

| Case | Observed result |
|---|---|
| Name and identity with the same discovery counter, either arrival order | Both populate one candidate, with no pair request and no slot registration. |
| Name from another counter with the same low byte arrives in between | That name is not attached to the candidate. A later name with the full matching counter is accepted. |
| A new discovery window opens | Counter, address, authentication and name are cleared; a new name can be tracked without registering anything. |
| Completion without error, synthetic slot 3 | The receiver mock's registration method is called once with slot 3; its returned object becomes `new_device`. |
| Window closes without completion | No error, but also no registration or new device. |
| Completion-shaped status carrying a timeout | Error is `device timeout`; nothing is registered. |
| CLI discovery ends with no candidate | No pair request and no registered device, yet the last printed line is `Paired device`. |

Run on Linux with the distribution's Solaar package installed. This separate check does not silently skip a missing dependency:

```sh
python3 -IB checks/solaar_pairing.py -v
```

The reference run passed all seven cases as an unprivileged user in a service with `PrivateDevices=yes`, `PrivateNetwork=yes` and a read-only system. These are characterization tests of this Solaar version, not tests of Logitech firmware.

## Acceptance on hardware (not run)

1. Record occupied slots, then use an unused peripheral channel and normal user-confirmed Bolt pairing. Keep the original pairing intact. Do not collect passkeys, private addresses or raw keyboard traffic for publication.
2. Require an independently readable new slot attributable to that peripheral. A closed window or the CLI success line is insufficient.
3. With the computer's own Bluetooth disabled, verify one agreed physical press and release via the prototype's USB input device. Power-cycle the prototype and repeat without pairing again.

This leaves a specific open question: will the actual peripheral accept the prototype in the Bolt workflow? Host-side notifications cannot answer it. No live pairing was started for these tests.
