// SPDX-License-Identifier: Apache-2.0
#include "sim.h"

#include <string.h>

#include "obd.h"

#define UNIT_11 0x7e0u          // this unit's request address with 11-bit identifiers
#define UNIT_29 0x18da10f1u     // and with 29-bit ones (unit 0x10, tester 0xF1)

static const char VIN[] = "HARDCRAFT0SIM0001";      // 17 characters, not a real vehicle

static void frame_to_tester(const sim_t *s, can_frame_t *out) {
    memset(out, 0, sizeof *out);
    out->extended = s->extended;
    out->id = obd_reply_id(s->extended, s->extended ? UNIT_29 : UNIT_11);
    out->dlc = 8;
}

// Builds the answer to one request. Returns its length, or 0 for no answer.
static unsigned answer(sim_t *s, const uint8_t *req, unsigned n, bool functional) {
    uint8_t *r = s->reply;
    unsigned rpm = 800 + (s->requests * 37) % 2400, speed = (s->requests * 3) % 120;
    if (n >= 2 && req[0] == 0x01) {
        r[0] = 0x41;
        r[1] = req[1];
        switch (req[1]) {
        case 0x00: r[2] = 0x18; r[3] = 0x18; r[4] = 0x00; r[5] = 0x00; return 6;    // supports 04, 05, 0C, 0D
        case 0x04: r[2] = (uint8_t)(20 + s->requests % 60); return 3;               // engine load
        case 0x05: r[2] = 40 + 88; return 3;                                        // coolant 88 degrees
        case 0x0c: r[2] = (uint8_t)(rpm * 4 >> 8); r[3] = (uint8_t)(rpm * 4); return 4;
        case 0x0d: r[2] = (uint8_t)speed; return 3;
        }
    } else if (n >= 2 && req[0] == 0x09 && req[1] == 0x02) {
        r[0] = 0x49; r[1] = 0x02; r[2] = 0x01;
        memcpy(r + 3, VIN, 17);
        return 20;
    } else if (req[0] == 0x03) {
        static const uint8_t codes[] = { 0x43, 0x02, 0x01, 0x71, 0x03, 0x00 };      // two stored codes
        memcpy(r, codes, sizeof codes);
        return sizeof codes;
    }
    if (functional) return 0;   // a unit stays silent when a request to everyone is not for it
    r[0] = 0x7f; r[1] = req[0]; r[2] = req[0] == 0x01 || req[0] == 0x09 ? 0x12 : 0x11;
    return 3;
}

bool sim_frame(sim_t *s, const can_frame_t *f, can_frame_t *out) {
    if (f->extended != s->extended || f->remote || f->dlc < 3) return false;
    bool functional = f->id == obd_functional_id(s->extended);
    if (!functional && f->id != (s->extended ? UNIT_29 : UNIT_11)) return false;
    unsigned type = f->data[0] >> 4, n = f->data[0] & 15;
    if (type == 3) {            // the tester's flow control for a long answer
        isotp_tx_flow(&s->tx, f->data, f->dlc);
        return false;
    }
    if (type != 0 || n == 0 || n > 7) return false;     // requests come in single frames
    s->requests++;
    unsigned len = answer(s, f->data + 1, n, functional);
    if (!len) return false;
    frame_to_tester(s, out);
    return isotp_tx_start(&s->tx, s->reply, len, out->data);
}

bool sim_next(sim_t *s, can_frame_t *out, unsigned *gap_us) {
    uint8_t d[8];
    if (!isotp_tx_next(&s->tx, d, gap_us)) return false;
    frame_to_tester(s, out);
    memcpy(out->data, d, 8);
    return true;
}
