/**
 * @file passport_gauge.h
 * How many chevrons of an airtime gauge are filled.
 *
 * Kept apart from the drawing, with no dependency on the firmware, so that
 * scripts/sillage_host_tests.sh can build it natively: the first version rounded down, and
 * a band at 359 of its 359.5 seconds showed an empty chevron on a real screen.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Get the number of filled chevrons, to the nearest one.
 * An unused band reads as full. A band never reads as empty while something is left, so that
 * a nearly empty one is not taken for an empty one.
 * @param have  what is left
 * @param total what a full gauge stands for
 * @param count number of chevrons of the gauge
 */
static inline uint32_t passport_gauge_chevrons(uint32_t have, uint32_t total, uint32_t count) {
    if(!total || !have || !count) return 0;
    if(have >= total) return count;
    const uint32_t filled = (uint32_t)(((uint64_t)have * count + total / 2) / total);
    return filled ? filled : 1;
}

#ifdef __cplusplus
}
#endif
