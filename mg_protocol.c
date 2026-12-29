#include "mg_protocol.h"
#include <string.h>

/*
 * All times in microseconds.
 *
 * The game paces itself with a timer interrupt every 2 ticks of a 65536 Hz clock
 * (30.5 us). It never adapts to our clock: it measures the time between rising edges
 * and calls anything below 275 us a 0. So no clock sync is needed, just accurate pulses.
 *
 * Whenever the game waits for us it allows 256 interrupts (7.8 ms). Its own messages have
 * predictable lengths, so we track the moment it starts listening (`ready`) and
 * transmit a little later. Every message we send re-aligns both sides, so errors
 * never accumulate.
 */
#define T_IRQ(n) ((uint32_t)(n) * 1000000u / 32768u)

// What we transmit
#define TX_LONG_PULSE  T_IRQ(4)
#define TX_FIRST_PULSE 180 // the idle game polls slowly, give it more light
#define TX_HELLO_GAP   T_IRQ(20)
#define TX_LEAD_GAP    640
#define TX_BIT_PULSE   55
#define TX_BIT0        183
#define TX_BIT1        390 // game uses 366; its first bit is measured up to 45 us short
#define TX_MESSAGE_GAP 725

// What the game does
#define GB_TURNAROUND T_IRQ(60)
#define GB_AFTER_RX   T_IRQ(15)
#define GB_BIT        T_IRQ(6) // a 0 takes one of these, a 1 takes two
#define GB_HELLO      (GB_TURNAROUND + T_IRQ(4 + 20 + 4 + 4))
#define GB_MESSAGE    (T_IRQ(4 + 4 + 20 + 1 + 4 + 16)) // framing, without the bits

#define REPLY_DELAY         2500
#define PAYLOAD_REPLY_DELAY 3500
#define ECHO_GUARD          1000 // ignore our own reflection for this long
#define PAYLOAD_SILENCE     5800 // longer than any gap inside the game's checksum message
#define PAYLOAD_MIN_ONES    8

#define MESSAGE_PREFIX 0x5A
#define REGION_PREFIX  0x96
#define STATUS_OKAY    0x6C

#define VERSION_PIKACHU_2 0x03
#define NAME_TERMINATOR   0x50

typedef struct {
    const MgHal* hal;
    MgResult result;
    uint32_t ready; // when the game starts listening, or moves on to its next message
    uint32_t tx_end;
    uint32_t last_edge;
    bool light;
    bool seen; // receiver activity in the current step
    bool previous_seen;
    bool cancelled; // the rest of the exchange runs through without waiting or sending
} Session;

static uint32_t now(Session* s) {
    return s->hal->now_us(s->hal->ctx);
}

static void poll_receiver(Session* s) {
    if(s->hal->cancelled(s->hal->ctx)) s->cancelled = true;
    bool light = s->hal->light(s->hal->ctx);
    if(light == s->light) return;
    s->light = light;
    uint32_t t = now(s);
    if(t < s->tx_end + ECHO_GUARD) return;
    s->last_edge = t;
    s->seen = true;
}

static void listen_until(Session* s, uint32_t t) {
    while(!s->cancelled && now(s) < t)
        poll_receiver(s);
}

static void end_step(Session* s) {
    s->result.steps++;
    s->result.steps_seen += s->seen;
    s->result.confirmed = s->seen && s->previous_seen;
    s->previous_seen = s->seen;
    s->seen = false;
}

static void wait_until(Session* s, uint32_t t) {
    while(now(s) < t) {
    }
}

static void pulse(Session* s, uint32_t t, uint32_t width) {
    if(s->cancelled) return;
    wait_until(s, t);
    s->hal->led(s->hal->ctx, true);
    wait_until(s, t + width);
    s->hal->led(s->hal->ctx, false);
}

