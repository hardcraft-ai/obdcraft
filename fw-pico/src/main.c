// SPDX-License-Identifier: Apache-2.0
// ObdCraft on a Raspberry Pi Pico: a reader for a car's diagnostic connector behind the Hardcraft line protocol
// (USB serial, and on a board with a radio a TCP socket and Bluetooth LE; craftcore brings those). Read only.
//
//   ++can [BITRATE] [listen|normal|selftest]   start the CAN node (receive GP3, transmit GP2); default 500000, listen
//   ++ids [11|29]                              identifier length of the diagnostic requests
//   ++obd [@ID] BYTE ...                       one request, hex: to all control units, or to the one at request
//                                              identifier ID. Each reply is a line "7E8 41 0C 1A F8"; the last line
//                                              is "ok N" (N replies) or "error: ...". Only services that read.
//   ++frames [0|1]                             print every received frame as it arrives: "7E8 03 41 0C 1A F8"
//   ++sim [0|1]                                answer requests as a pretend control unit (for a second prototype)
//   ++stat                                     counters
//   ++selftest [N] [BITRATE]                   N random frames out of the transmit pin and back in, nothing connected
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "can.pio.h"
#include "canbus.h"
#include "craft.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "hardware/watchdog.h"
#include "obd.h"
#include "pico/stdlib.h"
#include "sim.h"

#define PIN_TX 2
#define PIN_RX 3
#define PIN_TICK 6          // pulses at every sample point (scope trigger)

static bool running, extended_ids, sim_on;
static craft_link_t frames_to;      // who asked to see every frame
static sim_t sim;
static obd_session_t session;

static void replyf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void replyf(const char *fmt, ...) {
    char b[240];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    craft_reply(b);
}

static int frame_text(char *b, size_t size, const can_frame_t *f) {
    int n = snprintf(b, size, f->extended ? "%08lX" : "%03lX", (unsigned long)f->id);
    if (f->remote) n += snprintf(b + n, size - (size_t)n, " R%u", f->dlc);
    else for (unsigned i = 0; i < (f->dlc > 8 ? 8 : f->dlc); i++) n += snprintf(b + n, size - (size_t)n, " %02X", f->data[i]);
    return n + snprintf(b + n, size - (size_t)n, "\n");
}

// The pretend control unit's turn with a received frame, and any frames it owes after a flow control
static void sim_turn(const can_frame_t *f) {
    can_frame_t out;
    unsigned gap;
    if (f && sim_frame(&sim, f, &out)) canbus_send(&out, 50);
    while (sim_next(&sim, &out, &gap)) {
        if (gap) sleep_us(gap);
        if (canbus_send(&out, 50) != CANBUS_OK) break;
    }
}

// Every received frame passes here, whoever is waiting for it
static void seen(const can_frame_t *f) {
    if (frames_to) {
        char b[48];
        frame_text(b, sizeof b, f);
        craft_send(frames_to, b);
    }
    if (sim_on) sim_turn(f);
}

static void obd(const char *a) {
    uint8_t req[8];
    unsigned n = 0;
    uint32_t target = 0;
    if (!running) { craft_reply("error: start the bus first: ++can 500000 normal\n"); return; }
    while (a && *a) {
        char *end;
        if (*a == '@') target = (uint32_t)strtoul(a + 1, &end, 16);
        else { unsigned long v = strtoul(a, &end, 16); if (n < sizeof req) req[n] = (uint8_t)v; n++; }
        if (end == a || (*a == '@' && end == a + 1)) { craft_reply("error: ++obd [@ID] BYTE ... in hex\n"); return; }
        a = end;
        while (*a == ' ') a++;
    }
    can_frame_t f, out;
    const char *why = n ? obd_start(&session, extended_ids, target, req, n, &f) : "++obd [@ID] BYTE ... in hex";
    if (why) { replyf("error: %s\n", why); return; }
    canbus_result_t r = canbus_send(&f, 200);
    if (r != CANBUS_OK) { replyf("error: request not sent: %s\n", canbus_result_name(r)); session.target = 0; return; }

    // A unit answers within 50 ms; a long reply takes more. Wait until the bus has been quiet for a while after the
    // last frame of the exchange, at most a second. A request to one unit ends with its reply.
    unsigned replies = 0;
    absolute_time_t quiet = make_timeout_time_ms(150), limit = make_timeout_time_ms(1000);
    while (!time_reached(quiet) && !time_reached(limit)) {
        can_frame_t in;
        const obd_reply_t *reply = NULL;
        watchdog_update();
        if (!canbus_receive(&in)) { if (sim_on) sim_turn(NULL); continue; }
        seen(&in);
        switch (obd_frame(&session, &in, &out, &reply)) {
        case OBD_SEND:
            canbus_send(&out, 50);
            quiet = make_timeout_time_ms(150);
            break;
        case OBD_PROGRESS:
            quiet = make_timeout_time_ms(150);
            break;
        case OBD_REPLY: {
            char b[3 * ISOTP_MAX / 4];
            int len = snprintf(b, sizeof b, extended_ids ? "%08lX" : "%03lX", (unsigned long)reply->id);
            for (unsigned i = 0; i < reply->rx.len && (size_t)len < sizeof b - 4; i++) len += snprintf(b + len, sizeof b - (size_t)len, " %02X", reply->rx.data[i]);
            snprintf(b + len, sizeof b - (size_t)len, "\n");
            craft_reply(b);
            replies++;
            // "response pending" (7F xx 78) promises a real reply later: keep waiting for it
            bool pending = reply->rx.len == 3 && reply->rx.data[0] == 0x7f && reply->rx.data[2] == 0x78;
            if (pending) { replies--; quiet = make_timeout_time_ms(1000); limit = make_timeout_time_ms(5000); }
            else if (target) quiet = get_absolute_time();
            else quiet = make_timeout_time_ms(60);
            break;
        }
        default:
            break;
        }
    }
    session.target = 0;
    if (replies) replyf("ok %u\n", replies); else craft_reply("error: no reply\n");
}

