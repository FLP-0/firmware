// SPDX-License-Identifier: GPL-3.0-only
#include "hcs301_rx.h"

#include <stddef.h>
#include <string.h>

// Microchip DS21143C, figures 4-1, 4-2, 9-4, 9-5 and table 9-4.
// Conservative tolerance: this is an envelope detector, not a universal KeeLoq decoder.
//
// An OOK receiver moves the edges of what it hears: highs come out longer and
// lows shorter (or the reverse) by about the same amount, so each period keeps
// its length. The preamble, a run of one-Te highs and lows, gives that skew:
// its mean high and mean low stand for a short high and a short low, a long
// element is one Te more, and Te is their average. Every interval is checked
// against those, within 30 % of its nominal length (Te or 2 Te).
//
// The skew may reach 40 % of Te: 160 us at Te = 400 us, 80 us at Te = 200 us.

#define HCS301_TE_MIN_US 65u
#define HCS301_TE_MAX_US 660u
#define HCS301_PREAMBLE_MIN 21u
#define HCS301_PREAMBLE_MAX 25u
#define HCS301_GUARD_MIN_TE 30u

static uint32_t distance(uint32_t a, uint32_t b) {
    return a > b ? a - b : b - a;
}

/** Whether value is within 30 % of nominal from target. */
static bool within(uint32_t value, uint32_t target, uint32_t nominal) {
    return (uint64_t)distance(value, target) * 10 <= (uint64_t)nominal * 3;
}

void hcs301_rx_reset(Hcs301Rx* rx) {
    if(rx) memset(rx, 0, sizeof(*rx));
}

static void start_preamble(Hcs301Rx* rx, bool level, uint32_t duration) {
    hcs301_rx_reset(rx);
    // One Te, give or take the largest skew allowed.
    if(level && duration >= HCS301_TE_MIN_US * 6 / 10 && duration <= HCS301_TE_MAX_US * 14 / 10) {
        rx->high_count = 1;
        rx->high_sum = duration;
        rx->previous_level = true;
    }
}

static uint32_t preamble_high(const Hcs301Rx* rx) {
    return rx->high_sum / rx->high_count;
}

static uint32_t preamble_low(const Hcs301Rx* rx) {
    return rx->low_sum / rx->low_count;
}

/** Whether a preamble interval of the other level than the last one fits the run. */
static bool preamble_fits(const Hcs301Rx* rx, bool level, uint32_t duration) {
    if(rx->low_count == 0) {
        // The first low only completes a period: its length gives Te, and
        // the gap between the high and the low is twice the skew.
        const uint64_t high = rx->high_sum;
        const uint64_t period = high + duration;
        return period >= 2 * HCS301_TE_MIN_US && period <= 2 * HCS301_TE_MAX_US &&
               (uint64_t)distance(rx->high_sum, duration) * 10 <= period * 4;
    }
    const uint32_t high = preamble_high(rx);
    const uint32_t low = preamble_low(rx);
    const uint32_t te = (high + low) / 2;
    return within(duration, level ? high : low, te);
}

static void append_bit(Hcs301Rx* rx, bool bit) {
    if(rx->bit_count < 64) {
        if(bit) rx->payload |= UINT64_C(1) << rx->bit_count;
    } else if(bit) {
        rx->status |= (uint8_t)(1u << (rx->bit_count - 64));
    }
    rx->bit_count++;
}

static bool finish(Hcs301Rx* rx, Hcs301Frame* frame) {
    if(rx->bit_count != 66) {
        hcs301_rx_reset(rx);
        return false;
    }
    *frame = (Hcs301Frame){
        .hopping_opaque = (uint32_t)rx->payload,
        .serial = (uint32_t)(rx->payload >> 32) & UINT32_C(0x0FFFFFFF),
        .button = (uint8_t)(rx->payload >> 60),
        .battery_low = (rx->status & 1u) != 0,
        .repeat = (rx->status & 2u) != 0,
        .te_us = rx->te_us,
    };
    hcs301_rx_reset(rx);
    return true;
}

static bool short_high(const Hcs301Rx* rx, uint32_t duration) {
    return within(duration, rx->short_high_us, rx->te_us);
}

static bool long_high(const Hcs301Rx* rx, uint32_t duration) {
    return within(duration, (uint32_t)rx->short_high_us + rx->te_us, 2u * rx->te_us);
}

static bool short_low(const Hcs301Rx* rx, uint32_t duration) {
    return within(duration, rx->short_low_us, rx->te_us);
}

static bool long_low(const Hcs301Rx* rx, uint32_t duration) {
    return within(duration, (uint32_t)rx->short_low_us + rx->te_us, 2u * rx->te_us);
}

bool hcs301_rx_feed(Hcs301Rx* rx, bool level, uint32_t duration_us, Hcs301Frame* frame) {
    if(!rx || !frame) return false;
    switch(rx->state) {
    case Hcs301SeekPreamble: {
        if(rx->high_count == 0) {
            start_preamble(rx, level, duration_us);
            break;
        }
        const unsigned count = rx->high_count + rx->low_count;
        if(!level && rx->previous_level && count >= HCS301_PREAMBLE_MIN) {
            // The header is ten Te low, so it carries the skew once.
            const uint32_t high = preamble_high(rx);
            const uint32_t low = preamble_low(rx);
            const uint32_t te = (high + low) / 2;
            if(within(duration_us, 9 * te + low, 10 * te)) {
                rx->te_us = (uint16_t)te;
                rx->short_high_us = (uint16_t)high;
                rx->short_low_us = (uint16_t)low;
                rx->state = Hcs301DataHigh;
                break;
            }
        }
        if(level != rx->previous_level && count < HCS301_PREAMBLE_MAX &&
           preamble_fits(rx, level, duration_us)) {
            if(level) {
                rx->high_count++;
                rx->high_sum += duration_us;
            } else {
                rx->low_count++;
                rx->low_sum += duration_us;
            }
            rx->previous_level = level;
        } else {
            start_preamble(rx, level, duration_us);
        }
        break;
    }
    case Hcs301DataHigh:
        if(level && (short_high(rx, duration_us) || long_high(rx, duration_us))) {
            rx->high_us = duration_us;
            rx->state = Hcs301DataLow;
        } else {
            start_preamble(rx, level, duration_us);
        }
        break;
    case Hcs301DataLow:
        if(level) {
            start_preamble(rx, level, duration_us);
            break;
        }
        if(duration_us >= HCS301_GUARD_MIN_TE * rx->te_us) {
            // The final LOW merges with the inter-frame guard on real RF edges.
            if(rx->bit_count == 65) {
                append_bit(rx, short_high(rx, rx->high_us));
                return finish(rx, frame);
            }
            hcs301_rx_reset(rx);
        } else if(short_high(rx, rx->high_us) && long_low(rx, duration_us)) {
            append_bit(rx, true);
            rx->state = rx->bit_count == 66 ? Hcs301AwaitGuard : Hcs301DataHigh;
        } else if(long_high(rx, rx->high_us) && short_low(rx, duration_us)) {
            append_bit(rx, false);
            rx->state = rx->bit_count == 66 ? Hcs301AwaitGuard : Hcs301DataHigh;
        } else {
            hcs301_rx_reset(rx);
        }
        break;
    case Hcs301AwaitGuard:
        // Also accept interval streams that represent the guard separately.
        if(!level && duration_us >= HCS301_GUARD_MIN_TE * rx->te_us) return finish(rx, frame);
        start_preamble(rx, level, duration_us);
        break;
    default:
        hcs301_rx_reset(rx);
        break;
    }
    return false;
}
