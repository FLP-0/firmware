// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** HCS301 wire order, LSB first. The hopping block is never decrypted. */
typedef struct {
    uint32_t hopping_opaque;
    uint32_t serial;
    uint8_t button;
    bool battery_low;
    bool repeat;
    uint16_t te_us;
} Hcs301Frame;

typedef enum {
    Hcs301SeekPreamble,
    Hcs301DataHigh,
    Hcs301DataLow,
    Hcs301AwaitGuard,
} Hcs301RxState;

typedef struct {
    Hcs301RxState state;
    uint32_t preamble_sum;
    uint32_t high_us;
    uint64_t payload;
    uint16_t te_us;
    uint8_t preamble_count;
    uint8_t bit_count;
    uint8_t status;
    bool previous_level;
} Hcs301Rx;

void hcs301_rx_reset(Hcs301Rx* rx);

/**
 * Feed one completed high/low interval, in microseconds.
 * Returns true only for a complete 66-bit envelope followed by a guard.
 * This checks timing/length, not authenticity: this format has no envelope CRC.
 * On false, *frame is unchanged. Reset after any lost interval.
 */
bool hcs301_rx_feed(Hcs301Rx* rx, bool level, uint32_t duration_us, Hcs301Frame* frame);