static void selftest(unsigned count, unsigned bitrate) {
    uint32_t seed = 1;
    unsigned failed = 0;
    canbus_start(PIN_TX, PIN_TX, PIN_TICK, bitrate, CANBUS_SELFTEST);
    running = true;
    sleep_ms(5);
    absolute_time_t t0 = get_absolute_time();
    for (unsigned n = 0; n < count; n++) {
        can_frame_t f = { 0 }, back;
        seed = seed * 1664525u + 1013904223u;
        f.extended = seed >> 31;
        f.id = (seed >> 2) & (f.extended ? 0x1fffffff : 0x7ff);
        f.dlc = (uint8_t)((seed >> 8) % 9);
        for (int i = 0; i < 8; i++) { seed = seed * 1664525u + 1013904223u; f.data[i] = (uint8_t)(seed >> 24); }
        watchdog_update();
        canbus_result_t r = canbus_send(&f, 100);
        bool got = false;
        for (int i = 0; i < 200 && !(got = canbus_receive(&back)); i++) sleep_us(50);
        if (r != CANBUS_OK || !got || back.id != f.id || back.extended != f.extended || back.dlc != f.dlc || memcmp(back.data, f.data, f.dlc)) {
            if (failed++ < 5) replyf("frame %u: %s%s\n", n, canbus_result_name(r), got ? "" : ", nothing received");
        }
    }
    canbus_stats_t s;
    canbus_stats(&s);
    replyf("selftest %s: %u frames at %u bit/s, %u failed, %lu ms; received %lu, errors %lu (stuff %lu form %lu crc %lu), lost %lu, no ack %lu, receive queue peak %lu of 8, full %lu times\n",
           failed ? "FAILED" : "ok", count, bitrate, failed, (unsigned long)(absolute_time_diff_us(t0, get_absolute_time()) / 1000), (unsigned long)s.frames,
           (unsigned long)s.errors, (unsigned long)s.stuff, (unsigned long)s.form, (unsigned long)s.crc, (unsigned long)s.lost, (unsigned long)s.no_ack, (unsigned long)s.peak, (unsigned long)s.overruns);
}

static bool command(const char *line) {
    const char *a;
    if (craft_is_cmd(line, "can", &a)) {
        char mode[12] = "listen";
        unsigned bitrate = 500000;
        if (a) sscanf(a, "%u %11s", &bitrate, mode);
        canbus_mode_t m = !strcmp(mode, "normal") ? CANBUS_NORMAL : !strcmp(mode, "selftest") ? CANBUS_SELFTEST : CANBUS_LISTEN;
        if (bitrate < 10000 || bitrate > 1000000) { craft_reply("error: bit rate 10000 to 1000000\n"); return true; }
        canbus_start(PIN_RX, PIN_TX, PIN_TICK, bitrate, m);
        running = true;
        replyf("ok %u bit/s, %s\n", bitrate, m == CANBUS_NORMAL ? "normal" : m == CANBUS_SELFTEST ? "self test on the transmit pin" : "listen only");
    } else if (craft_is_cmd(line, "ids", &a)) {
        if (a) extended_ids = atoi(a) == 29;
        craft_reply_int(extended_ids ? 29 : 11);
    } else if (craft_is_cmd(line, "obd", &a)) {
        obd(a);
    } else if (craft_is_cmd(line, "frames", &a)) {
        if (a) frames_to = atoi(a) ? craft_link() : NULL;
        craft_reply_int(frames_to != NULL);
    } else if (craft_is_cmd(line, "sim", &a)) {
        if (a) { sim_on = atoi(a) != 0; memset(&sim, 0, sizeof sim); sim.extended = extended_ids; }
        craft_reply_int(sim_on);
    } else if (craft_is_cmd(line, "stat", &a)) {
        canbus_stats_t s;
        canbus_stats(&s);
        replyf("frames %lu, sent %lu, errors %lu (stuff %lu form %lu crc %lu), lost %lu, no ack %lu, receive queue peak %lu of 8, full %lu times\n", (unsigned long)s.frames,
               (unsigned long)s.sent, (unsigned long)s.errors, (unsigned long)s.stuff, (unsigned long)s.form, (unsigned long)s.crc,
               (unsigned long)s.lost, (unsigned long)s.no_ack, (unsigned long)s.peak, (unsigned long)s.overruns);
    } else if (craft_is_cmd(line, "selftest", &a)) {
        unsigned n = 1000, bitrate = 500000;
        if (a) sscanf(a, "%u %u", &n, &bitrate);
        selftest(n, bitrate);
    } else {
        return false;
    }
    return true;
}

static void line(const char *data, size_t len) {
    craft_reply("error: commands start with ++, see ++help\n");
}

int main(void) {
    static const craft_device_t device = {
        .name = "obdcraft", .title = "ObdCraft", .what = "ObdCraft diagnostic reader",
        .command = command, .line = line,
        .help = "++can [bitrate] [listen|normal|selftest]  ++ids [11|29]  ++obd [@id] byte ... (hex, reading services only)\n"
                "++frames [0|1]  ++sim [0|1] (pretend control unit)  ++stat  ++selftest [n] [bitrate]\n",
    };
    craft_init(&device);
    for (;;) {
        can_frame_t f;
        craft_poll();
        while (running && canbus_receive(&f)) seen(&f);
        if (sim_on) sim_turn(NULL);
    }
}
