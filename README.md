# ObdCraft

An open reader for a car's diagnostic connector, built the same way as [BusCraft](https://github.com/hardcraft-ai/buscraft):
a Raspberry Pi Pico, the connector, a handful of parts, and a line protocol that is the same over USB, Wi-Fi and
Bluetooth.

> **Status:** just started. Nothing here has been connected to a car yet.

## Principles

- **Read only.** The firmware passes diagnostic services that read. Services that write to a control unit (coding,
  programming, actuator tests) do not pass, whatever the host asks for.
- **Original work only**, as in BusCraft: no vendor code, no copied documents, facts in our own words.

## What exists

| Part | State |
|---|---|
| `fw-pico/can/frame.c` | Classical CAN frames to and from bus bits (11- and 29-bit identifiers, stuffing, CRC-15). Tested on a host against an independent encoder: `fw-pico/test`. Not yet run against a hardware CAN controller. |
| CAN on the Pico's PIO (the RP2040 has no CAN controller) | not started |
| Diagnostic requests, host protocol | not started |

## Test

```sh
cd fw-pico
cc -Wall -o /tmp/test_frame test/test_frame.c can/frame.c && /tmp/test_frame | python3 test/oracle.py
```

## Licences

Code Apache-2.0. Hardware and documentation will follow BusCraft (CERN-OHL-S-2.0, CC BY 4.0).
