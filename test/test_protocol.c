/*
 * Runs mg_exchange() against a model of the game's receiver and sender, transcribed
 * from pret/pokecrystal engine/link/mystery_gift.asm (identical in pokegold).
 *
 *   make test
 *
 * The two sides are coupled by iteration: each run feeds one side's recorded light
 * to the other until neither changes. Causality guarantees this converges.
 */
#include "../mg_protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

#ifndef ONES_ESTIMATE
#define ONES_ESTIMATE 50
#endif
#define MAXW 20000
typedef struct {
    double on[MAXW], off[MAXW];
    int n;
} Wave;
static Wave flip, game, game_prev;

static bool lit(const Wave* w, double t) {
    int lo = 0, hi = w->n;
    while(lo < hi) {
        int m = (lo + hi) / 2;
        if(w->on[m] <= t)
            lo = m + 1;
        else
            hi = m;
    }
    return lo && t < w->off[lo - 1];
}

/* ---------------- game model ---------------- */
#define CYC  (1e6 / 1048576.0)
#define TICK (1e6 / 65536.0)
static double T, ov, base;
static int tma, checksum;
static bool led;
static double clock_scale;
static jmp_buf dead;
static const char* why;
static uint8_t got[64];
static int got_len;
#define OKAY 0x6C

static void cyc(int n) {
    T += n * CYC * clock_scale;
}
static void sync_timer(void) {
    while(ov <= T) {
        base = ov;
        ov += tma * TICK * clock_scale;
    }
}
static void set_tma(int n) {
    sync_timer();
    tma = n;
}
static void halt_irq(void) {
    cyc(4);
    sync_timer();
    T = ov;
    sync_timer();
    cyc(3);
}
static void start_timer(int n) {
    tma = n;
    base = T;
    ov = T + n * TICK * clock_scale;
    cyc(20);
}
static bool in(void) {
    return lit(&flip, T);
}
static void out(bool on) {
    if(on && !led) game.on[game.n] = T, game.off[game.n++] = 1e18;
    if(!on && led) game.off[game.n - 1] = T;
    led = on;
}
static void fail(const char* m) {
    why = m;
    out(false);
    longjmp(dead, 1);
}
static void hold(bool on, int d) {
    cyc(12);
    out(on);
    while(--d)
        halt_irq(), cyc(5);
}
static int until(bool light, int d) { // ReceiveInfraredLEDOff / ...LEDOn
    for(;;) {
        d = (d + 1) & 255;
        if(!d) fail("timed out");
        halt_irq();
        if(in() == light) return d;
        cyc(6);
    }
}
static void hello_out(void) {
    hold(0, 61);
    hold(1, 5);
    hold(0, 21);
    hold(1, 5);
    hold(0, 5);
}
static void hello_in(void) {
    until(1, 0);
    int d = until(0, 0);
    d = until(1, d);
    until(0, d);
}
static void begin_receiving(void) {
    hello_in();
    hello_out();
}
static void begin_sending(void) {
    hello_out();
    hello_in();
    hold(0, 61);
}

