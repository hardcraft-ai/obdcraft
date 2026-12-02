// SPDX-License-Identifier: Apache-2.0
#include "canbus.h"

#include <string.h>

#include "can.pio.h"
#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#define PIO pio0
enum { SM_RX, SM_ACK, SM_TX };
#define IDLE_BITS 3             // recessive bits after a frame before this node starts one of its own
#define TX_TRIES 10             // attempts when another node keeps winning the bus

// Received frames from the receiving core to the other one: one writer, one reader, no lock, and no library call
// that lives in flash (a fetch from flash can take longer than several bits last)
#define RING 64
static can_frame_t ring[RING];
static volatile uint32_t ring_head, ring_tail;
static canbus_mode_t mode;
static volatile canbus_stats_t stats;
static bool core1_running, loaded;

// Transmission in progress, handed between the cores
static volatile enum { TX_NONE, TX_WAITING, TX_SENDING, TX_DONE } tx_state;
static volatile canbus_result_t tx_result;
static uint32_t tx_words[7];
static int tx_word_count;

static void __not_in_flash_func(start_tx)(void) {
    for (int i = 0; i < tx_word_count; i++) pio_sm_put(PIO, SM_TX, tx_words[i]);
}

// The receiving loop. One FIFO word is one bus bit; at 500 kbit/s there are two microseconds for each.
// In RAM, like everything it calls for every bit. The other core stops this one for the moment it erases or
// programs flash (Wi-Fi settings, a firmware update); frames on the bus during that moment are lost.
static void __not_in_flash_func(core1)(void) {
    static can_rx_t rx;
    unsigned quiet = 0, tries = 0, bits_in_frame = 0;
    bool settled = false;       // the bits that piled up while this core was starting are not counted as lag
    multicore_lockout_victim_init();
    can_rx_init(&rx);
    for (;;) {
        // Arbitration lost or a bit error while sending: drop the rest of the frame and try again after this one
        if (PIO->irq & 1u) {
            pio_sm_clear_fifos(PIO, SM_TX);
            pio_interrupt_clear(PIO, 0);
            if (tx_state == TX_SENDING) {
                stats.lost++;
                stats.lost_state = rx.state;
                stats.lost_bit = bits_in_frame;
                if (++tries < TX_TRIES) tx_state = TX_WAITING;
                else { tx_result = CANBUS_LOST; tx_state = TX_DONE; }
            }
        }
        if (pio_sm_is_rx_fifo_empty(PIO, SM_RX)) {
            settled = true;
            if (tx_state == TX_WAITING && quiet >= IDLE_BITS && can_rx_idle(&rx)) {
                tx_state = TX_SENDING;
                start_tx();
            }
            continue;
        }
        unsigned level = pio_sm_get_rx_fifo_level(PIO, SM_RX);
        if (settled && level > stats.peak) stats.peak = level;
        if (settled && level >= 8) stats.overruns++;
        unsigned bit = pio_sm_get(PIO, SM_RX) & 1;
        can_rx_event_t e = can_rx_bit(&rx, bit);
        quiet = e == CAN_RX_IDLE && can_rx_idle(&rx) ? quiet + 1 : 0;
        bits_in_frame = e == CAN_RX_IDLE ? 0 : bits_in_frame + 1;
        if (tx_state == TX_NONE) tries = 0;
        switch (e) {
        case CAN_RX_ACK:
            // A node does not acknowledge its own frame, except in the self test, where it is alone on the wire
            if (mode == CANBUS_SELFTEST || (mode == CANBUS_NORMAL && tx_state != TX_SENDING)) pio_sm_put(PIO, SM_ACK, 0);
            break;
        case CAN_RX_FRAME:
            if (tx_state == TX_SENDING) {           // the frame this node sent, read back from the bus
                if (rx.acked) stats.sent++; else stats.no_ack++;
                tx_result = rx.acked ? CANBUS_OK : CANBUS_NO_ACK;
                tx_state = TX_DONE;
                if (mode != CANBUS_SELFTEST) break;
            }
            stats.frames++;
            if (ring_head - ring_tail < RING) {
                can_frame_t *slot = &ring[ring_head % RING];
                slot->id = rx.frame.id;
                slot->extended = rx.frame.extended;
                slot->remote = rx.frame.remote;
                slot->dlc = rx.frame.dlc;
                for (int i = 0; i < 8; i++) slot->data[i] = rx.frame.data[i];
                ring_head = ring_head + 1;
            } else {
                stats.dropped++;        // the other core is not taking them
            }
            break;
        case CAN_RX_ERROR:
            stats.errors++;
            if (rx.error == CAN_ERR_STUFF) stats.stuff++;
            else if (rx.error == CAN_ERR_FORM) stats.form++;
            else stats.crc++;
            if (tx_state == TX_SENDING) {           // our own frame came back damaged
                pio_sm_clear_fifos(PIO, SM_TX);
                tx_result = CANBUS_BUS_ERROR;
                tx_state = TX_DONE;
            }
            break;
        default:
            break;
        }
    }
}

