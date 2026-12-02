// SPDX-License-Identifier: Apache-2.0
// Messages longer than one CAN frame, as diagnostics carries them (ISO 15765-2): a message of up to seven bytes
// travels in a single frame, a longer one as a first frame, a flow control frame back from the receiver, and
// consecutive frames. No hardware in here; the caller moves the frames.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define ISOTP_MAX 512           // longest message handled, bytes
#define ISOTP_PAD 0x55          // fills the unused bytes of a frame

typedef enum {
    ISOTP_NONE,                 // nothing to do: the frame was taken, or was not for this layer
    ISOTP_FLOW,                 // a first frame arrived: answer with a flow control frame
    ISOTP_DONE,                 // a message is complete
    ISOTP_ERROR,                // out of sequence, too long, or the receiver refused: the message is dropped
} isotp_event_t;

// ---- Receiving ----
typedef struct {
    uint8_t data[ISOTP_MAX];
    uint16_t len;               // length of the message, known from its first frame
    uint16_t got;
    uint8_t next;               // sequence number expected in the next consecutive frame
    bool busy;
} isotp_rx_t;

// One received frame: its data bytes and how many there are. After ISOTP_DONE the message is rx->data[0..len).
isotp_event_t isotp_rx(isotp_rx_t *rx, const uint8_t *d, unsigned n);
// The flow control frame this side answers with: send everything, without pauses.
void isotp_flow_control(uint8_t out[8]);

// ---- Sending ----
typedef struct {
    const uint8_t *data;        // the caller keeps the message alive until it is sent
    uint16_t len, sent;
    uint8_t next;               // sequence number of the next consecutive frame
    uint8_t block;              // frames allowed before the next flow control, 0 = no limit
    uint8_t gap;                // pause the receiver asked for between frames, as it came in the flow control
    bool waiting;               // for a flow control frame
    bool active;
} isotp_tx_t;

// Starts a message and writes its first (or only) frame. False if the message is too long.
bool isotp_tx_start(isotp_tx_t *tx, const uint8_t *msg, unsigned len, uint8_t out[8]);
// A received flow control frame. ISOTP_ERROR if the receiver refused the message.
isotp_event_t isotp_tx_flow(isotp_tx_t *tx, const uint8_t *d, unsigned n);
// The next consecutive frame, if one may be sent now. *gap_us is the pause to keep before the one after it.
bool isotp_tx_next(isotp_tx_t *tx, uint8_t out[8], unsigned *gap_us);
