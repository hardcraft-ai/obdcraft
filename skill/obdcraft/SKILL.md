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
| `fw-pico/test/` | Host test and an independent encoder to check against |

## Testing without a car

```sh
cd fw-pico
cc -Wall -o /tmp/test_frame test/test_frame.c can/frame.c && /tmp/test_frame | python3 test/oracle.py
```

Keep this habit for everything new: logic that does not need hardware gets a host test, and where you can, a second
implementation written a different way to compare against. On a bench, two CAN nodes and a 120 ohm resistor at each
end of a short pair of wires make a bus; a second prototype is the simplest second node.

## What to build next, in order

1. **Receive on the Pico's PIO.** Sample the transceiver's RXD at the bus bit rate, synchronised on the edges, and
   feed the bits to `can_rx_bit()`. Start with listening only: no acknowledge, nothing sent.
2. **Acknowledge and transmit.** `can_rx_bit()` returns `CAN_RX_ACK` two bits before the acknowledge slot.
   Transmission needs arbitration: stop sending the moment the bus shows a dominant bit where a recessive one was
   sent.
3. **Diagnostic requests** over CAN: the functional request to all emission-related units and their replies, single
   and multi-frame, on 11-bit and on 29-bit identifiers, at 500 and 250 kbit/s.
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