static uint32_t send_message(Session* s, uint32_t t, const uint8_t* data, size_t len) {
    s->hal->tx_lock(s->hal->ctx, true);
    pulse(s, t, TX_LONG_PULSE);
    t += TX_LONG_PULSE + TX_LEAD_GAP;
    for(size_t i = 0; i < len; i++) {
        for(int bit = 7; bit >= 0; bit--) {
            pulse(s, t, TX_BIT_PULSE);
            t += ((data[i] >> bit) & 1) ? TX_BIT1 : TX_BIT0;
        }
    }
    pulse(s, t, TX_LONG_PULSE);
    s->hal->tx_lock(s->hal->ctx, false);
    return s->tx_end = t + TX_LONG_PULSE;
}

static void send_hello(Session* s, uint32_t first_pulse) {
    uint32_t t = s->ready + REPLY_DELAY;
    listen_until(s, t);
    s->hal->tx_lock(s->hal->ctx, true);
    pulse(s, t, first_pulse);
    t += first_pulse + TX_HELLO_GAP;
    pulse(s, t, TX_LONG_PULSE);
    s->hal->tx_lock(s->hal->ctx, false);
    s->tx_end = t + TX_LONG_PULSE;
}

/* We are about to send data: hello, then the game's hello. */
static void become_sender(Session* s, uint32_t first_pulse) {
    send_hello(s, first_pulse);
    s->seen = false;
    s->ready = s->tx_end + GB_HELLO;
    listen_until(s, s->ready + REPLY_DELAY / 2);
    end_step(s);
}

/* The game is about to send data: its hello, then ours. */
static void become_receiver(Session* s) {
    s->ready += GB_HELLO;
    listen_until(s, s->ready + REPLY_DELAY / 2);
    end_step(s);
    send_hello(s, TX_LONG_PULSE);
    s->seen = false;
    s->ready = s->tx_end + GB_TURNAROUND;
}

static void send_block(Session* s, const uint8_t* data, uint8_t len) {
    uint8_t head[2] = {MESSAGE_PREFIX, len};
    uint16_t sum = MESSAGE_PREFIX + len;
    for(size_t i = 0; i < len; i++)
        sum += data[i];
    uint8_t tail[2] = {sum & 0xFF, sum >> 8};

    uint32_t t = s->ready + REPLY_DELAY;
    listen_until(s, t);
    t = send_message(s, t, head, 2) + TX_MESSAGE_GAP;
    t = send_message(s, t, data, len) + TX_MESSAGE_GAP;
    t = send_message(s, t, tail, 2);

    s->seen = false;
    s->ready = t + GB_AFTER_RX + GB_TURNAROUND + GB_MESSAGE +
               GB_BIT * (8 + __builtin_popcount(STATUS_OKAY));
    listen_until(s, s->ready);
    end_step(s);
}

static void send_ack(Session* s, uint32_t t) {
    static const uint8_t status = STATUS_OKAY;
    listen_until(s, t);
    s->ready = send_message(s, t, &status, 1) + GB_AFTER_RX;
    s->seen = false;
}

/* Receive a block whose contents we already know (0 or 1 bytes). */
static void receive_known_block(Session* s, const uint8_t* data, uint8_t len) {
    uint16_t sum = MESSAGE_PREFIX + len;
    uint32_t bits = (4u + len) * 8 + __builtin_popcount(MESSAGE_PREFIX) + __builtin_popcount(len);
    for(size_t i = 0; i < len; i++) {
        sum += data[i];
        bits += __builtin_popcount(data[i]);
    }
    bits += __builtin_popcount(sum & 0xFF) + __builtin_popcount(sum >> 8);
    s->ready += GB_TURNAROUND + 3 * GB_MESSAGE + bits * GB_BIT;
    listen_until(s, s->ready + REPLY_DELAY / 2);
    end_step(s);
    send_ack(s, s->ready + REPLY_DELAY);
}

/*
 * Receive the game's payload. We don't need the contents, but its length depends on
 * them, so watch for silence and fall back to an estimate if nothing was visible.
 */
