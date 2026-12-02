// SPDX-License-Identifier: Apache-2.0
// Classical CAN frames (11- and 29-bit identifiers, up to 8 data bytes) to and from the bit sequence on the bus.
// No hardware in here: the receiver is fed one sampled bit at a time, the transmitter gets a ready-made bit sequence.
// The same code runs in the firmware and in the host tests.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// The receive path runs once per bus bit. A build for a microcontroller that executes from flash names a RAM section
// here (CAN_HOT_SECTION), so that a slow fetch never makes it miss a bit.
#ifdef CAN_HOT_SECTION
#define CAN_HOT __attribute__((section(CAN_HOT_SECTION)))
#else
#define CAN_HOT
#endif

typedef struct {
    uint32_t id;            // 11 or 29 bits
    bool extended;          // 29-bit identifier
    bool remote;            // remote request: no data, dlc is the length asked for
    uint8_t dlc;            // 0-8 data bytes (codes 9-15 mean 8, as on the bus)
    uint8_t data[8];
} can_frame_t;

// ---- Transmit ----

// Longest frame: 29-bit identifier with 8 data bytes, every fifth bit followed by a stuff bit, then the tail
#define CAN_BITS_MAX 160

// Writes the frame as bus bits (0 = dominant) into bits[], one bit per byte: start of frame through the seven
// end-of-frame bits, stuff bits included, the acknowledge slot recessive. Returns the number of bits.
int can_encode(const can_frame_t *f, uint8_t bits[CAN_BITS_MAX]);

// ---- Receive ----

typedef enum {
    CAN_RX_IDLE,            // waiting for a start of frame
    CAN_RX_BUSY,            // inside a frame
    CAN_RX_ACK,             // this bit completed a CRC sequence that is right: the next bit is the CRC delimiter and
                            // the one after it the acknowledge slot, where a receiver that is allowed to takes the
                            // bus dominant. One whole bit of warning, so that the hardware can be armed in time.
    CAN_RX_FRAME,           // this bit completed a frame: it is in can_rx_t.frame
    CAN_RX_ERROR,           // stuff, form or CRC error; can_rx_t.error says which. The receiver waits for the bus
                            // to go idle (eleven recessive bits) before it accepts a start of frame again.
} can_rx_event_t;

typedef enum { CAN_OK, CAN_ERR_STUFF, CAN_ERR_FORM, CAN_ERR_CRC } can_error_t;

typedef struct {
    can_frame_t frame;
    can_error_t error;
    bool acked;             // someone acknowledged the last complete frame (the slot was dominant)
    // decoder state
    uint8_t state, same, last, count, byte;
    uint16_t crc;
    uint32_t shift;
    uint8_t idle;           // consecutive recessive bits while waiting for the bus to go idle
    bool crc_ok;
} can_rx_t;

void can_rx_init(can_rx_t *rx);
// True between frames, when the next dominant bit would be taken for a start of frame.
bool can_rx_idle(const can_rx_t *rx);
// Feeds one sampled bus bit (0 = dominant).
can_rx_event_t can_rx_bit(can_rx_t *rx, unsigned bit);

// CRC-15 of a CAN frame, one bit at a time: crc = can_crc_bit(crc, bit), starting from 0.
static inline uint16_t can_crc_bit(uint16_t crc, unsigned bit) {
    unsigned top = ((crc >> 14) ^ bit) & 1;
    crc = (uint16_t)((crc << 1) & 0x7fff);
    return top ? crc ^ 0x4599 : crc;
}
