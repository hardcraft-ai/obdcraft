// SPDX-License-Identifier: Apache-2.0
#include "frame.h"

#include <string.h>

static inline unsigned length(const can_frame_t *f) { return f->remote ? 0 : f->dlc > 8 ? 8 : f->dlc; }

// ---- Transmit ----

typedef struct { uint8_t *bits; int n; uint16_t crc; unsigned last, same; } tx_t;

// One bit of the stuffed part of the frame: the bit itself, and its complement after five equal bits in a row
static void put(tx_t *t, unsigned bit, bool in_crc) {
    if (in_crc) t->crc = can_crc_bit(t->crc, bit);
    t->bits[t->n++] = (uint8_t)bit;
    t->same = bit == t->last ? t->same + 1 : 1;
    t->last = bit;
    if (t->same == 5) {
        t->bits[t->n++] = (uint8_t)!bit;
        t->last = !bit;
        t->same = 1;
    }
}

static void put_field(tx_t *t, uint32_t value, int width, bool in_crc) {
    for (int i = width - 1; i >= 0; i--) put(t, (value >> i) & 1, in_crc);
}

int can_encode(const can_frame_t *f, uint8_t bits[CAN_BITS_MAX]) {
    tx_t t = { .bits = bits, .last = 1 };       // the bus was recessive before the start of frame
    put(&t, 0, true);                           // start of frame
    if (f->extended) {
        put_field(&t, (f->id >> 18) & 0x7ff, 11, true);
        put(&t, 1, true);                       // substitute remote request
        put(&t, 1, true);                       // identifier extension
        put_field(&t, f->id & 0x3ffff, 18, true);
        put(&t, f->remote, true);
        put_field(&t, 0, 2, true);              // two reserved bits
    } else {
        put_field(&t, f->id & 0x7ff, 11, true);
        put(&t, f->remote, true);
        put_field(&t, 0, 2, true);              // identifier extension (dominant) and one reserved bit
    }
    put_field(&t, f->dlc & 15, 4, true);
    for (unsigned i = 0; i < length(f); i++) put_field(&t, f->data[i], 8, true);
    put_field(&t, t.crc, 15, false);
    // Not stuffed any more: CRC delimiter, acknowledge slot, acknowledge delimiter, seven bits of end of frame
    for (int i = 0; i < 10; i++) bits[t.n++] = 1;
    return t.n;
}

// ---- Receive ----

enum { S_IDLE, S_ID, S_SRR_IDE, S_ID_EXT, S_CONTROL, S_DATA, S_CRC, S_CRC_STUFF, S_CRC_DELIM, S_ACK, S_ACK_DELIM, S_EOF, S_WAIT_IDLE };

void can_rx_init(can_rx_t *rx) {
    memset(rx, 0, sizeof *rx);
    rx->state = S_WAIT_IDLE;        // a receiver that joins a running bus must not take a data bit for a start of frame
}

CAN_HOT bool can_rx_idle(const can_rx_t *rx) { return rx->state == S_IDLE; }

CAN_HOT static can_rx_event_t fail(can_rx_t *rx, can_error_t e, unsigned bit) {
    rx->error = e;
    rx->state = S_WAIT_IDLE;
    rx->idle = bit ? 1 : 0;
    return CAN_RX_ERROR;
}

CAN_HOT static void next(can_rx_t *rx, uint8_t state, uint8_t count) {
    rx->state = state;
    rx->count = count;
    rx->shift = 0;
}