void canbus_start(unsigned rx_pin, unsigned tx_pin, unsigned tick_pin, unsigned bitrate, canbus_mode_t m) {
    static uint off_rx, off_ack, off_tx;
    if (core1_running) {
        multicore_reset_core1();
        core1_running = false;
    }
    for (int sm = 0; sm < 3; sm++) pio_sm_set_enabled(PIO, sm, false);
    if (!loaded) {
        off_rx = pio_add_program(PIO, &can_rx_program);
        off_ack = pio_add_program(PIO, &can_ack_program);
        off_tx = pio_add_program(PIO, &can_tx_program);
        loaded = true;
    }
    mode = m;
    if (m == CANBUS_SELFTEST) rx_pin = tx_pin;
    float div = (float)clock_get_hz(clk_sys) / (16.0f * (float)bitrate);

    // The transmit pin idles recessive (high). In listen mode it is left alone: an input, whatever the code does.
    pio_gpio_init(PIO, rx_pin);
    gpio_pull_up(rx_pin);
    pio_gpio_init(PIO, tick_pin);
    pio_sm_set_pins_with_mask(PIO, SM_RX, 0, 1u << tick_pin);
    pio_sm_set_pindirs_with_mask(PIO, SM_RX, 1u << tick_pin, 1u << tick_pin);
    if (m != CANBUS_LISTEN) {
        pio_gpio_init(PIO, tx_pin);
        pio_sm_set_pins_with_mask(PIO, SM_TX, 1u << tx_pin, 1u << tx_pin);
        pio_sm_set_pindirs_with_mask(PIO, SM_TX, 1u << tx_pin, 1u << tx_pin);
    }

    pio_sm_config c = can_rx_program_get_default_config(off_rx);
    sm_config_set_in_pins(&c, rx_pin);
    sm_config_set_jmp_pin(&c, rx_pin);
    sm_config_set_sideset_pins(&c, tick_pin);
    sm_config_set_in_shift(&c, false, true, 1);         // every bit is pushed as it is sampled
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_RX);
    sm_config_set_clkdiv(&c, div);
    pio_sm_init(PIO, SM_RX, off_rx + can_rx_offset_high, &c);
    pio_sm_exec(PIO, SM_RX, pio_encode_set(pio_y, 1));  // the constant the receiver shifts in for a recessive bit

    c = can_ack_program_get_default_config(off_ack);
    sm_config_set_set_pins(&c, tx_pin, 1);
    sm_config_set_in_pins(&c, tick_pin);
    sm_config_set_clkdiv(&c, div);
    pio_sm_init(PIO, SM_ACK, off_ack, &c);

    c = can_tx_program_get_default_config(off_tx);
    sm_config_set_set_pins(&c, tx_pin, 1);
    sm_config_set_jmp_pin(&c, rx_pin);
    sm_config_set_out_shift(&c, false, true, 32);       // most significant bit first, next word taken automatically
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, div);
    pio_sm_init(PIO, SM_TX, off_tx, &c);

    pio_interrupt_clear(PIO, 0);
    memset((void *)&stats, 0, sizeof stats);
    tx_state = TX_NONE;
    ring_head = ring_tail = 0;
    pio_set_sm_mask_enabled(PIO, m == CANBUS_LISTEN ? 1u << SM_RX : 7u, true);
    multicore_launch_core1(core1);
    core1_running = true;
}

bool canbus_receive(can_frame_t *f) {
    if (!loaded || ring_tail == ring_head) return false;
    *f = ring[ring_tail % RING];
    ring_tail = ring_tail + 1;
    return true;
}

canbus_result_t canbus_send_start(const can_frame_t *f) {
    if (!loaded || mode == CANBUS_LISTEN) return CANBUS_LISTEN_ONLY;
    if (tx_state != TX_NONE) return CANBUS_BUSY;
    uint8_t bits[CAN_BITS_MAX];
    // Through the CRC delimiter; the acknowledge slot and the end of frame are recessive and need no sending
    int n = can_encode(f, bits) - 9;
    memset(tx_words, 0, sizeof tx_words);
    tx_words[0] = (uint32_t)n - 1;
    for (int i = 0; i < n; i++) if (bits[i]) tx_words[1 + i / 32] |= 0x80000000u >> (i % 32);
    // The state machine ends a frame by throwing away one word: what is left of the last one, or, when the bits
    // filled their words exactly, a spare word sent along for the purpose
    tx_word_count = 1 + (n + 31) / 32 + (n % 32 == 0);
    tx_state = TX_WAITING;
    return CANBUS_OK;
}

canbus_result_t canbus_send_wait(unsigned timeout_ms) {
    if (tx_state == TX_NONE) return CANBUS_BUSY;
    absolute_time_t end = make_timeout_time_ms(timeout_ms);
    while (tx_state != TX_DONE) {
        if (time_reached(end)) {
            // Still waiting for the bus to go quiet, or stuck in a frame that never ended
            tx_state = TX_NONE;
            return CANBUS_TIMEOUT;
        }
        tight_loop_contents();
    }
    canbus_result_t r = tx_result;
    tx_state = TX_NONE;
    return r;
}

canbus_result_t canbus_send(const can_frame_t *f, unsigned timeout_ms) {
    canbus_result_t r = canbus_send_start(f);
    return r == CANBUS_OK ? canbus_send_wait(timeout_ms) : r;
}

void canbus_stats(canbus_stats_t *s) { memcpy(s, (const void *)&stats, sizeof *s); }

const char *canbus_result_name(canbus_result_t r) {
    static const char *const names[] = { "ok", "no acknowledge", "arbitration lost", "bus error", "busy", "timeout", "listen only" };
    return names[r];
}
