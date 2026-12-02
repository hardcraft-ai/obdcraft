// SPDX-License-Identifier: Apache-2.0
// A CAN node on the Pico's PIO: can.pio does the bit timing, frame.c the frames, and this file joins them on the
// second processor core, which does nothing else.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "frame.h"

typedef enum {
    CANBUS_LISTEN,          // receive only: never drives the bus, not even to acknowledge
    CANBUS_NORMAL,          // acknowledges what it receives and may transmit
    CANBUS_SELFTEST,        // one pin wired to itself: acknowledges its own frames, for tests without a bus
} canbus_mode_t;

typedef enum { CANBUS_OK, CANBUS_NO_ACK, CANBUS_LOST, CANBUS_BUS_ERROR, CANBUS_BUSY, CANBUS_TIMEOUT, CANBUS_LISTEN_ONLY } canbus_result_t;

typedef struct {
    uint32_t frames, errors, stuff, form, crc, sent, lost, no_ack, overruns;
    uint32_t dropped;                   // frames received faster than the application took them
    uint32_t lost_state, lost_bit;      // where in the frame the transmitter last gave up: decoder state, bits since the start of frame
    uint32_t peak;                      // most bits ever found waiting in the receive FIFO, of 8: how close the loop came to losing one
} canbus_stats_t;

// Starts (or restarts) the node. In CANBUS_SELFTEST the receiver reads the transmit pin and rx_pin is ignored.
// tick_pin is an output that pulses at every sample point: the receiver times the acknowledge with it, and a scope can
// trigger on it.
void canbus_start(unsigned rx_pin, unsigned tx_pin, unsigned tick_pin, unsigned bitrate, canbus_mode_t mode);
// Next received frame, if there is one.
bool canbus_receive(can_frame_t *f);
// Sends one frame and waits for the outcome: acknowledged, not acknowledged, or the bus did not allow it.
canbus_result_t canbus_send(const can_frame_t *f, unsigned timeout_ms);
// The two halves of canbus_send, for callers that have something to do while the frame is on the bus
canbus_result_t canbus_send_start(const can_frame_t *f);
canbus_result_t canbus_send_wait(unsigned timeout_ms);
void canbus_stats(canbus_stats_t *s);
const char *canbus_result_name(canbus_result_t r);
