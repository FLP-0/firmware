/**
 * @file rf_policy.h
 * Sillage transmit policy for the European Union.
 *
 * Decides whether the Sub-GHz radio may transmit, from the frequency the chip
 * is really tuned to and the airtime already used in the last hour.
 * Limits come from the annex of Decision 2006/771/EC as replaced by Commission
 * Implementing Decision (EU) 2025/105: bands 44b and 48.
 *
 * This file has no dependency on the firmware, so it also builds natively for
 * the host tests in lib/subghz/rf_policy/tests.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Length of the sliding observation window, in minutes */
#define RF_POLICY_WINDOW_MINUTES 60U

/** One slot more than the window, so airtime is never forgotten before 60 minutes */
#define RF_POLICY_SLOT_COUNT (RF_POLICY_WINDOW_MINUTES + 1U)

/** Number of bands the radio may transmit in */
#define RF_POLICY_BAND_COUNT 2U

/**
 * Airtime kept out of each budget. The HAL ends a signal when the budget ends, and the chip
 * then stays in TX until the application stops it: applications poll every 100 to 333 ms.
 */
#define RF_POLICY_STOP_MARGIN_MS 500U

/**
 * Distance a carrier must keep from the edges of a band, because a signal is wider than its
 * carrier. Half of a 25 kHz channel: the 69 LPD433 channels fit, from 433.075 to 434.775 MHz.
 */
#define RF_POLICY_EDGE_MARGIN_HZ 12500U

/** Size of a CC1101 PA table */
#define RF_POLICY_PATABLE_SIZE 8U

/** Quartz of the CC1101 and divider of its frequency word: it tunes in steps of their ratio */
#define RF_POLICY_CC1101_QUARTZ_HZ 26000000U
#define RF_POLICY_CC1101_FDIV      0x10000U

typedef enum {
    RfPolicyVerdictAllowed,
    RfPolicyVerdictBlockedBand, /**< Frequency outside the permitted bands */
    RfPolicyVerdictBlockedBudget, /**< Airtime budget of the band is used up */
    RfPolicyVerdictBlockedExternal, /**< External radio module: receive only */
    RfPolicyVerdictBlockedDynamic, /**< Rolling code protocol: receive only */
    RfPolicyVerdictBlockedEdge, /**< Inside a band, but too close to its edge */
} RfPolicyVerdict;

typedef struct {
    uint32_t start_hz;
    uint32_t end_hz;
    uint16_t duty_permille; /**< Airtime limit, in thousandths of the window */
    const char* name;
} RfPolicyBand;

typedef struct {
    uint32_t used_ms[RF_POLICY_SLOT_COUNT]; /**< Airtime per minute slot */
    uint32_t cursor_ms; /**< Start time of the current slot */
    uint8_t head; /**< Index of the current slot */
    bool started; /**< False until the first time source reading */
} RfPolicyBudget;

typedef struct {
    RfPolicyBudget budget[RF_POLICY_BAND_COUNT];
} RfPolicy;

/** A transmission the chip may be in the middle of */
typedef struct {
    bool open; /**< The chip may be transmitting since charged_ms */
    uint32_t frequency_hz; /**< Frequency the chip was tuned to when it was admitted */
    uint32_t charged_ms; /**< Time up to which its airtime is already charged */
} RfPolicyTx;

/** Airtime record that fits two RTC backup registers, so that it survives a restart */
typedef struct {
    uint32_t time_s; /**< RTC time of the record */
    uint32_t used; /**< Airtime per band in tenths of a second, and a check byte */
} RfPolicySnapshot;

/** Clear all recorded airtime */
void rf_policy_reset(RfPolicy* policy);

/** Get a permitted band by index, or NULL when the index is out of range */
const RfPolicyBand* rf_policy_band_get(size_t index);

/** Get the permitted band holding a frequency, or NULL when there is none */
const RfPolicyBand* rf_policy_band_find(uint32_t frequency_hz);

/** Get the airtime allowed in a band over one window: its legal limit, less the stop margin */
uint32_t rf_policy_band_budget_ms(const RfPolicyBand* band);

/** Get the airtime used in a band over the last window */
uint32_t rf_policy_used_ms(RfPolicy* policy, const RfPolicyBand* band, uint32_t now_ms);

/** Get the airtime left in a band over the last window */
uint32_t rf_policy_remaining_ms(RfPolicy* policy, const RfPolicyBand* band, uint32_t now_ms);

