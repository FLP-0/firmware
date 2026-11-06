// SPDX-License-Identifier: GPL-3.0-only
#include "hcs301_rx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Always evaluated, unlike assert(), which -DNDEBUG would remove along with
// the decoder calls inside it.
#define CHECK(cond)                                                                  \
    do {                                                                             \
        if(!(cond)) {                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond); \
            abort();                                                                 \
        }                                                                            \
    } while(0)

// Frozen synthetic wire fixture: opaque=89ABCDEF, serial=1234567, button=2,
// battery=0, repeat=1. No cryptographic meaning and no real capture.
static const char fixture[] = "111101111011001111010101100100011110011010100010110001001000010001";
static unsigned emitted;

static bool feed(Hcs301Rx* rx, bool level, uint32_t duration, Hcs301Frame* frame) {
    bool found = hcs301_rx_feed(rx, level, duration, frame);
    if(found) emitted++;
    return found;
}

static void preamble(Hcs301Rx* rx, unsigned te, Hcs301Frame* frame) {
    for(unsigned n = 0; n < 23; n++)
        CHECK(!feed(rx, n % 2 == 0, te, frame));
    CHECK(!feed(rx, false, te * 10, frame));
}

static void
    bit(Hcs301Rx* rx, bool value, unsigned te, bool last, bool jitter, Hcs301Frame* frame) {
    unsigned high = te * (value ? 1 : 2);
    unsigned low = te * (value ? 2 : 1);
    if(jitter) {
        high = high * 115 / 100;
        low = low * 87 / 100;
    }
    CHECK(!feed(rx, true, high, frame));
    bool found = feed(rx, false, low + (last ? te * 39 : 0), frame);
    CHECK(found == last);
}

static void expect_fixture(const Hcs301Frame* frame, unsigned te, unsigned status) {
    CHECK(frame->hopping_opaque == UINT32_C(0x89ABCDEF));
    CHECK(frame->serial == UINT32_C(0x01234567));
    CHECK(frame->button == 2);
    CHECK(frame->battery_low == ((status & 1) != 0));
    CHECK(frame->repeat == ((status & 2) != 0));
    CHECK(frame->te_us == te);
}

// 6 rates x 4 status values x 2 timings.
#define RATE_ENVELOPES 48u

static void test_rates_and_status(void) {
    const unsigned rates[] = {65, 100, 200, 260, 400, 660};
    for(unsigned r = 0; r < sizeof(rates) / sizeof(rates[0]); r++) {
        for(unsigned status = 0; status < 4; status++) {
            for(unsigned jitter = 0; jitter < 2; jitter++) {
                Hcs301Rx rx;
                Hcs301Frame frame = {0};
                hcs301_rx_reset(&rx);
                preamble(&rx, rates[r], &frame);
                for(unsigned n = 0; n < 66; n++) {
                    bool value = n < 64 ? fixture[n] == '1' : ((status >> (n - 64)) & 1) != 0;
                    bit(&rx, value, rates[r], n == 65, jitter != 0, &frame);
                }
                expect_fixture(&frame, rates[r], status);
            }
        }
    }
}

/**
 * Feed the fixture as a receiver that lengthens every high by skew_us and
 * shortens every low by as much (the reverse when negative). Returns whether
 * the envelope was found.
 */
static bool skewed_envelope(unsigned te, int skew_us, Hcs301Frame* frame) {
    Hcs301Rx rx;
    hcs301_rx_reset(&rx);
    const int t = (int)te;
    for(unsigned n = 0; n < 23; n++) {
        const bool high = n % 2 == 0;
        if(feed(&rx, high, (uint32_t)(high ? t + skew_us : t - skew_us), frame)) return true;
    }
    if(feed(&rx, false, (uint32_t)(10 * t - skew_us), frame)) return true;
    for(unsigned n = 0; n < 66; n++) {
        const bool one = fixture[n] == '1';
        const int high = (one ? t : 2 * t) + skew_us;
        const int low = (one ? 2 * t : t) - skew_us + (n == 65 ? 39 * t : 0);
        if(feed(&rx, true, (uint32_t)high, frame)) return true;
        if(feed(&rx, false, (uint32_t)low, frame)) return n == 65;
    }
    return false;
}

// 2 rates x 17 skews, from -40 % to +40 % of Te in 5 % steps.
#define SKEW_ENVELOPES 34u

