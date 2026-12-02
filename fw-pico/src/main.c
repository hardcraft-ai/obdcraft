// SPDX-License-Identifier: Apache-2.0
// ObdCraft on a Raspberry Pi Pico: development console over USB serial. Lines start with "++" as in BusCraft.
//   ++can BITRATE [listen|normal|selftest]   start the node on the wired pins (receive GP3, transmit GP2)
//   ++send ID [BYTE ...]               hex; an identifier of more than three digits is sent as a 29-bit one
//   ++frames 0|1                       print received frames as they arrive: "7E8 03 41 0C 1A" (identifier, data)
//   ++stat                             counters
//   ++selftest [N] [BITRATE]           N random frames through the transmit pin read back by the receiver
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "can.pio.h"
#include "canbus.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "hardware/watchdog.h"
#include "pico/stdlib.h"

#define PIN_TX 2
#define PIN_RX 3
#define PIN_TICK 6          // pulses at every sample point (scope trigger)

static bool show_frames = true;

static void print_frame(const can_frame_t *f) {
    printf(f->extended ? "%08lX" : "%03lX", (unsigned long)f->id);
    if (f->remote) printf(" R%u", f->dlc);
    else for (unsigned i = 0; i < (f->dlc > 8 ? 8 : f->dlc); i++) printf(" %02X", f->data[i]);
    printf("\n");
}

static void selftest(unsigned count, unsigned bitrate) {
    uint32_t seed = 1;
    unsigned failed = 0;
    canbus_start(PIN_TX, PIN_TX, PIN_TICK, bitrate, CANBUS_SELFTEST);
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
            if (failed++ < 5) printf("frame %u: %s%s\n", n, canbus_result_name(r), got ? "" : ", nothing received");
        }
    }
    canbus_stats_t s;
    canbus_stats(&s);
    printf("selftest %s: %u frames at %u bit/s, %u failed, %lu ms; received %lu, errors %lu (stuff %lu form %lu crc %lu), lost %lu, no ack %lu, overruns %lu\n",
           failed ? "FAILED" : "ok", count, bitrate, failed, (unsigned long)(absolute_time_diff_us(t0, get_absolute_time()) / 1000), (unsigned long)s.frames,
           (unsigned long)s.errors, (unsigned long)s.stuff, (unsigned long)s.form, (unsigned long)s.crc, (unsigned long)s.lost, (unsigned long)s.no_ack, (unsigned long)s.overruns);
}

// Debug: sends one frame in self test mode again and again until the transmitter gives up once, and prints what the
// pin did during that attempt as run lengths in sixty-fourths of a bit (level:length).
static void trace(const can_frame_t *f, unsigned bitrate) {
    static uint32_t words[420];
    static int loaded = -1;
    if (loaded < 0) loaded = (int)pio_add_program(pio1, &can_trace_program);
    pio_sm_config c = can_trace_program_get_default_config((uint)loaded);
    sm_config_set_in_pins(&c, PIN_TX);
    sm_config_set_in_shift(&c, false, true, 32);
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    sm_config_set_clkdiv(&c, (float)clock_get_hz(clk_sys) / (64.0f * (float)bitrate));
    canbus_start(PIN_TX, PIN_TX, PIN_TICK, bitrate, CANBUS_SELFTEST);
    sleep_ms(2);
    for (int attempt = 0; attempt < 200; attempt++) {
        canbus_stats_t before, after;
        canbus_stats(&before);
        watchdog_update();
        pio_sm_init(pio1, 0, (uint)loaded, &c);
        pio_sm_set_enabled(pio1, 0, true);
        canbus_send_start(f);
        for (unsigned i = 0; i < 420; i++) words[i] = pio_sm_get_blocking(pio1, 0);
        pio_sm_set_enabled(pio1, 0, false);
        canbus_send_wait(100);
        canbus_stats(&after);
        if (after.lost == before.lost) continue;
        printf("attempt %d lost (state %lu, bit %lu):", attempt, (unsigned long)after.lost_state, (unsigned long)after.lost_bit);
        unsigned level = 1, run = 0;
        for (unsigned i = 0; i < 420 * 32; i++) {
            unsigned b = (words[i / 32] >> (31 - i % 32)) & 1;
            if (b == level) { run++; continue; }
            printf(" %u:%u", level, run);
            level = b;
            run = 1;
        }
        printf(" %u:%u\n", level, run);
        return;
    }
    printf("no loss in 200 attempts\n");
}