static void msg_out(const uint8_t* p, int n) {
    hold(0, 5);
    hold(1, 5);
    hold(0, 21);
    set_tma(12);
    for(int i = 0; i < n; i++) {
        checksum += p[i];
        cyc(30);
        for(int b = 7; b >= 0; b--) {
            halt_irq();
            out(true);
            while(T < base + 4 * TICK * clock_scale)
                cyc(8);
            out(false);
            if(p[i] >> b & 1) halt_irq();
            cyc(12);
        }
    }
    set_tma(2);
    halt_irq();
    hold(1, 5);
    hold(0, 17);
}
static void msg_in(uint8_t* p, int n) {
    until(1, 0);
    until(0, 0);
    until(1, 0);
    start_timer(256);
    double start = T;
    int prev = 0;
    for(int i = 0; i < n; i++) {
        int e = 0;
        for(int b = 0; b < 8; b++) {
            for(int d = 0; ++d < 256 && in();)
                cyc(9);
            for(int d = 0; ++d < 256 && !in();)
                cyc(9);
            cyc(8);
            int tima = (int)((T - start) / (TICK * clock_scale)) & 255;
            e = e << 1 | (((tima - prev) & 255) >= 0x12);
            prev = tima;
            cyc(22);
        }
        p[i] = e;
        checksum += e;
        cyc(20);
    }
    start_timer(2);
    until(0, 0);
    hold(0, 16);
}
static void block_out(const uint8_t* p, int n) {
    checksum = 0;
    hold(0, 61);
    uint8_t h[2] = {0x5A, n};
    msg_out(h, 2);
    msg_out(p, n);
    uint8_t c[2] = {checksum, checksum >> 8};
    msg_out(c, 2);
    uint8_t st;
    msg_in(&st, 1);
    if(st != OKAY) fail("bad ack");
}
static int block_in(uint8_t* p, int max) {
    checksum = 0;
    uint8_t h[2], c[2], st = OKAY;
    msg_in(h, 2);
    if(h[0] != 0x5A || h[1] > max) fail("bad prefix");
    msg_in(p, h[1]);
    int want = checksum;
    msg_in(c, 2);
    if((c[0] | c[1] << 8) != want) fail("bad checksum");
    hold(0, 61);
    msg_out(&st, 1);
    return h[1];
}
static bool run_game(double phase, uint8_t region, const uint8_t* mine) {
    game.n = 0;
    led = false;
    T = 0;
    why = "ok";
    ov = phase;
    base = phase - 2 * TICK;
    tma = 2;
    uint8_t x, none[1];
    if(setjmp(dead)) return false;
    while(!in()) {
        cyc(60);
        if(T > 1e6) fail("never heard hello");
    }
    begin_receiving();
    block_in(&x, 1);
    block_in(none, 0);
    if(x != 0x96) fail("prefix");
    begin_sending();
    block_out(&region, 1);
    block_out(none, 0);
    begin_receiving();
    got_len = block_in(got, 20);
    block_in(none, 0);
    begin_sending();
    x = 0x96;
    block_out(&x, 1);
    block_out(none, 0);
    begin_receiving();
    block_in(&x, 1);
    block_in(none, 0);
    if(x != region) fail("region");
    begin_sending();
    block_out(mine, 20);
    block_out(none, 0);
    begin_receiving();
    block_in(none, 0);
    return true;
}

/* Expected bytes come from the forum post and pokecrystal constants/charmap.asm. */
static bool test_payload(void) {
    static const uint8_t pikachu[20] = {3,    0,    0,    0x8F, 0x88, 0x8A, 0x80, 0x82, 0x87, 0x94,
                                        0x50, 0x50, 0x50, 0x50, 0,    0,    0x22, 0,    0,    0};
    static const uint8_t mixed[11] = {
        0x80, 0x99, 0xA0, 0xB9, 0xF6, 0xFF, 0x7F, 0x7F, 0xE6, 0x81, 0x50};
    uint8_t p[20];
    mg_build_payload(p, "PIKACHU", false, 0x22);
    bool ok = !memcmp(p, pikachu, 20);
    mg_build_payload(p, "AZaz09_ #Btoolong", true, 5);
    ok = ok && !memcmp(p + 3, mixed, 11) && p[14] == 0 && p[15] == 1 && p[17] == 5;
    printf("payload encoding: %s\n", ok ? "ok" : "WRONG");
    return ok;
}

/* ---------------- Flipper side ---------------- */
enum {
    SENSOR_NONE,
    SENSOR_LONG_ONLY,
    SENSOR_SMEARED
};
static int sensor;
static double ft;
static bool fled;
static double jitter;
static uint32_t h_now(void* c) {
    (void)c;
    ft += 0.7;
    return (uint32_t)ft;
}
static void h_led(void* c, bool on) {
    (void)c;
    double t = ft + jitter * rand() / RAND_MAX;
    if(on && !fled) flip.on[flip.n] = t, flip.off[flip.n++] = 1e18;
    if(!on && fled) flip.off[flip.n - 1] = t;
    fled = on;
}
static bool h_light(void* c) { // remote-control receiver: delays and stretches pulses
    (void)c;
    if(sensor == SENSOR_NONE) return false;
    int lo = 0, hi = game.n;
    while(lo < hi) {
        int m = (lo + hi) / 2;
        if(game.on[m] + 60 <= ft)
            lo = m + 1;
        else
            hi = m;
    }
    for(int i = lo - 1; i >= 0 && i > lo - 4; i--) {
        double w = game.off[i] - game.on[i];
        if(sensor == SENSOR_LONG_ONLY && w < 90) continue;
        if(ft < game.off[i] + 200) return true;
    }
    return false;
}
static double cancel_at = 1e18;
static bool h_cancelled(void* c) {
    (void)c;
    return ft >= cancel_at;
}
static void h_lock(void* c, bool l) {
    (void)c;
    (void)l;
}

