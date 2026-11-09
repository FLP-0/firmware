#include "rf_policy.h"

#include <string.h>

#define RF_POLICY_SLOT_MS   60000U
#define RF_POLICY_WINDOW_MS (RF_POLICY_WINDOW_MINUTES * RF_POLICY_SLOT_MS)

// A snapshot holds 12 bits per band. It saturates at 409.5 s, above both budgets, so a
// band that was used up still reads as used up
#define RF_POLICY_SNAPSHOT_BAND_BITS 12U
#define RF_POLICY_SNAPSHOT_BAND_MAX  ((1U << RF_POLICY_SNAPSHOT_BAND_BITS) - 1U)
#define RF_POLICY_SNAPSHOT_UNIT_MS   100U
#define RF_POLICY_SNAPSHOT_USED_MASK 0x00FFFFFFU
#define RF_POLICY_SNAPSHOT_CHECK_POS 24U

// PA value used in place of one that is not on the permitted list: 0 dBm
#define RF_POLICY_PA_FALLBACK 0x50U

// Implementing Decision (EU) 2025/105, annex, bands 44b and 48. Both bands also limit
// e.r.p. to 10 mW and 25 mW. The firmware cannot measure e.r.p., so it only keeps the PA
// values of the stock presets, whose radiated power depends on the board and its antenna.
// The 868 MHz edges stay inside 868-868.6 MHz, as in the stock EU region table.
static const RfPolicyBand rf_policy_bands[RF_POLICY_BAND_COUNT] = {
    {.start_hz = 433050000, .end_hz = 434790000, .duty_permille = 100, .name = "433 MHz"},
    {.start_hz = 868150000, .end_hz = 868550000, .duty_permille = 10, .name = "868 MHz"},
};

// Values listed for the CC1101 in lib/subghz/devices/cc1101_configs.c, from 12 dBm
// down to -30 dBm. None of them goes above what the stock presets use.
static const uint8_t rf_policy_pa_values[] = {
    0x00, // Off, needed for the low level of OOK
    0xC0,
    0xC5,
    0xCD,
    0x86,
    0x50,
    0x37,
    0x26,
    0x1D,
    0x17,
    0x03, // OOK table
    0xC8,
    0x84,
    0x60,
    0x34,
    0x0E,
    0x12, // FSK table, adds to the values above
};

static size_t rf_policy_band_index(const RfPolicyBand* band) {
    return (size_t)(band - rf_policy_bands);
}

static void rf_policy_advance(RfPolicyBudget* budget, uint32_t now_ms) {
    if(!budget->started) {
        budget->cursor_ms = now_ms;
        budget->started = true;
        return;
    }

    // Unsigned difference, stays correct when the millisecond counter wraps
    const uint32_t slots = (now_ms - budget->cursor_ms) / RF_POLICY_SLOT_MS;
    if(!slots) return;

    if(slots >= RF_POLICY_SLOT_COUNT) {
        memset(budget->used_ms, 0, sizeof(budget->used_ms));
        budget->head = 0;
    } else {
        for(uint32_t i = 0; i < slots; i++) {
            budget->head = (uint8_t)((budget->head + 1U) % RF_POLICY_SLOT_COUNT);
            budget->used_ms[budget->head] = 0;
        }
    }
    budget->cursor_ms += slots * RF_POLICY_SLOT_MS;
}

static uint32_t rf_policy_sum(const RfPolicyBudget* budget) {
    uint32_t sum = 0;
    for(size_t i = 0; i < RF_POLICY_SLOT_COUNT; i++) {
        const uint32_t value = budget->used_ms[i];
        sum = (value > UINT32_MAX - sum) ? UINT32_MAX : sum + value;
    }
    return sum;
}

void rf_policy_reset(RfPolicy* policy) {
    memset(policy, 0, sizeof(*policy));
}

const RfPolicyBand* rf_policy_band_get(size_t index) {
    return (index < RF_POLICY_BAND_COUNT) ? &rf_policy_bands[index] : NULL;
}

const RfPolicyBand* rf_policy_band_find(uint32_t frequency_hz) {
    for(size_t i = 0; i < RF_POLICY_BAND_COUNT; i++) {
        const RfPolicyBand* band = &rf_policy_bands[i];
        if(frequency_hz >= band->start_hz && frequency_hz <= band->end_hz) return band;
    }
    return NULL;
}

uint32_t rf_policy_band_budget_ms(const RfPolicyBand* band) {
    return (RF_POLICY_WINDOW_MS / 1000U) * band->duty_permille - RF_POLICY_STOP_MARGIN_MS;
}

