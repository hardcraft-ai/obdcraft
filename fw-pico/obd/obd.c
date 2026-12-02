// SPDX-License-Identifier: Apache-2.0
#include "obd.h"

#include <string.h>

#define TESTER 0xf1u            // the tester's address in 29-bit identifiers

uint32_t obd_functional_id(bool extended) { return extended ? 0x18db33f1u : 0x7dfu; }

// 11 bits: a unit answers eight above the address it is asked at. 29 bits: target and source bytes change places.
uint32_t obd_reply_id(bool extended, uint32_t request_id) {
    if (!extended) return request_id + 8;
    return (request_id & 0x1fff0000u) | (request_id & 0xff) << 8 | ((request_id >> 8) & 0xff);
}
uint32_t obd_request_id(bool extended, uint32_t reply_id) {
    if (!extended) return reply_id - 8;
    return (reply_id & 0x1fff0000u) | (reply_id & 0xff) << 8 | ((reply_id >> 8) & 0xff);
}

// Is this frame a reply to the open request?
static bool is_reply(const obd_session_t *s, const can_frame_t *f) {
    if (f->extended != s->extended || f->remote) return false;
    if (!s->functional) return f->id == obd_reply_id(s->extended, s->target);
    if (s->extended) return (f->id & 0x1fffff00u) == (0x18da0000u | TESTER << 8);    // physical reply to the tester
    return f->id >= 0x7e8 && f->id <= 0x7ef;
}

// Services that only read. Everything else is refused: clearing, coding, programming, actuator tests, security
// access, resets, and services this list does not know.
const char *obd_refuse(const uint8_t *req, unsigned n) {
    if (n < 1 || n > 7) return "a request is one to seven bytes";
    switch (req[0]) {
    case 0x01: case 0x02:       // current data, freeze frame data
    case 0x03: case 0x07: case 0x0a:    // stored, pending and permanent trouble codes
    case 0x06:                  // results of on-board monitoring tests
    case 0x09:                  // vehicle information
    case 0x19:                  // read trouble code information
    case 0x22:                  // read data by identifier
        return NULL;
    case 0x3e:                  // tester present: keeps a session open, changes nothing
        return NULL;
    case 0x04: case 0x14:
        return "clearing trouble codes is a write: not in the read-only build";
    default:
        return "service is not on the read-only list";
    }
}

const char *obd_start(obd_session_t *s, bool extended, uint32_t target, const uint8_t *req, unsigned n, can_frame_t *out) {
    const char *why = obd_refuse(req, n);
    if (why) return why;
    isotp_tx_t tx;
    memset(s, 0, sizeof *s);
    s->extended = extended;
    s->functional = target == 0;
    s->target = s->functional ? obd_functional_id(extended) : target;
    memset(out, 0, sizeof *out);
    out->id = s->target;
    out->extended = extended;
    out->dlc = 8;
    isotp_tx_start(&tx, req, n, out->data);
    return NULL;
}

obd_event_t obd_frame(obd_session_t *s, const can_frame_t *f, can_frame_t *out, const obd_reply_t **reply) {
    if (!s->target || !is_reply(s, f)) return OBD_IGNORED;
    obd_reply_t *r = NULL;
    for (int i = 0; i < OBD_UNITS && !r; i++) if (s->reply[i].used && s->reply[i].id == f->id) r = &s->reply[i];
    for (int i = 0; i < OBD_UNITS && !r; i++) if (!s->reply[i].used) { r = &s->reply[i]; r->used = true; r->id = f->id; }
    if (!r) return OBD_IGNORED;         // more units answering than there is room for
    switch (isotp_rx(&r->rx, f->data, f->dlc > 8 ? 8 : f->dlc)) {
    case ISOTP_FLOW:
        memset(out, 0, sizeof *out);
        out->id = obd_request_id(s->extended, f->id);       // to that unit alone
        out->extended = s->extended;
        out->dlc = 8;
        isotp_flow_control(out->data);
        return OBD_SEND;
    case ISOTP_DONE:
        r->done = true;
        *reply = r;
        return OBD_REPLY;
    default:
        return OBD_PROGRESS;
    }
}
