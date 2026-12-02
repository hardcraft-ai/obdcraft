// SPDX-License-Identifier: Apache-2.0
#include "isotp.h"

#include <string.h>

enum { SINGLE = 0, FIRST = 1, CONSECUTIVE = 2, FLOW = 3 };

isotp_event_t isotp_rx(isotp_rx_t *rx, const uint8_t *d, unsigned n) {
    if (n < 1) return ISOTP_NONE;
    unsigned type = d[0] >> 4, low = d[0] & 15;
    switch (type) {
    case SINGLE:
        if (low == 0 || low > 7 || low > n - 1) return ISOTP_NONE;
        rx->busy = false;
        rx->len = rx->got = (uint16_t)low;
        memcpy(rx->data, d + 1, low);
        return ISOTP_DONE;
    case FIRST: {
        if (n < 8) return ISOTP_NONE;
        unsigned len = low << 8 | d[1];
        rx->busy = false;
        if (len < 8 || len > ISOTP_MAX) return ISOTP_ERROR;
        rx->len = (uint16_t)len;
        rx->got = 6;
        rx->next = 1;
        rx->busy = true;
        memcpy(rx->data, d + 2, 6);
        return ISOTP_FLOW;
    }
    case CONSECUTIVE: {
        if (!rx->busy) return ISOTP_NONE;
        if (low != rx->next) { rx->busy = false; return ISOTP_ERROR; }
        unsigned take = rx->len - rx->got;
        if (take > 7) take = 7;
        if (take > n - 1) { rx->busy = false; return ISOTP_ERROR; }
        memcpy(rx->data + rx->got, d + 1, take);
        rx->got = (uint16_t)(rx->got + take);
        rx->next = (rx->next + 1) & 15;
        if (rx->got < rx->len) return ISOTP_NONE;
        rx->busy = false;
        return ISOTP_DONE;
    }
    default:
        return ISOTP_NONE;
    }
}

void isotp_flow_control(uint8_t out[8]) {
    memset(out, ISOTP_PAD, 8);
    out[0] = FLOW << 4;         // continue
    out[1] = 0;                 // no limit on the number of frames
    out[2] = 0;                 // no pause between them
}

bool isotp_tx_start(isotp_tx_t *tx, const uint8_t *msg, unsigned len, uint8_t out[8]) {
    memset(tx, 0, sizeof *tx);
    if (len == 0 || len > ISOTP_MAX) return false;
    memset(out, ISOTP_PAD, 8);
    tx->data = msg;
    tx->len = (uint16_t)len;
    if (len <= 7) {
        out[0] = (uint8_t)len;
        memcpy(out + 1, msg, len);
        tx->sent = (uint16_t)len;
        return true;
    }
    out[0] = (uint8_t)(FIRST << 4 | len >> 8);
    out[1] = (uint8_t)len;
    memcpy(out + 2, msg, 6);
    tx->sent = 6;
    tx->next = 1;
    tx->waiting = true;
    tx->active = true;
    return true;
}

isotp_event_t isotp_tx_flow(isotp_tx_t *tx, const uint8_t *d, unsigned n) {
    if (!tx->active || !tx->waiting || n < 3 || d[0] >> 4 != FLOW) return ISOTP_NONE;
    switch (d[0] & 15) {
    case 0:                     // continue
        tx->block = d[1];
        tx->gap = d[2];
        tx->waiting = false;
        return ISOTP_NONE;
    case 1:                     // wait for another flow control
        return ISOTP_NONE;
    default:                    // the receiver cannot take the message
        tx->active = false;
        return ISOTP_ERROR;
    }
}

bool isotp_tx_next(isotp_tx_t *tx, uint8_t out[8], unsigned *gap_us) {
    if (!tx->active || tx->waiting) return false;
    unsigned take = tx->len - tx->sent;
    if (take > 7) take = 7;
    memset(out, ISOTP_PAD, 8);
    out[0] = (uint8_t)(CONSECUTIVE << 4 | tx->next);
    memcpy(out + 1, tx->data + tx->sent, take);
    tx->sent = (uint16_t)(tx->sent + take);
    tx->next = (tx->next + 1) & 15;
    if (tx->sent == tx->len) tx->active = false;
    else if (tx->block && --tx->block == 0) tx->waiting = true;
    // 0..127 are milliseconds, 0xF1..0xF9 are 100..900 microseconds, anything else is read as the longest pause
    *gap_us = tx->gap <= 127 ? tx->gap * 1000u : tx->gap >= 0xf1 && tx->gap <= 0xf9 ? (tx->gap - 0xf0u) * 100u : 127000u;
    return true;
}