static bool trial(
    double phase,
    uint8_t region,
    const uint8_t* mine,
    int est,
    MgResult* r,
    const uint8_t* payload) {
    MgHal hal = {NULL, h_now, h_led, h_light, h_lock, h_cancelled};
    game.n = 0;
    bool ok = false;
    unsigned seed = rand();
    for(int i = 0; i < 80; i++) {
        flip.n = 0;
        ft = 0;
        fled = false;
        srand(seed);
        *r = mg_exchange(&hal, payload, region, est);
        game_prev = game;
        ok = run_game(phase, region, mine);
        if(game.n == game_prev.n && !memcmp(game.on, game_prev.on, game.n * sizeof(double))) break;
    }
    srand(seed + 1);
    return ok;
}

/* Cancelling at any moment must end the exchange quickly with the LED off. */
static bool test_cancel(void) {
    MgHal hal = {NULL, h_now, h_led, h_light, h_lock, h_cancelled};
    uint8_t payload[20];
    mg_build_payload(payload, "FLIPPER", false, 0);
    double full = 0, slowest = 0;
    bool ok = true;
    sensor = SENSOR_NONE;
    for(cancel_at = 1e6; cancel_at > 0; cancel_at -= 1000) {
        flip.n = 0;
        ft = 0;
        fled = false;
        MgResult r = mg_exchange(&hal, payload, 0x90, 50);
        if(ft < cancel_at) {
            full = ft;
            continue;
        }
        if(ft - cancel_at > slowest) slowest = ft - cancel_at;
        if(fled || r.confirmed) ok = false;
    }
    cancel_at = 1e18;
    ok = ok && full > 0 && slowest < 100000;
    printf(
        "cancel: %s (exchange %.0f ms, slowest stop %.0f ms)\n",
        ok ? "ok" : "WRONG",
        full / 1000,
        slowest / 1000);
    return ok;
}

int main(int argc, char** argv) {
    static const char* names[] = {"blind", "long pulses only", "smeared"};
    static const uint8_t regions[] = {0x90, 0x96, 0x99, 0x9A, 0x9F};
    static MgResult r;
    int bad = !test_payload() || !test_cancel();
    // Optional argument: run a single sensor mode (0-2), so modes can run in parallel.
    int only = argc > 1 ? atoi(argv[1]) : -1;
    for(sensor = 0; sensor < 3; sensor++) {
        if(only >= 0 && sensor != only) continue;
        for(int drift = -1; drift <= 1; drift++) {
            int ok = 0, wrong = 0, n = 100;
            const char* last = "-";
            for(int i = 0; i < n; i++) {
                clock_scale = 1 + drift * 0.005;
                jitter = 15;
                uint8_t mine[20] = {1, rand(), rand()};
                int len = 1 + rand() % 7;
                for(int k = 0; k < 8; k++)
                    mine[3 + k] = k < len ? 0x80 + rand() % 58 : 0x50;
                mine[14] = rand() % 252;
                mine[15] = rand() & 1;
                mine[16] = rand() % 34;
                mine[17] = rand() % 34;
                mine[19] = rand() % 6;
                uint8_t payload[20];
                char sender[11] = {0};
                for(int k = 0, l = 1 + rand() % 10; k < l; k++)
                    sender[k] = "AZaz09_ Qm"[rand() % 10];
                mg_build_payload(payload, sender, i & 1, i % MG_GIFT_COUNT);
                bool pass =
                    trial(5 + rand() % 25, regions[i % 5], mine, ONES_ESTIMATE, &r, payload);
                ok += pass;
                if(!pass) last = why;
                if(pass && (got_len != 20 || memcmp(got, payload, 20))) wrong++;
                if(sensor && r.confirmed != pass) wrong++;
            }
            printf(
                "%-17s clock %+.1f%%: %3d/%d exchanges ok, %d wrong (last failure: %s)\n",
                names[sensor],
                drift * 0.5,
                ok,
                n,
                wrong,
                last);
            if(ok < 95 || wrong) bad = 1;
        }
    }
    puts(bad ? "FAIL" : "PASS");
    return bad;
}