/**
 * Get the time to wait before a band has airtime again.
 * @return 0 when the band has airtime left, otherwise the wait in milliseconds
 */
uint32_t rf_policy_wait_ms(RfPolicy* policy, const RfPolicyBand* band, uint32_t now_ms);

/** Decide whether the radio may start transmitting on a frequency */
RfPolicyVerdict rf_policy_check(RfPolicy* policy, uint32_t frequency_hz, uint32_t now_ms);

/** Record airtime in the band holding a frequency */
void rf_policy_charge(
    RfPolicy* policy,
    uint32_t frequency_hz,
    uint32_t duration_ms,
    uint32_t now_ms);

/**
 * Get the frequency a CC1101 really tunes to when asked for one.
 * Its synthesizer moves in steps of 26 MHz / 65536, about 397 Hz, and rounds down: a request
 * just above a limit can land below it.
 */
uint32_t rf_policy_tuned_hz(uint32_t frequency_hz);

/** Charge the airtime of an open transmission up to now. Does nothing when none is open */
void rf_policy_tx_settle(RfPolicy* policy, RfPolicyTx* tx, uint32_t now_ms);

/**
 * Admit a transmission on the frequency the chip is tuned to.
 * An open transmission stays admitted only while the chip is tuned where it was admitted,
 * and only when the chip is not keyed again: arming the signal of a carrier that is already
 * on is the same transmission. Keyed again, or tuned elsewhere, it is judged like a new one:
 * the chip may have gone idle on its own since, and been tuned to another frequency.
 * A refusal leaves an open transmission open. The chip may still be transmitting, so its
 * airtime stays charged until rf_policy_tx_close().
 * @param tuned_hz frequency read back from the chip
 * @param keying   true when the chip is about to be switched to transmit
 */
RfPolicyVerdict rf_policy_tx_open(
    RfPolicy* policy,
    RfPolicyTx* tx,
    uint32_t tuned_hz,
    uint32_t now_ms,
    bool keying);

/** Charge an open transmission up to now and end it. Does nothing when none is open */
void rf_policy_tx_close(RfPolicy* policy, RfPolicyTx* tx, uint32_t now_ms);

/** Write down the airtime used in each band over the last window, rounded up */
void rf_policy_snapshot_save(
    RfPolicy* policy,
    uint32_t now_ms,
    uint32_t rtc_s,
    RfPolicySnapshot* snapshot);

/**
 * Add the airtime of a saved record to a policy that was just reset.
 * All of it counts as used when the record was saved, or now if the clock went back.
 * @return true when airtime that still counts was restored, false for an invalid or
 *         expired record, or registers that were cleared
 */
bool rf_policy_snapshot_restore(
    RfPolicy* policy,
    const RfPolicySnapshot* snapshot,
    uint32_t now_ms,
    uint32_t rtc_s);

/** Check that a value is on the list of permitted PA table settings */
bool rf_policy_pa_value_is_allowed(uint8_t value);

/**
 * Replace any PA table value that is not on the permitted list.
 * @param[in, out] patable PA table to clean up
 * @return true when the table was changed
 */
bool rf_policy_patable_sanitize(uint8_t patable[RF_POLICY_PATABLE_SIZE]);

/**
 * Filter one register write of a radio preset. A preset comes from a file as often as from
 * the firmware, and it must only configure the chip:
 * - only the configuration registers, up to TEST0, may be written. Above them are the
 *   command strobes, which key the chip at once, the PA table, which loads through
 *   rf_policy_patable_sanitize(), and the FIFO. The read and burst bits belong to none of them
 * - in MCSM1, "transmit once a packet is received" becomes "idle": it keys the chip from
 *   receive, on any frequency and outside the airtime count
 * Kept in the header so that a radio driver built as a plugin can use it too.
 * @param reg address byte of the write, as the preset holds it
 * @param[in, out] value value to write, changed when it has to be
 * @return true when the write may go to the chip
 */
static inline bool rf_policy_preset_reg_filter(uint8_t reg, uint8_t* value) {
    if(reg > 0x2EU) return false;
    if(reg == 0x17U && (*value & 0x0CU) == 0x08U) *value &= (uint8_t)~0x0CU;
    return true;
}

/** Get a short description of a verdict, for user messages */
const char* rf_policy_verdict_get_text(RfPolicyVerdict verdict);

#ifdef __cplusplus
}
#endif
