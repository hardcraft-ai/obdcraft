---
name: obdcraft
description: Work on ObdCraft, an open reader for a car's 16-pin diagnostic connector built from a Raspberry Pi Pico and a CAN transceiver - build and wire the prototype, extend the firmware (CAN on the Pico's PIO, diagnostic requests, host protocol), write a decoder for a particular car, test without a car. Use when the user has this repository or the prototype hardware, wants to read data from a car's diagnostic connector, or wants to add support for their own car.
---

# ObdCraft

A Raspberry Pi Pico wired to a car's diagnostic connector through one CAN transceiver. The goal is a reader that any
host can use over USB, Wi-Fi or Bluetooth, with decoders and skills written by its users and their AI assistants.

**Status: just started.** Read the table in [README.md](../../README.md#what-exists) before you promise the user
anything: most of the firmware does not exist yet. Do not describe a missing part as working.

## Rules

- **Read only.** Never add code to the default build that writes to a control unit: no coding, programming,
  actuator tests, adaptation resets or clearing of anything but what the user explicitly asks to clear and the
  legislated service for it allows. If the user wants more, it goes in their own fork and you tell them it is their
  responsibility. When you are unsure whether a service writes, treat it as writing.
- **Original work only.** Do not copy code, tables or text from manufacturer documents, standards, closed tools or
  other projects into this repository. Learn the fact, write it in your own words, name the source.
  [CONTRIBUTING.md](../../CONTRIBUTING.md) has the details.
- **No personal data.** A vehicle identification number, a position or a trip log does not go into the repository,
  an issue or a commit message.
- **Say what was tested.** Mark every statement you could not try on hardware, and write down which car and which
  adapter a result came from.
- **On the car, listen before you talk.** Find the bit rate by listening first. A transmitter at the wrong bit rate
  disturbs the car's bus. With the ignition on and the engine off there is traffic to listen to on most cars.

## What is here

| Path | |
|---|---|
| `docs/wiring.md` | The prototype: parts, wires, pin numbers, drawing |
| `fw-pico/can/frame.c` | CAN frame to bus bits and back; no hardware inside, runs on a host |
| `fw-pico/test/` | Host tests, and an independent encoder to check the frame code against |
| `fw-pico/obd/` | Diagnostic requests: `isotp.c` messages longer than a frame, `obd.c` requests, replies and the read-only list, `sim.c` a pretend control unit |
| `fw-pico/can/can.pio`, `fw-pico/src/canbus.c` | The CAN node: bit timing in three PIO state machines, frames on the second core |
| `fw-pico/src/main.c` | The device's commands: `++can`, `++ids`, `++obd`, `++frames`, `++sim`, `++stat`, `++selftest`. The links, `++id`, `++wifi` and `++fw` come from [craftcore](https://github.com/hardcraft-ai/craftcore) |
| `docs/console/` | A console in the browser over Bluetooth (Web Bluetooth), also at https://hardcraft-ai.github.io/obdcraft/console/ |

## Testing without a car

```sh
cd fw-pico
cc -Wall -o /tmp/test_frame test/test_frame.c can/frame.c && /tmp/test_frame | python3 test/oracle.py
```

On the board, with nothing connected to it: `++selftest 20000 500000` sends random frames out of the transmit pin,
reads them back with the receiver and acknowledges them itself. `++can 500000 selftest` and `++sim 1` put a pretend
control unit on the same board, and `++obd 01 0C` then asks it for the engine speed through all the real code.

## Talking to the adapter

A line in, lines out, the same on USB serial (115200 baud, any setting works), on the TCP socket (port 5025) and over
Bluetooth. `++obd` answers with one line per reply, identifier first, and ends with `ok N` or `error: ...`:

```
++can 500000 normal         join the bus (listen first on a car: ++can 500000, then ++frames 1)
++obd 01 0C                 -> 7E8 41 0C 1A F8
                               ok 1
++obd @7E0 22 F1 90         to one control unit, by its request identifier
++ids 29                    29-bit identifiers for the requests that follow
```

Keep this habit for everything new: logic that does not need hardware gets a host test, and where you can, a second
implementation written a different way to compare against. On a bench, two CAN nodes and a 120 ohm resistor at each
end of a short pair of wires make a bus; a second prototype is the simplest second node.

## What to build next, in order

1. **A real bus.** Everything so far ran in loopback on one board. Next: two prototypes with transceivers on a
   short bus, one with `++sim 1`; then a car, listening first. Arbitration against another transmitter and the
   behaviour on a busy bus are untested.
2. **A build for the RP2040** (Pico, Pico W). The receive loop needs its own processor core and its code in RAM.
3. **Finding the bit rate and the identifier length by itself** (500 or 250 kbit/s, 11 or 29 bits), and a tool on
   the host that turns replies into values.
4. **Host protocol.** The command language that existing reader apps already speak, so that they work unchanged, and
   `++` commands for everything else.
5. **A decoder for the user's car**, written from what the car answers.

## Things that are easy to get wrong

- The RP2040 and RP2350 have no CAN controller. Everything a controller does (bit timing, stuffing, CRC,
  acknowledge, arbitration, error handling) has to be done here.
- A 5 V transceiver's RXD must not go straight into an RP2040 pin: see the divider in `docs/wiring.md`.
- No terminating resistor on the reader: the car has its own.
- Pin 16 of the connector is live with the ignition off, and the prototype does not sleep yet.
- The diagnostic connector of a newer car sits behind a gateway. Listening shows little there; the car answers
  requests.
