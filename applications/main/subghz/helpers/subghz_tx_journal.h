#pragma once

#include <stdint.h>

/**
 * Append one line to the transmit journal on the SD card, for an audit of your own hardware.
 * Only called when the TX Journal setting is on.
 *
 * @param frequency Frequency in Hz
 * @param duration_ms Time the radio was in TX, 0 for a refused transmission
 * @param result What happened
 */
void subghz_tx_journal_add(uint32_t frequency, uint32_t duration_ms, const char* result);
