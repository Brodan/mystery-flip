#pragma once
/*
 * Pokemon Gold/Silver/Crystal Mystery Gift infrared protocol.
 * All hardware access goes through MgHal so the protocol can also be tested on a computer.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MG_PAYLOAD_LEN 20
#define MG_GIFT_COUNT  0x25
#define MG_NAME_MAX    10
#define MG_RARE_CANDY  0x22

typedef struct {
    void* ctx;
    uint32_t (*now_us)(void* ctx); // must not wrap during one exchange (~0.5 s)
    void (*led)(void* ctx, bool on);
    bool (*light)(void* ctx); // true while the IR receiver reports light
    void (*tx_lock)(void* ctx, bool lock); // guard timing-critical transmissions
    bool (*cancelled)(void* ctx); // polled between transmissions, true ends the exchange
} MgHal;

typedef struct {
    uint8_t steps; // times the game should have sent something
    uint8_t steps_seen; // times the receiver noticed
    bool confirmed; // the game answered the final messages
    bool payload_end_detected; // false: the end of the game's payload was estimated
} MgResult;

/*
 * We claim to be a Pokemon Pikachu 2 GS, a pedometer toy that could send Mystery Gifts.
 * The games then exchange one payload instead of two and skip the daily gift limits.
 * sender is only displayed. It may contain ASCII letters, digits, spaces and '_' (space).
 */
void mg_build_payload(
    uint8_t out[MG_PAYLOAD_LEN],
    const char* sender,
    bool decoration,
    uint8_t gift);

/*
 * Run one exchange (~0.5 s, blocking). ones_estimate is the assumed number of 1 bits in
 * the game's payload and checksum, used if the receiver can't tell when they end.
 */
MgResult mg_exchange(
    const MgHal* hal,
    const uint8_t payload[MG_PAYLOAD_LEN],
    uint8_t region_code,
    uint16_t ones_estimate);