uint32_t rf_policy_used_ms(RfPolicy* policy, const RfPolicyBand* band, uint32_t now_ms) {
    RfPolicyBudget* budget = &policy->budget[rf_policy_band_index(band)];
    rf_policy_advance(budget, now_ms);
    return rf_policy_sum(budget);
}

uint32_t rf_policy_remaining_ms(RfPolicy* policy, const RfPolicyBand* band, uint32_t now_ms) {
    const uint32_t used = rf_policy_used_ms(policy, band, now_ms);
    const uint32_t allowed = rf_policy_band_budget_ms(band);
    return (used < allowed) ? allowed - used : 0;
}

uint32_t rf_policy_wait_ms(RfPolicy* policy, const RfPolicyBand* band, uint32_t now_ms) {
    if(rf_policy_remaining_ms(policy, band, now_ms)) return 0;

    const RfPolicyBudget* budget = &policy->budget[rf_policy_band_index(band)];
    const uint32_t allowed = rf_policy_band_budget_ms(band);
    uint32_t used = rf_policy_sum(budget);

    // Walk from the oldest slot until dropping them leaves airtime to spend
    for(uint32_t age = RF_POLICY_SLOT_COUNT - 1U;; age--) {
        const size_t index = (budget->head + RF_POLICY_SLOT_COUNT - age) % RF_POLICY_SLOT_COUNT;
        const uint32_t value = budget->used_ms[index];
        used = (used > value) ? used - value : 0;
        if(used < allowed || age == 0) {
            const uint32_t slots_to_go = RF_POLICY_SLOT_COUNT - age;
            return slots_to_go * RF_POLICY_SLOT_MS - (now_ms - budget->cursor_ms);
        }
    }
}

RfPolicyVerdict rf_policy_check(RfPolicy* policy, uint32_t frequency_hz, uint32_t now_ms) {
    const RfPolicyBand* band = rf_policy_band_find(frequency_hz);
    if(!band) return RfPolicyVerdictBlockedBand;
    if(frequency_hz - band->start_hz < RF_POLICY_EDGE_MARGIN_HZ ||
       band->end_hz - frequency_hz < RF_POLICY_EDGE_MARGIN_HZ) {
        return RfPolicyVerdictBlockedEdge;
    }
    if(!rf_policy_remaining_ms(policy, band, now_ms)) return RfPolicyVerdictBlockedBudget;
    return RfPolicyVerdictAllowed;
}

void rf_policy_charge(
    RfPolicy* policy,
    uint32_t frequency_hz,
    uint32_t duration_ms,
    uint32_t now_ms) {
    const RfPolicyBand* band = rf_policy_band_find(frequency_hz);
    if(!band) return;

    RfPolicyBudget* budget = &policy->budget[rf_policy_band_index(band)];
    rf_policy_advance(budget, now_ms);

    uint32_t* slot = &budget->used_ms[budget->head];
    *slot = (duration_ms > UINT32_MAX - *slot) ? UINT32_MAX : *slot + duration_ms;
}

uint32_t rf_policy_tuned_hz(uint32_t frequency_hz) {
    // Same arithmetic as cc1101_set_frequency(), which truncates twice
    const uint64_t word =
        (uint64_t)frequency_hz * RF_POLICY_CC1101_FDIV / RF_POLICY_CC1101_QUARTZ_HZ;
    return (uint32_t)(word * RF_POLICY_CC1101_QUARTZ_HZ / RF_POLICY_CC1101_FDIV);
}

void rf_policy_tx_settle(RfPolicy* policy, RfPolicyTx* tx, uint32_t now_ms) {
    if(!tx->open) return;

    // Unsigned difference, stays correct when the millisecond counter wraps
    rf_policy_charge(policy, tx->frequency_hz, now_ms - tx->charged_ms, now_ms);
    tx->charged_ms = now_ms;
}

RfPolicyVerdict rf_policy_tx_open(
    RfPolicy* policy,
    RfPolicyTx* tx,
    uint32_t tuned_hz,
    uint32_t now_ms,
    bool keying) {
    if(tx->open && !keying && tx->frequency_hz == tuned_hz) return RfPolicyVerdictAllowed;

    // What is already open is charged where it was admitted, before anything changes
    rf_policy_tx_settle(policy, tx, now_ms);

    const RfPolicyVerdict verdict = rf_policy_check(policy, tuned_hz, now_ms);
    if(verdict == RfPolicyVerdictAllowed) {
        tx->open = true;
        tx->frequency_hz = tuned_hz;
        tx->charged_ms = now_ms;
    }
    return verdict;
}