static void command(char *line) {
    char *cmd = strtok(line, " ");
    if (!cmd) return;
    if (!strcmp(cmd, "++can")) {
        char *rate = strtok(NULL, " "), *m = strtok(NULL, " ");
        unsigned bitrate = rate ? (unsigned)strtoul(rate, NULL, 10) : 500000;
        canbus_mode_t mode = m && !strcmp(m, "normal") ? CANBUS_NORMAL : m && !strcmp(m, "selftest") ? CANBUS_SELFTEST : CANBUS_LISTEN;
        canbus_start(PIN_RX, PIN_TX, PIN_TICK, bitrate, mode);
        printf("ok %u bit/s, %s\n", bitrate, mode == CANBUS_NORMAL ? "normal" : mode == CANBUS_SELFTEST ? "self test on the transmit pin" : "listen only");
    } else if (!strcmp(cmd, "++send")) {
        char *id = strtok(NULL, " "), *b;
        if (!id) { printf("error: ++send ID [BYTE ...]\n"); return; }
        can_frame_t f = { .id = (uint32_t)strtoul(id, NULL, 16), .extended = strlen(id) > 3 };
        while (f.dlc < 8 && (b = strtok(NULL, " "))) f.data[f.dlc++] = (uint8_t)strtoul(b, NULL, 16);
        canbus_result_t r = canbus_send(&f, 500);
        printf(r == CANBUS_OK ? "ok\n" : "error: %s\n", canbus_result_name(r));
    } else if (!strcmp(cmd, "++trace")) {
        char *id = strtok(NULL, " "), *b;
        if (!id) return;
        can_frame_t f = { .id = (uint32_t)strtoul(id, NULL, 16), .extended = strlen(id) > 3 };
        while (f.dlc < 8 && (b = strtok(NULL, " "))) f.data[f.dlc++] = (uint8_t)strtoul(b, NULL, 16);
        trace(&f, 500000);
    } else if (!strcmp(cmd, "++frames")) {
        char *a = strtok(NULL, " ");
        if (a) show_frames = *a == '1';
        printf("%d\n", show_frames);
    } else if (!strcmp(cmd, "++stat")) {
        canbus_stats_t s;
        canbus_stats(&s);
        printf("frames %lu, sent %lu, errors %lu (stuff %lu form %lu crc %lu), lost %lu (last in state %lu at bit %lu), no ack %lu, overruns %lu\n", (unsigned long)s.frames,
               (unsigned long)s.sent, (unsigned long)s.errors, (unsigned long)s.stuff, (unsigned long)s.form, (unsigned long)s.crc,
               (unsigned long)s.lost, (unsigned long)s.lost_state, (unsigned long)s.lost_bit, (unsigned long)s.no_ack, (unsigned long)s.overruns);
    } else if (!strcmp(cmd, "++selftest")) {
        char *n = strtok(NULL, " "), *rate = strtok(NULL, " ");
        selftest(n ? (unsigned)strtoul(n, NULL, 10) : 1000, rate ? (unsigned)strtoul(rate, NULL, 10) : 500000);
    } else if (!strcmp(cmd, "++ver")) {
        printf("ObdCraft, fw-pico " OBDCRAFT_VERSION " (" OBDCRAFT_TARGET ")\n");
    } else {
        printf("error: ++can ++send ++frames ++stat ++selftest ++ver\n");
    }
}

int main(void) {
    static char line[128];
    size_t len = 0;
    stdio_init_all();
    // A hang must not need a hand on the button: the watchdog restarts the board, and it can be flashed again
    watchdog_enable(3000, true);
    for (;;) {
        can_frame_t f;
        watchdog_update();
        while (canbus_receive(&f)) if (show_frames) print_frame(&f);
        int c = getchar_timeout_us(200);
        if (c == PICO_ERROR_TIMEOUT) continue;
        if (c == '\r' || c == '\n') {
            line[len] = 0;
            if (len) command(line);
            len = 0;
        } else if (len < sizeof line - 1) {
            line[len++] = (char)c;
        }
    }
}