static void test_receiver_skew(void) {
    const unsigned rates[] = {200, 400};
    for(unsigned r = 0; r < sizeof(rates) / sizeof(rates[0]); r++) {
        const int te = (int)rates[r];
        for(int percent = -40; percent <= 40; percent += 5) {
            Hcs301Frame frame = {0};
            CHECK(skewed_envelope(rates[r], te * percent / 100, &frame));
            expect_fixture(&frame, rates[r], 2);
        }
        // Past 40 % of Te, the preamble no longer reads as one.
        const unsigned before = emitted;
        Hcs301Frame frame = {0};
        CHECK(!skewed_envelope(rates[r], te / 2, &frame));
        CHECK(!skewed_envelope(rates[r], -te / 2, &frame));
        CHECK(emitted == before);
    }
}

static void test_incomplete(void) {
    for(unsigned length = 0; length < 66; length++) {
        Hcs301Rx rx;
        Hcs301Frame frame = {.serial = UINT32_C(0x7777777)};
        hcs301_rx_reset(&rx);
        preamble(&rx, 400, &frame);
        for(unsigned n = 0; n < length; n++)
            bit(&rx, fixture[n] == '1', 400, false, false, &frame);
        CHECK(!feed(&rx, false, 39 * 400, &frame));
        CHECK(frame.serial == UINT32_C(0x7777777));
    }
}

static void test_missing_or_bad_preamble(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    for(unsigned n = 0; n < 66; n++) {
        unsigned high = fixture[n] == '1' ? 400 : 800;
        CHECK(!feed(&rx, true, high, &frame));
        CHECK(!feed(&rx, false, 1200 - high + (n == 65 ? 15600 : 0), &frame));
    }
    hcs301_rx_reset(&rx);
    for(unsigned n = 0; n < 23; n++)
        CHECK(!feed(&rx, n % 2 == 0, 400, &frame));
    CHECK(!feed(&rx, false, 1600, &frame)); // Wrong header (4 Te).
    CHECK(rx.state == Hcs301SeekPreamble);
}

#define RECOVERY_ENVELOPES 1u

static void test_bad_data_and_recovery(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    CHECK(!feed(&rx, true, 400, &frame));
    CHECK(!feed(&rx, false, 400, &frame)); // 1:1 is not a data bit.
    CHECK(rx.state == Hcs301SeekPreamble);
    preamble(&rx, 400, &frame);
    CHECK(!feed(&rx, true, 400, &frame));
    CHECK(!feed(&rx, true, 800, &frame)); // Repeated level = lost edge.
    CHECK(rx.state == Hcs301SeekPreamble);
    hcs301_rx_reset(&rx); // Adapter must reset on queue overflow.
    preamble(&rx, 400, &frame);
    for(unsigned n = 0; n < 66; n++)
        bit(&rx, fixture[n] == '1', 400, n == 65, false, &frame);
    expect_fixture(&frame, 400, 2);
}

#define GUARD_ENVELOPES 1u

static void test_extra_bit_and_separate_guard(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    for(unsigned n = 0; n < 66; n++)
        bit(&rx, fixture[n] == '1', 400, false, false, &frame);
    CHECK(!feed(&rx, true, 400, &frame)); // 67th bit prevents completion.
    CHECK(!feed(&rx, false, 16400, &frame));
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    for(unsigned n = 0; n < 66; n++)
        bit(&rx, fixture[n] == '1', 400, false, false, &frame);
    CHECK(feed(&rx, false, 15600, &frame));
    expect_fixture(&frame, 400, 2);
}

static void test_boundaries_and_noise(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    CHECK(!hcs301_rx_feed(NULL, false, 0, &frame));
    CHECK(!hcs301_rx_feed(&rx, false, 0, NULL));
    hcs301_rx_reset(NULL);
    uint32_t random = UINT32_C(0xE04C1301);
    const unsigned before = emitted;
    for(unsigned n = 0; n < 200000; n++) {
        random = random * UINT32_C(1664525) + UINT32_C(1013904223);
        feed(&rx, (random & 0x100) != 0, n % 2 ? random : random % 10000, &frame);
    }
    CHECK(emitted == before);
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    CHECK(!feed(&rx, true, UINT32_MAX, &frame));
    CHECK(!feed(&rx, false, UINT32_MAX, &frame));
}

int main(void) {
    CHECK(strlen(fixture) == 66);
    test_rates_and_status();
    test_receiver_skew();
    test_incomplete();
    test_missing_or_bad_preamble();
    test_bad_data_and_recovery();
    test_extra_bit_and_separate_guard();
    test_boundaries_and_noise();
    // Proves the checks above ran: every expected envelope was decoded once.
    CHECK(emitted == RATE_ENVELOPES + SKEW_ENVELOPES + RECOVERY_ENVELOPES + GUARD_ENVELOPES);
    printf("PASS: 7 test groups; %u valid synthetic envelopes; 200000 noise intervals\n", emitted);
    return 0;
}