void rf_policy_tx_close(RfPolicy* policy, RfPolicyTx* tx, uint32_t now_ms) {
    rf_policy_tx_settle(policy, tx, now_ms);
    tx->open = false;
}

static uint32_t rf_policy_snapshot_check(uint32_t time_s, uint32_t used) {
    // The seed keeps cleared registers from passing as a valid record
    uint32_t check = 0xA5U;
    for(size_t shift = 0; shift < 32; shift += 8) {
        check ^= (time_s >> shift) ^ (used >> shift);
    }
    return check & 0xFFU;
}

void rf_policy_snapshot_save(
    RfPolicy* policy,
    uint32_t now_ms,
    uint32_t rtc_s,
    RfPolicySnapshot* snapshot) {
    uint32_t used = 0;
    for(size_t i = 0; i < RF_POLICY_BAND_COUNT; i++) {
        const uint32_t used_ms = rf_policy_used_ms(policy, &rf_policy_bands[i], now_ms);
        uint32_t units = used_ms / RF_POLICY_SNAPSHOT_UNIT_MS;
        if(used_ms % RF_POLICY_SNAPSHOT_UNIT_MS) units++;
        if(units > RF_POLICY_SNAPSHOT_BAND_MAX) units = RF_POLICY_SNAPSHOT_BAND_MAX;
        used |= units << (i * RF_POLICY_SNAPSHOT_BAND_BITS);
    }
    snapshot->time_s = rtc_s;
    snapshot->used = used |
                     (rf_policy_snapshot_check(rtc_s, used) << RF_POLICY_SNAPSHOT_CHECK_POS);
}

bool rf_policy_snapshot_restore(
    RfPolicy* policy,
    const RfPolicySnapshot* snapshot,
    uint32_t now_ms,
    uint32_t rtc_s) {
    const uint32_t used = snapshot->used & RF_POLICY_SNAPSHOT_USED_MASK;
    const uint32_t check = snapshot->used >> RF_POLICY_SNAPSHOT_CHECK_POS;
    if(check != rf_policy_snapshot_check(snapshot->time_s, used)) return false;

    // A clock set back gives no proof that time went by
    const uint32_t age_s = (rtc_s > snapshot->time_s) ? rtc_s - snapshot->time_s : 0;
    if(age_s >= RF_POLICY_WINDOW_MS / 1000U) return false;

    // Rounded down, so the airtime stays on record for more than a full window
    const uint32_t age_slots = age_s / (RF_POLICY_SLOT_MS / 1000U);
    for(size_t i = 0; i < RF_POLICY_BAND_COUNT; i++) {
        RfPolicyBudget* budget = &policy->budget[i];
        rf_policy_advance(budget, now_ms);
        const uint32_t units = (used >> (i * RF_POLICY_SNAPSHOT_BAND_BITS)) &
                               RF_POLICY_SNAPSHOT_BAND_MAX;
        const size_t slot =
            (budget->head + RF_POLICY_SLOT_COUNT - age_slots) % RF_POLICY_SLOT_COUNT;
        budget->used_ms[slot] = units * RF_POLICY_SNAPSHOT_UNIT_MS;
    }
    return true;
}

bool rf_policy_pa_value_is_allowed(uint8_t value) {
    for(size_t i = 0; i < sizeof(rf_policy_pa_values); i++) {
        if(rf_policy_pa_values[i] == value) return true;
    }
    return false;
}

bool rf_policy_patable_sanitize(uint8_t patable[RF_POLICY_PATABLE_SIZE]) {
    bool changed = false;
    for(size_t i = 0; i < RF_POLICY_PATABLE_SIZE; i++) {
        if(!rf_policy_pa_value_is_allowed(patable[i])) {
            patable[i] = RF_POLICY_PA_FALLBACK;
            changed = true;
        }
    }
    return changed;
}

const char* rf_policy_verdict_get_text(RfPolicyVerdict verdict) {
    switch(verdict) {
    case RfPolicyVerdictAllowed:
        return "Allowed";
    case RfPolicyVerdictBlockedBand:
        return "Outside EU bands";
    case RfPolicyVerdictBlockedBudget:
        return "Airtime used up";
    case RfPolicyVerdictBlockedExternal:
        return "External radio:\nreceive only";
    case RfPolicyVerdictBlockedDynamic:
        return "Rolling code:\nreceive only";
    case RfPolicyVerdictBlockedEdge:
        return "Too close to\nband edge";
    }
    return "Unknown";
}