CAN_HOT can_rx_event_t can_rx_bit(can_rx_t *rx, unsigned bit) {
    bit &= 1;
    switch (rx->state) {
    case S_WAIT_IDLE:
        rx->idle = bit ? rx->idle + 1 : 0;
        if (rx->idle >= 11) rx->state = S_IDLE;
        return CAN_RX_IDLE;
    case S_IDLE:
        if (bit) return CAN_RX_IDLE;
        // field by field: no call into a library that may live in flash (the data bytes are overwritten as they come)
        rx->frame.id = 0;
        rx->frame.extended = rx->frame.remote = false;
        rx->frame.dlc = 0;
        rx->error = CAN_OK;
        rx->crc = can_crc_bit(0, 0);
        rx->last = 0;
        rx->same = 1;
        next(rx, S_ID, 11);
        return CAN_RX_BUSY;
    case S_CRC_STUFF:
        // The CRC sequence ended in five equal bits: one more stuff bit before the delimiter.
        // To be confirmed against a hardware controller; the rule is read from the standard's wording.
        if (bit == rx->last) return fail(rx, CAN_ERR_STUFF, bit);
        rx->state = S_CRC_DELIM;
        return rx->crc_ok ? CAN_RX_ACK : CAN_RX_BUSY;
    case S_CRC_DELIM:
        if (!bit) return fail(rx, CAN_ERR_FORM, bit);
        rx->state = S_ACK;
        if (!rx->crc_ok) return fail(rx, CAN_ERR_CRC, bit);
        return CAN_RX_BUSY;
    case S_ACK:
        rx->acked = !bit;
        rx->state = S_ACK_DELIM;
        return CAN_RX_BUSY;
    case S_ACK_DELIM:
        if (!bit) return fail(rx, CAN_ERR_FORM, bit);
        next(rx, S_EOF, 7);
        return CAN_RX_BUSY;
    case S_EOF:
        // The last bit of the end of frame may be dominant (another node starting early): the frame still counts
        if (!bit && rx->count > 1) return fail(rx, CAN_ERR_FORM, bit);
        if (--rx->count) return CAN_RX_BUSY;
        rx->state = bit ? S_IDLE : S_WAIT_IDLE;
        rx->idle = 0;
        return CAN_RX_FRAME;
    default:
        break;
    }

    // The stuffed part: identifier through CRC sequence
    if (rx->same == 5) {
        if (bit == rx->last) return fail(rx, CAN_ERR_STUFF, bit);
        rx->last = (uint8_t)bit;       // a stuff bit: counted for the next run, otherwise dropped
        rx->same = 1;
        return CAN_RX_BUSY;
    }
    rx->same = bit == rx->last ? rx->same + 1 : 1;
    rx->last = (uint8_t)bit;
    if (rx->state != S_CRC) rx->crc = can_crc_bit(rx->crc, bit);
    rx->shift = rx->shift << 1 | bit;
    if (--rx->count) return CAN_RX_BUSY;

    can_frame_t *f = &rx->frame;
    switch (rx->state) {
    case S_ID:
        f->id = rx->shift;
        next(rx, S_SRR_IDE, 2);
        break;
    case S_SRR_IDE:                             // base frame: remote request, identifier extension = 0
        if (rx->shift & 1) {                    // extended frame: substitute remote request, identifier extension = 1
            f->extended = true;
            next(rx, S_ID_EXT, 18);
        } else {
            f->remote = rx->shift >> 1;
            next(rx, S_CONTROL, 5);             // one reserved bit and the length code
        }
        break;
    case S_ID_EXT:
        f->id = f->id << 18 | rx->shift;
        next(rx, S_CONTROL, 7);                 // remote request, two reserved bits and the length code
        break;
    case S_CONTROL:
        if (f->extended) f->remote = (rx->shift >> 6) & 1;
        f->dlc = rx->shift & 15;
        rx->byte = 0;
        if (length(f)) next(rx, S_DATA, 8);
        else next(rx, S_CRC, 15);
        break;
    case S_DATA:
        f->data[rx->byte++] = (uint8_t)rx->shift;
        if (rx->byte < length(f)) next(rx, S_DATA, 8);
        else next(rx, S_CRC, 15);
        break;
    case S_CRC:
        rx->crc_ok = rx->shift == rx->crc;
        rx->state = rx->same == 5 ? S_CRC_STUFF : S_CRC_DELIM;
        if (rx->crc_ok && rx->state == S_CRC_DELIM) return CAN_RX_ACK;
        break;
    }
    return CAN_RX_BUSY;
}
