// SPDX-License-Identifier: Apache-2.0
// A pretend engine control unit, for developing without a car: it answers a few legislated requests with made-up
// values, in one frame or several. No hardware in here. Put it on one prototype and ask it from another.
#pragma once
#include "frame.h"
#include "isotp.h"

typedef struct {
    bool extended;              // answer on 29-bit identifiers instead of 11-bit ones
    isotp_tx_t tx;
    uint8_t reply[32];
    uint32_t requests;          // counted, and used to make the values move
} sim_t;

// A received frame. True if *out is to be sent in answer.
bool sim_frame(sim_t *s, const can_frame_t *f, can_frame_t *out);
// The next frame of a long answer, if one is due. *gap_us is the pause to keep before asking again.
bool sim_next(sim_t *s, can_frame_t *out, unsigned *gap_us);
