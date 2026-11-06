// SPDX-License-Identifier: GPL-3.0-only
#include "hcs301_rx.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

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
        assert(!feed(rx, n % 2 == 0, te, frame));
    assert(!feed(rx, false, te * 10, frame));
}

static void
    bit(Hcs301Rx* rx, bool value, unsigned te, bool last, bool jitter, Hcs301Frame* frame) {
    unsigned high = te * (value ? 1 : 2);
    unsigned low = te * (value ? 2 : 1);
    if(jitter) {
        high = high * 115 / 100;
        low = low * 87 / 100;
    }
    assert(!feed(rx, true, high, frame));
    bool found = feed(rx, false, low + (last ? te * 39 : 0), frame);
    assert(found == last);
}

static void expect_fixture(const Hcs301Frame* frame, unsigned te, unsigned status) {
    assert(frame->hopping_opaque == UINT32_C(0x89ABCDEF));
    assert(frame->serial == UINT32_C(0x01234567));
    assert(frame->button == 2);
    assert(frame->battery_low == ((status & 1) != 0));
    assert(frame->repeat == ((status & 2) != 0));
    assert(frame->te_us == te);
}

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

static void test_incomplete(void) {
    for(unsigned length = 0; length < 66; length++) {
        Hcs301Rx rx;
        Hcs301Frame frame = {.serial = UINT32_C(0x7777777)};
        hcs301_rx_reset(&rx);
        preamble(&rx, 400, &frame);
        for(unsigned n = 0; n < length; n++)
            bit(&rx, fixture[n] == '1', 400, false, false, &frame);
        assert(!feed(&rx, false, 39 * 400, &frame));
        assert(frame.serial == UINT32_C(0x7777777));
    }
}

static void test_missing_or_bad_preamble(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    for(unsigned n = 0; n < 66; n++) {
        unsigned high = fixture[n] == '1' ? 400 : 800;
        assert(!feed(&rx, true, high, &frame));
        assert(!feed(&rx, false, 1200 - high + (n == 65 ? 15600 : 0), &frame));
    }
    hcs301_rx_reset(&rx);
    for(unsigned n = 0; n < 23; n++)
        assert(!feed(&rx, n % 2 == 0, 400, &frame));
    assert(!feed(&rx, false, 1600, &frame)); // Wrong header (4 Te).
    assert(rx.state == Hcs301SeekPreamble);
}

static void test_bad_data_and_recovery(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    assert(!feed(&rx, true, 400, &frame));
    assert(!feed(&rx, false, 400, &frame)); // 1:1 is not a data bit.
    assert(rx.state == Hcs301SeekPreamble);
    preamble(&rx, 400, &frame);
    assert(!feed(&rx, true, 400, &frame));
    assert(!feed(&rx, true, 800, &frame)); // Repeated level = lost edge.
    assert(rx.state == Hcs301SeekPreamble);
    hcs301_rx_reset(&rx); // Adapter must reset on queue overflow.
    preamble(&rx, 400, &frame);
    for(unsigned n = 0; n < 66; n++)
        bit(&rx, fixture[n] == '1', 400, n == 65, false, &frame);
    expect_fixture(&frame, 400, 2);
}

static void test_extra_bit_and_separate_guard(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    for(unsigned n = 0; n < 66; n++)
        bit(&rx, fixture[n] == '1', 400, false, false, &frame);
    assert(!feed(&rx, true, 400, &frame)); // 67th bit prevents completion.
    assert(!feed(&rx, false, 16400, &frame));
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    for(unsigned n = 0; n < 66; n++)
        bit(&rx, fixture[n] == '1', 400, false, false, &frame);
    assert(feed(&rx, false, 15600, &frame));
    expect_fixture(&frame, 400, 2);
}

static void test_boundaries_and_noise(void) {
    Hcs301Rx rx;
    Hcs301Frame frame = {0};
    hcs301_rx_reset(&rx);
    assert(!hcs301_rx_feed(NULL, false, 0, &frame));
    assert(!hcs301_rx_feed(&rx, false, 0, NULL));
    hcs301_rx_reset(NULL);
    uint32_t random = UINT32_C(0xE04C1301);
    const unsigned before = emitted;
    for(unsigned n = 0; n < 200000; n++) {
        random = random * UINT32_C(1664525) + UINT32_C(1013904223);
        feed(&rx, (random & 0x100) != 0, n % 2 ? random : random % 10000, &frame);
    }
    assert(emitted == before);
    hcs301_rx_reset(&rx);
    preamble(&rx, 400, &frame);
    assert(!feed(&rx, true, UINT32_MAX, &frame));
    assert(!feed(&rx, false, UINT32_MAX, &frame));
}

int main(void) {
    assert(strlen(fixture) == 66);
    test_rates_and_status();
    test_incomplete();
    test_missing_or_bad_preamble();
    test_bad_data_and_recovery();
    test_extra_bit_and_separate_guard();
    test_boundaries_and_noise();
    printf("PASS: 6 test groups; %u valid synthetic envelopes; 200000 noise intervals\n", emitted);
    return 0;
}
