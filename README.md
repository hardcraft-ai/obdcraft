# ObdCraft

An open reader for a car's diagnostic connector, built the same way as [BusCraft](https://github.com/hardcraft-ai/buscraft):
a Raspberry Pi Pico, the connector, a handful of parts, and a line protocol that will be the same over USB, Wi-Fi and
Bluetooth.

> **Status:** just started (December 2026). The prototype has not been connected to a car yet. The table below says
> exactly what exists.

## Start here

1. **Build the prototype:** [docs/wiring.md](docs/wiring.md). A Pico, one CAN transceiver, a 5 V regulator, the
   connector, about ten wires.
2. **Point your AI assistant at [skill/obdcraft/SKILL.md](skill/obdcraft/SKILL.md).** It tells the assistant what is
   here, what is not, how to test, and the rules it must keep.
3. **Pick something from the list below**, or bring your own car and write its decoder.

## What exists

| Part | State |
|---|---|
| Wiring of the prototype | Drawn. Not built or tested yet. |
| `fw-pico/can/frame.c`: classical CAN frames to and from bus bits (11- and 29-bit identifiers, stuffing, CRC-15) | Tested on a host against an independent encoder (`fw-pico/test`). Not yet run against a hardware CAN controller. |
| `fw-pico/can/can.pio`, `fw-pico/src/canbus.c`: CAN on the Pico's PIO (the RP2040 and RP2350 have no CAN controller): receive, acknowledge, transmit with arbitration | Runs on a Pico 2 W **in loopback** (the transmit pin read back by the receiver, no transceiver, no second node): 20000 random frames each at 250, 500 and 1000 kbit/s and 5000 at 125 kbit/s without an error. Not yet on a real bus, and arbitration against another node is untested. Not built for the RP2040 yet. |
| `fw-pico/obd/`: diagnostic requests over CAN on 11- and 29-bit identifiers, replies in several frames, the read-only list of services, and a pretend control unit to develop against | Tested on a host (`fw-pico/test/test_obd.c`). Not yet joined to the CAN node on the board, and never run against a car. |
| Host protocol: the command language that existing reader apps speak, plus `++` commands as in BusCraft | Not started. |
| K-line for cars before CAN | Not started. Pins reserved. |
| Stand-alone power, sleep, on-board log | Not started. |

## Principles

- **Read only.** The firmware passes diagnostic services that read. Services that write to a control unit (coding,
  programming, actuator tests) do not pass, whatever the host asks for.
- **Original work only.** No vendor code, no copied documents, facts in our own words:
  [CONTRIBUTING.md](CONTRIBUTING.md).
- **Say what was tested.** Every claim in this repository is either tested, and says on what, or marked as not tested.

## Test

```sh
cd fw-pico
cc -Wall -o /tmp/test_frame test/test_frame.c can/frame.c && /tmp/test_frame | python3 test/oracle.py
cc -Wall -Ican -Iobd -o /tmp/test_obd test/test_obd.c obd/*.c can/frame.c && /tmp/test_obd
```

## Licences

Code: Apache-2.0 ([LICENSE](LICENSE)). Documentation and drawings: CC BY 4.0 ([docs/LICENSE](docs/LICENSE)). Hardware
design files, when there are some: CERN-OHL-S-2.0.
