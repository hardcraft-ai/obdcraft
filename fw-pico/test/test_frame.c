// SPDX-License-Identifier: Apache-2.0
// Host test of can/frame.c.  cc -Wall -o test_frame test/test_frame.c can/frame.c && ./test_frame | python3 test/oracle.py
// Prints every test frame and its bit sequence for the independent encoder in oracle.py, after checking here that
// each frame survives encode and decode, and that no single flipped bit turns it into a different valid frame.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../can/frame.h"

static uint32_t seed = 12345;
static uint32_t rnd(void) { seed = seed * 1664525u + 1013904223u; return seed >> 8; }

static bool same(const can_frame_t *a, const can_frame_t *b) {
    unsigned n = a->remote ? 0 : a->dlc > 8 ? 8 : a->dlc;
    return a->id == b->id && a->extended == b->extended && a->remote == b->remote && a->dlc == b->dlc && memcmp(a->data, b->data, n) == 0;
}

// Feeds a bit sequence after an idle bus. Returns how many frames came out; the last one is left in rx.
static int feed(can_rx_t *rx, const uint8_t *bits, int n, int *acks, int *errors) {
    int frames = 0;
    can_rx_init(rx);
    for (int i = 0; i < 12; i++) can_rx_bit(rx, 1);
    for (int i = 0; i < n + 12; i++) {
        can_rx_event_t e = can_rx_bit(rx, i < n ? bits[i] : 1);
        frames += e == CAN_RX_FRAME;
        *acks += e == CAN_RX_ACK;
        *errors += e == CAN_RX_ERROR;
    }
    return frames;
}

int main(void) {
    int failed = 0, longest = 0, flips = 0, slipped = 0;
    for (int n = 0; n < 20000; n++) {
        can_frame_t f = { .extended = rnd() & 1, .remote = (rnd() & 15) == 0, .dlc = (uint8_t)(rnd() % 9) };
        f.id = rnd() ^ rnd() << 12;
        f.id &= f.extended ? 0x1fffffff : 0x7ff;
        // Many runs of equal bits, to exercise the stuffing
        for (int i = 0; i < 8; i++) f.data[i] = (rnd() & 3) == 0 ? (uint8_t)rnd() : (rnd() & 1 ? 0x00 : 0xff);
        if (n < 4) { f.id = n & 1 ? (f.extended ? 0x1fffffff : 0x7ff) : 0; memset(f.data, n & 2 ? 0xff : 0, 8); f.dlc = 8; f.remote = false; }

        uint8_t bits[CAN_BITS_MAX + 8];
        int len = can_encode(&f, bits), acks = 0, errors = 0;
        if (len > longest) longest = len;
        can_rx_t rx;
        if (feed(&rx, bits, len, &acks, &errors) != 1 || !same(&rx.frame, &f) || acks != 1 || errors) {
            fprintf(stderr, "FAIL round trip, frame %d\n", n);
            failed++;
        }
        // Runs of six equal bits must not occur before the CRC delimiter
        int run = 1;
        for (int i = 1; i < len - 10; i++) { run = bits[i] == bits[i - 1] ? run + 1 : 1; if (run > 5) { fprintf(stderr, "FAIL stuffing, frame %d\n", n); failed++; break; } }

        // One flipped bit anywhere. A flip in the acknowledge slot or in the last end-of-frame bit leaves the same
        // frame, which is right. A flip that changes the frame's length (length code, identifier extension, a stuff
        // bit) makes the receiver read other bits as the CRC, and the 15-bit CRC lets about one such frame in 32768
        // through: that is CAN itself, not this decoder. A flip that keeps the length must always be caught.
        if (n < 2000) {
            for (int i = 0; i < len; i++) {
                bits[i] ^= 1;
                int a = 0, e = 0;
                flips++;
                if (feed(&rx, bits, len, &a, &e) && !same(&rx.frame, &f)) {
                    bool moved = rx.frame.dlc != f.dlc || rx.frame.extended != f.extended || rx.frame.remote != f.remote;
                    uint8_t again[CAN_BITS_MAX + 8];
                    moved = moved || can_encode(&rx.frame, again) != len;
                    slipped++;
                    if (!moved) { fprintf(stderr, "FAIL flipped bit %d accepted with the same layout, frame %d\n", i, n); failed++; }
                }
                bits[i] ^= 1;
            }
        }
        printf("%d %x %d %d", f.extended, f.id, f.remote, f.dlc);
        for (int i = 0; i < 8; i++) printf(" %02x", f.data[i]);
        printf(" ");
        for (int i = 0; i < len; i++) putchar('0' + bits[i]);
        putchar('\n');
    }
    if (slipped > flips / 2000) { fprintf(stderr, "FAIL %d of %d flipped frames accepted\n", slipped, flips); failed++; }
    fprintf(stderr, "%s: 20000 frames, longest %d bits; %d single-bit flips, %d slipped through after a change of length\n",
            failed ? "FAILED" : "ok", longest, flips, slipped);
    return failed != 0;
}
