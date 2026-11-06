// SPDX-License-Identifier: GPL-3.0-only
#include "hcs301_rx.h"

#include <stddef.h>
#include <string.h>

// Microchip DS21143C, figures 4-1, 4-2, 9-4, 9-5 and table 9-4.
// Conservative tolerance: this is an envelope detector, not a universal KeeLoq decoder.
static bool near(uint32_t value, uint32_t target) {
    const uint32_t delta = value > target ? value - target : target - value;
    return (uint64_t)delta * 100 <= (uint64_t)target * 30;
}

void hcs301_rx_reset(Hcs301Rx* rx) {
    if(rx) memset(rx, 0, sizeof(*rx));
}

static void start_preamble(Hcs301Rx* rx, bool level, uint32_t duration) {
    hcs301_rx_reset(rx);
    if(level && duration >= 65 && duration <= 660) {
        rx->preamble_count = 1;
        rx->preamble_sum = duration;
        rx->previous_level = true;
    }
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

bool hcs301_rx_feed(Hcs301Rx* rx, bool level, uint32_t duration_us, Hcs301Frame* frame) {
    if(!rx || !frame) return false;
    switch(rx->state) {
    case Hcs301SeekPreamble: {
        if(rx->preamble_count == 0) {
            start_preamble(rx, level, duration_us);
            break;
        }
        const uint32_t te = rx->preamble_sum / rx->preamble_count;
        if(!level && rx->previous_level && rx->preamble_count >= 21 &&
           near(duration_us, 10 * te)) {
            rx->te_us = (uint16_t)te;
            rx->state = Hcs301DataHigh;
        } else if(level != rx->previous_level && near(duration_us, te) &&
                  rx->preamble_count < 25) {
            rx->preamble_count++;
            rx->preamble_sum += duration_us;
            rx->previous_level = level;
        } else {
            start_preamble(rx, level, duration_us);
        }
        break;
    }
    case Hcs301DataHigh:
        if(level && (near(duration_us, rx->te_us) || near(duration_us, 2u * rx->te_us))) {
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
        if(duration_us >= 30u * rx->te_us) {
            // The final LOW merges with the inter-frame guard on real RF edges.
            if(rx->bit_count == 65) {
                append_bit(rx, near(rx->high_us, rx->te_us));
                return finish(rx, frame);
            }
            hcs301_rx_reset(rx);
        } else if(near(rx->high_us, rx->te_us) && near(duration_us, 2u * rx->te_us)) {
            append_bit(rx, true);
            rx->state = rx->bit_count == 66 ? Hcs301AwaitGuard : Hcs301DataHigh;
        } else if(near(rx->high_us, 2u * rx->te_us) && near(duration_us, rx->te_us)) {
            append_bit(rx, false);
            rx->state = rx->bit_count == 66 ? Hcs301AwaitGuard : Hcs301DataHigh;
        } else {
            hcs301_rx_reset(rx);
        }
        break;
    case Hcs301AwaitGuard:
        // Also accept interval streams that represent the guard separately.
        if(!level && duration_us >= 30u * rx->te_us) return finish(rx, frame);
        start_preamble(rx, level, duration_us);
        break;
    default:
        hcs301_rx_reset(rx);
        break;
    }
    return false;
}
