// SPDX-License-Identifier: Apache-2.0
// Host test of obd/: cc -Wall -Ican -Iobd -o /tmp/test_obd test/test_obd.c obd/*.c can/frame.c && /tmp/test_obd
// A tester session and the pretend control unit pass frames to each other directly, on 11- and 29-bit identifiers.
#include <stdio.h>
#include <string.h>

#include "obd.h"
#include "sim.h"

static int failed;
#define CHECK(what, ok) do { if (!(ok)) { printf("FAIL  %s\n", what); failed++; } } while (0)

// One request against the simulator. Returns the length of the first reply and copies it; -1 = refused, 0 = silence.
static int ask(bool extended, uint32_t target, const uint8_t *req, unsigned n, uint8_t *reply, int *frames) {
    static obd_session_t s;
    static sim_t sim;
    can_frame_t f, back, fc;
    const obd_reply_t *r = NULL;
    sim.extended = extended;
    if (obd_start(&s, extended, target, req, n, &f)) return -1;
    *frames = 1;
    bool more = sim_frame(&sim, &f, &back);
    for (int guard = 0; more && guard < 200; guard++) {
        (*frames)++;
        switch (obd_frame(&s, &back, &fc, &r)) {
        case OBD_SEND:
            (*frames)++;
            sim_frame(&sim, &fc, &f);       // the flow control; the unit answers it with consecutive frames
            break;
        case OBD_REPLY:
            memcpy(reply, r->rx.data, r->rx.len);
            return r->rx.len;
        default:
            break;
        }
        unsigned gap;
        more = sim_next(&sim, &back, &gap);
    }
    return 0;
}

int main(void) {
    uint8_t reply[ISOTP_MAX];
    int frames, n;
    for (int ext = 0; ext < 2; ext++) {
        n = ask(ext, 0, (uint8_t[]){ 0x01, 0x00 }, 2, reply, &frames);
        CHECK("supported identifiers", n == 6 && reply[0] == 0x41 && reply[1] == 0x00 && reply[2] == 0x18);
        n = ask(ext, 0, (uint8_t[]){ 0x01, 0x0c }, 2, reply, &frames);
        CHECK("engine speed in one frame", n == 4 && reply[0] == 0x41 && reply[1] == 0x0c && frames == 2);
        n = ask(ext, 0, (uint8_t[]){ 0x09, 0x02 }, 2, reply, &frames);
        CHECK("identification number in several frames", n == 20 && reply[0] == 0x49 && memcmp(reply + 3, "HARDCRAFT0SIM0001", 17) == 0);
        CHECK("  first frame, flow control, two consecutive frames", frames == 5);
        n = ask(ext, 0, (uint8_t[]){ 0x03 }, 1, reply, &frames);
        CHECK("stored trouble codes", n == 6 && reply[0] == 0x43 && reply[1] == 2);
        n = ask(ext, 0, (uint8_t[]){ 0x01, 0x99 }, 2, reply, &frames);
        CHECK("silence for an unknown identifier asked of everyone", n == 0);
        n = ask(ext, ext ? 0x18da10f1 : 0x7e0, (uint8_t[]){ 0x01, 0x99 }, 2, reply, &frames);
        CHECK("negative response when asked directly", n == 3 && reply[0] == 0x7f && reply[1] == 0x01);
        n = ask(ext, ext ? 0x18da10f1 : 0x7e0, (uint8_t[]){ 0x09, 0x02 }, 2, reply, &frames);
        CHECK("several frames when asked directly", n == 20);
    }

    // Read only
    CHECK("clear trouble codes refused", obd_refuse((uint8_t[]){ 0x04 }, 1) != NULL);
    CHECK("clear diagnostic information refused", obd_refuse((uint8_t[]){ 0x14, 0xff, 0xff, 0xff }, 4) != NULL);
    CHECK("write data by identifier refused", obd_refuse((uint8_t[]){ 0x2e, 0xf1, 0x90, 0x00 }, 4) != NULL);
    CHECK("routine control refused", obd_refuse((uint8_t[]){ 0x31, 0x01, 0x02, 0x03 }, 4) != NULL);
    CHECK("security access refused", obd_refuse((uint8_t[]){ 0x27, 0x01 }, 2) != NULL);
    CHECK("control unit reset refused", obd_refuse((uint8_t[]){ 0x11, 0x01 }, 2) != NULL);
    CHECK("session control refused", obd_refuse((uint8_t[]){ 0x10, 0x03 }, 2) != NULL);
    CHECK("input output control refused", obd_refuse((uint8_t[]){ 0x2f, 0x00, 0x01, 0x03 }, 4) != NULL);
    CHECK("read data by identifier allowed", obd_refuse((uint8_t[]){ 0x22, 0xf1, 0x90 }, 3) == NULL);
    int allowed = 0;
    for (int sid = 0; sid < 256; sid++) allowed += obd_refuse((uint8_t[]){ (uint8_t)sid, 0 }, 2) == NULL;
    CHECK("ten services on the list, no more", allowed == 10);
    n = ask(false, 0, (uint8_t[]){ 0x04 }, 1, reply, &frames);
    CHECK("a refused request never becomes a frame", n == -1);

    // The transport layer by itself: every length, sequence numbers wrapping, block size and a lost frame
    static uint8_t msg[ISOTP_MAX], d[8];
    for (unsigned i = 0; i < sizeof msg; i++) msg[i] = (uint8_t)(i * 7 + 3);
    for (unsigned len = 1; len <= ISOTP_MAX; len++) {
        static isotp_tx_t tx;
        static isotp_rx_t rx;
        unsigned gap;
        memset(&rx, 0, sizeof rx);
        isotp_tx_start(&tx, msg, len, d);
        isotp_event_t e = isotp_rx(&rx, d, 8);
        if (e == ISOTP_FLOW) {
            uint8_t fc[8] = { 0x30, (uint8_t)(len % 5), 0xf2 };     // block sizes 0 to 4, pause 200 us
            isotp_tx_flow(&tx, fc, 8);
            for (int guard = 0; guard < 200 && e != ISOTP_DONE; guard++) {
                if (isotp_tx_next(&tx, d, &gap)) { e = isotp_rx(&rx, d, 8); if (gap != 200) e = ISOTP_ERROR; }
                else isotp_tx_flow(&tx, fc, 8);
                if (e == ISOTP_ERROR) break;
            }
        }
        if (e != ISOTP_DONE || rx.len != len || memcmp(rx.data, msg, len)) { printf("FAIL  transport, length %u\n", len); failed++; break; }
    }
    static isotp_rx_t rx;
    static isotp_tx_t tx;
    unsigned gap;
    isotp_tx_start(&tx, msg, 40, d);
    isotp_rx(&rx, d, 8);
    isotp_tx_flow(&tx, (uint8_t[]){ 0x30, 0, 0 }, 3);
    isotp_tx_next(&tx, d, &gap);            // this one is lost
    isotp_tx_next(&tx, d, &gap);
    CHECK("a lost consecutive frame drops the message", isotp_rx(&rx, d, 8) == ISOTP_ERROR);
    isotp_tx_start(&tx, msg, 40, d);
    CHECK("the receiver's refusal stops the sender", isotp_tx_flow(&tx, (uint8_t[]){ 0x32, 0, 0 }, 3) == ISOTP_ERROR && !isotp_tx_next(&tx, d, &gap));

    printf(failed ? "FAILED: %d\n" : "ok: requests on 11- and 29-bit identifiers, read-only list, transport of every length up to %d bytes\n", failed ? failed : ISOTP_MAX);
    return failed != 0;
}
