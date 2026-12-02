# ObdCraft

An open reader for a car's diagnostic connector, built the same way as [BusCraft](https://github.com/hardcraft-ai/buscraft):
a Raspberry Pi Pico, the connector, a handful of parts, and a line protocol that is the same over USB, Wi-Fi and
Bluetooth.

> **Status:** just started (December 2026). The prototype has not been connected to a car yet. The table below says
> exactly what exists.

## Start here

1. **Build the prototype:** [docs/wiring.md](docs/wiring.md). A Pico, one CAN transceiver, a 5 V regulator, the
   connector, about ten wires.
2. **Point your AI assistant at [skill/obdcraft/SKILL.md](skill/obdcraft/SKILL.md).** It tells the assistant what is
   here, what is not, how to test, and the rules it must keep.
3. **Try it with nothing connected:** flash the board, open its serial port (or the
   [console](https://hardcraft-ai.github.io/obdcraft/console/) over Bluetooth) and type

   ```
   ++can 500000 selftest       the transmit pin read back by the receiver
   ++sim 1                     a pretend control unit on the same board
   ++obd 01 0C                 engine speed      -> 7E8 41 0C 0D A8, ok 1
   ++obd 09 02                 identification    -> a reply in several frames
   ++obd 04                    clearing codes    -> refused: read only
   ```
4. **Pick something from the list below**, or bring your own car and write its decoder.

## What exists

| Part | State |
|---|---|
| Wiring of the prototype | Drawn. Not built or tested yet. |
| `fw-pico/can/frame.c`: classical CAN frames to and from bus bits (11- and 29-bit identifiers, stuffing, CRC-15) | Tested on a host against an independent encoder (`fw-pico/test`). Not yet run against a hardware CAN controller. |
| `fw-pico/can/can.pio`, `fw-pico/src/canbus.c`: CAN on the Pico's PIO (the RP2040 and RP2350 have no CAN controller): receive, acknowledge, transmit with arbitration | Runs on a Pico 2 W **in loopback** (the transmit pin read back by the receiver, no transceiver, no second node): 20000 random frames each at 250, 500 and 1000 kbit/s without an error. Not yet on a real bus; arbitration against another node is untested. Not built for the RP2040 yet. |
| `fw-pico/obd/`: diagnostic requests over CAN on 11- and 29-bit identifiers, replies in several frames, the read-only list of services, and a pretend control unit to develop against | Host tested, and run on the board in loopback: `++obd` against the pretend unit through the real CAN code, single and multi-frame replies, refusals. Never run against a car. |
| The links: USB serial, Bluetooth LE, Wi-Fi with a TCP socket; identity, Wi-Fi settings ([craftcore](https://github.com/hardcraft-ai/craftcore)) | Run on a Pico 2 W over USB and Bluetooth. A [console in the browser](https://hardcraft-ai.github.io/obdcraft/console/) reaches the adapter over Bluetooth from Chrome on a computer and, on an iPhone, from a browser app that adds Web Bluetooth. |
| Host protocol for existing reader apps (their command language) | Not started. Today's commands are `++can`, `++obd`, `++frames`, `++sim`, `++stat`, `++selftest`. |
| K-line for cars before CAN | Not started. Pins reserved. |
| Stand-alone power, sleep, on-board log | Not started. |

## Principles

- **Read only.** The firmware passes diagnostic services that read. Services that write to a control unit (coding,
  programming, actuator tests) do not pass, whatever the host asks for.
- **Original work only.** No vendor code, no copied documents, facts in our own words:
  [CONTRIBUTING.md](CONTRIBUTING.md).
- **Say what was tested.** Every claim in this repository is either tested, and says on what, or marked as not tested.

## Build

Needs the [Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.2.0, CMake, Ninja, `arm-none-eabi-gcc` and Python 3.
The build fetches craftcore at the commit pinned in `fw-pico/CMakeLists.txt`.

```sh
cd fw-pico
cmake -S . -B build -G Ninja -DPICO_SDK_PATH=/path/to/pico-sdk      # for a Pico 2 W; other boards: -DPICO_BOARD=...
ninja -C build
```

Hold BOOTSEL while plugging in the Pico and copy `build/obdcraft-pico.uf2` to the drive that appears.

## Test

```sh
cd fw-pico
cc -Wall -o /tmp/test_frame test/test_frame.c can/frame.c && /tmp/test_frame | python3 test/oracle.py
cc -Wall -Ican -Iobd -o /tmp/test_obd test/test_obd.c obd/*.c can/frame.c && /tmp/test_obd
```

## Licences

Code: Apache-2.0 ([LICENSE](LICENSE)). Documentation and drawings: CC BY 4.0 ([docs/LICENSE](docs/LICENSE)). Hardware
design files, when there are some: CERN-OHL-S-2.0.