static void receive_payload(Session* s, uint16_t ones_estimate) {
    uint32_t start = s->ready + GB_TURNAROUND;
    uint32_t head_bits =
        2 * 8 + __builtin_popcount(MESSAGE_PREFIX) + __builtin_popcount(MG_PAYLOAD_LEN);
    // Earliest end of the data message; edges before this can't be the end.
    uint32_t earliest = start + GB_MESSAGE + T_IRQ(29) +
                        (head_bits + MG_PAYLOAD_LEN * 8 + PAYLOAD_MIN_ONES) * GB_BIT;
    uint32_t all_bits = head_bits + (MG_PAYLOAD_LEN + 2) * 8;
    uint32_t estimate =
        start + 3 * GB_MESSAGE + (all_bits + ones_estimate) * GB_BIT + PAYLOAD_REPLY_DELAY;
    uint32_t latest = start + 3 * GB_MESSAGE + (all_bits + 150) * GB_BIT;

    while(!s->cancelled) {
        poll_receiver(s);
        uint32_t t = now(s);
        bool tail_seen = s->last_edge >= earliest;
        if(tail_seen && !s->light && t - s->last_edge >= PAYLOAD_SILENCE) {
            s->result.payload_end_detected = true;
            break;
        }
        if(t >= (tail_seen ? latest : estimate)) break;
    }
    end_step(s);
    send_ack(s, now(s) + 20);
}

static uint8_t encode_char(char c) {
    if(c >= 'A' && c <= 'Z') return 0x80 + (c - 'A');
    if(c >= 'a' && c <= 'z') return 0xA0 + (c - 'a');
    if(c >= '0' && c <= '9') return 0xF6 + (c - '0');
    if(c == ' ' || c == '_') return 0x7F;
    return 0xE6; // '?'
}

void mg_build_payload(
    uint8_t out[MG_PAYLOAD_LEN],
    const char* sender,
    bool decoration,
    uint8_t gift) {
    memset(out, 0, MG_PAYLOAD_LEN);
    out[0] = VERSION_PIKACHU_2; // bytes 1-2, the trainer ID, stay 0
    uint8_t* name = &out[3];
    memset(name, NAME_TERMINATOR, MG_NAME_MAX + 1);
    for(size_t i = 0; i < MG_NAME_MAX && sender[i]; i++) {
        name[i] = encode_char(sender[i]);
    }
    out[15] = decoration;
    // A decoration the player already owns is replaced by the item: make it a Rare Candy.
    out[16] = decoration ? MG_RARE_CANDY : gift;
    out[17] = decoration ? gift : 0;
}

MgResult mg_exchange(
    const MgHal* hal,
    const uint8_t payload[MG_PAYLOAD_LEN],
    uint8_t region_code,
    uint16_t ones_estimate) {
    static const uint8_t prefix = REGION_PREFIX;
    Session session = {.hal = hal};
    Session* s = &session;
    s->light = hal->light(hal->ctx);
    s->ready = now(s);

    // Our payload
    become_sender(s, TX_FIRST_PULSE);
    send_block(s, &prefix, 1);
    send_block(s, NULL, 0);
    become_receiver(s);
    receive_known_block(s, &region_code, 1);
    receive_known_block(s, NULL, 0);
    become_sender(s, TX_LONG_PULSE);
    send_block(s, payload, MG_PAYLOAD_LEN);
    send_block(s, NULL, 0);

    // The game's payload
    become_receiver(s);
    receive_known_block(s, &prefix, 1);
    receive_known_block(s, NULL, 0);
    become_sender(s, TX_LONG_PULSE);
    send_block(s, &region_code, 1);
    send_block(s, NULL, 0);
    become_receiver(s);
    receive_payload(s, ones_estimate);
    receive_known_block(s, NULL, 0);

    // Goodbye. If the game gave up earlier, it stays silent here.
    become_sender(s, TX_LONG_PULSE);
    send_block(s, NULL, 0);
    if(s->cancelled) s->result.confirmed = false;
    return s->result;
}
