// SPDX-License-Identifier: Apache-2.0
// Diagnostic requests over CAN the way the legislated diagnostics addresses them (ISO 15765-4): one request,
// replies from every control unit that has something to say, each possibly in several frames. No hardware in here.
// Read only: obd_start() refuses every service that is not on the list of reading ones.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "frame.h"
#include "isotp.h"

#define OBD_UNITS 8             // control units whose replies to one request are followed at once

typedef struct {
    uint32_t id;                // CAN identifier the reply comes from
    isotp_rx_t rx;              // the reply is rx.data[0..rx.len) once done
    bool used, done;
} obd_reply_t;

typedef struct {
    bool extended;              // 29-bit identifiers
    uint32_t target;            // identifier of the request; 0 while idle
    bool functional;            // sent to all units at once
    obd_reply_t reply[OBD_UNITS];
} obd_session_t;

typedef enum {
    OBD_IGNORED,                // not a reply to this request
    OBD_PROGRESS,               // part of a reply
    OBD_SEND,                   // *out has to be sent now (a flow control frame); the reply continues
    OBD_REPLY,                  // *reply is complete
} obd_event_t;

// Why a request may not be sent, or NULL if it may. Only services that read are let through.
const char *obd_refuse(const uint8_t *req, unsigned n);

// Starts a request of up to seven bytes and writes its frame to *out. target = 0 addresses all units (the
// functional address); otherwise it is the CAN identifier of one unit's request address. Returns NULL, or the
// reason the request was refused.
const char *obd_start(obd_session_t *s, bool extended, uint32_t target, const uint8_t *req, unsigned n, can_frame_t *out);

// A frame received while a request is open.
obd_event_t obd_frame(obd_session_t *s, const can_frame_t *f, can_frame_t *out, const obd_reply_t **reply);

// The functional request address and the address a unit's replies come from, for 11- and 29-bit identifiers
uint32_t obd_functional_id(bool extended);
// Identifier of a reply to a request sent to `request_id`, and the reverse (where the flow control goes)
uint32_t obd_reply_id(bool extended, uint32_t request_id);
uint32_t obd_request_id(bool extended, uint32_t reply_id);
