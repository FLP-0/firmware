// Native tests for the transmit policy. Run with scripts/sillage_host_tests.sh
#include "../rf_policy.h"

#include <stdio.h>
#include <string.h>

#define MINUTE_MS 60000U
#define HOUR_MS   (60U * MINUTE_MS)

#define FREQ_433 433920000U
#define FREQ_868 868350000U

// Legal limits of Decision (EU) 2025/105: 10 % and 1 % of one hour, less the stop margin
#define BUDGET_433 (360000U - RF_POLICY_STOP_MARGIN_MS)
#define BUDGET_868 (36000U - RF_POLICY_STOP_MARGIN_MS)

static int failures = 0;
static int checks = 0;

#define CHECK(condition)                                                \
    do {                                                                \
        checks++;                                                       \
        if(!(condition)) {                                              \
            failures++;                                                 \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #condition); \
        }                                                               \
    } while(0)

static void test_band_edges(void) {
    CHECK(rf_policy_band_find(433050000U) != NULL);
    CHECK(rf_policy_band_find(433049999U) == NULL);
    CHECK(rf_policy_band_find(434790000U) != NULL);
    CHECK(rf_policy_band_find(434790001U) == NULL);
    CHECK(rf_policy_band_find(868150000U) != NULL);
    CHECK(rf_policy_band_find(868149999U) == NULL);
    CHECK(rf_policy_band_find(868550000U) != NULL);
    CHECK(rf_policy_band_find(868550001U) == NULL);
}

static void test_edge_margin(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);

    static const uint32_t in_margin[] = {
        433050000U,
        433062499U,
        434777501U,
        434790000U,
        868150000U,
        868162499U,
        868537501U,
        868550000U,
    };
    for(size_t i = 0; i < sizeof(in_margin) / sizeof(in_margin[0]); i++) {
        CHECK(rf_policy_band_find(in_margin[i]) != NULL);
        CHECK(rf_policy_check(&policy, in_margin[i], 0) == RfPolicyVerdictBlockedEdge);
    }

    static const uint32_t past_margin[] = {433062500U, 434777500U, 868162500U, 868537500U};
    for(size_t i = 0; i < sizeof(past_margin) / sizeof(past_margin[0]); i++) {
        CHECK(rf_policy_check(&policy, past_margin[i], 0) == RfPolicyVerdictAllowed);
    }

    static const uint32_t outside[] = {433049999U, 434790001U, 868149999U, 868550001U};
    for(size_t i = 0; i < sizeof(outside) / sizeof(outside[0]); i++) {
        CHECK(rf_policy_check(&policy, outside[i], 0) == RfPolicyVerdictBlockedBand);
    }
}

// What the CC1101 tunes to for a requested frequency: it rounds down
static uint32_t tuned_hz(uint32_t frequency_hz) {
    const uint64_t word = (uint64_t)frequency_hz * 0x10000U / 26000000U;
    return (uint32_t)(word * 26000000U / 0x10000U);
}

static void test_edge_margin_keeps_usual_frequencies(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);

    // The 69 LPD433 channels
    for(uint32_t channel = 0; channel < 69U; channel++) {
        const uint32_t frequency = 433075000U + channel * 25000U;
        CHECK(rf_policy_check(&policy, tuned_hz(frequency), 0) == RfPolicyVerdictAllowed);
    }

    // The default list in lib/subghz/subghz_setting.c
    static const uint32_t usual[] = {
        433220000U,
        433420000U,
        433657070U,
        433889000U,
        433920000U,
        434075000U,
        434176948U,
        434190000U,
        434390000U,
        434420000U,
        434620000U,
        868350000U,
        868400000U,
        868460000U,
    };
    for(size_t i = 0; i < sizeof(usual) / sizeof(usual[0]); i++) {
        CHECK(rf_policy_check(&policy, tuned_hz(usual[i]), 0) == RfPolicyVerdictAllowed);
    }
}

static void test_edge_margin_verdict_and_airtime(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    // Airtime that does reach the radio still counts, whatever the frequency in the band
    rf_policy_charge(&policy, 868545000U, 1000U, 0U);
    CHECK(rf_policy_used_ms(&policy, band, 0U) == 1000U);

    // The edge is the reason given, even with no airtime left
    rf_policy_charge(&policy, FREQ_868, rf_policy_band_budget_ms(band), 0U);
    CHECK(rf_policy_check(&policy, FREQ_868, 0U) == RfPolicyVerdictBlockedBudget);
    CHECK(rf_policy_check(&policy, 868545000U, 0U) == RfPolicyVerdictBlockedEdge);

    CHECK(strcmp(rf_policy_verdict_get_text(RfPolicyVerdictBlockedEdge), "Unknown") != 0);
}

static void test_blocked_frequencies(void) {
    static const uint32_t blocked[] = {
        0U,
        300000000U,
        315000000U, // US garage remotes
        390000000U,
        446000000U, // PMR446
        464000000U,
        868000000U, // Lawful band, but outside the stock EU region table
        869850000U,
        915000000U, // US ISM
        928000000U,
        UINT32_MAX,
    };
    RfPolicy policy;
    rf_policy_reset(&policy);
    for(size_t i = 0; i < sizeof(blocked) / sizeof(blocked[0]); i++) {
        CHECK(rf_policy_check(&policy, blocked[i], 0) == RfPolicyVerdictBlockedBand);
    }
    CHECK(rf_policy_check(&policy, FREQ_433, 0) == RfPolicyVerdictAllowed);
    CHECK(rf_policy_check(&policy, FREQ_868, 0) == RfPolicyVerdictAllowed);
}

static void test_budget_values(void) {
    const RfPolicyBand* band_433 = rf_policy_band_find(FREQ_433);
    const RfPolicyBand* band_868 = rf_policy_band_find(FREQ_868);
    // 10 % and 1 % of one hour
    CHECK(rf_policy_band_budget_ms(band_433) == BUDGET_433);
    CHECK(rf_policy_band_budget_ms(band_868) == BUDGET_868);
    CHECK(rf_policy_band_get(0) == band_433);
    CHECK(rf_policy_band_get(1) == band_868);
    CHECK(rf_policy_band_get(2) == NULL);
}

static void test_budget_runs_out(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    rf_policy_charge(&policy, FREQ_868, BUDGET_868 - 1U, 1000U);
    CHECK(rf_policy_remaining_ms(&policy, band, 1000U) == 1U);
    CHECK(rf_policy_check(&policy, FREQ_868, 1000U) == RfPolicyVerdictAllowed);

    rf_policy_charge(&policy, FREQ_868, 1U, 1000U);
    CHECK(rf_policy_remaining_ms(&policy, band, 1000U) == 0U);
    CHECK(rf_policy_check(&policy, FREQ_868, 1000U) == RfPolicyVerdictBlockedBudget);

    // Overuse from a transmission that ran past its allowance stays counted
    rf_policy_charge(&policy, FREQ_868, 500U, 1000U);
    CHECK(rf_policy_used_ms(&policy, band, 1000U) == BUDGET_868 + 500U);
    CHECK(rf_policy_remaining_ms(&policy, band, 1000U) == 0U);
}

static void test_bands_are_independent(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    rf_policy_charge(&policy, FREQ_868, BUDGET_868, 0);
    CHECK(rf_policy_check(&policy, FREQ_868, 0) == RfPolicyVerdictBlockedBudget);
    CHECK(rf_policy_check(&policy, FREQ_433, 0) == RfPolicyVerdictAllowed);
    CHECK(rf_policy_used_ms(&policy, rf_policy_band_find(FREQ_433), 0) == 0U);
}

static void test_never_forgets_within_the_hour(void) {
    // Airtime must stay counted for 60 full minutes, wherever it falls in a slot
    static const uint32_t offsets[] = {0U, 1U, 30000U, 59999U};
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    for(size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); i++) {
        RfPolicy policy;
        rf_policy_reset(&policy);
        rf_policy_used_ms(&policy, band, 0U);
        rf_policy_charge(&policy, FREQ_868, BUDGET_868, offsets[i]);

        for(uint32_t t = offsets[i]; t < offsets[i] + HOUR_MS; t += 7001U) {
            CHECK(rf_policy_check(&policy, FREQ_868, t) == RfPolicyVerdictBlockedBudget);
        }
        CHECK(
            rf_policy_check(&policy, FREQ_868, offsets[i] + HOUR_MS - 1U) ==
            RfPolicyVerdictBlockedBudget);
    }
}

static void test_budget_recovers(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    rf_policy_charge(&policy, FREQ_868, BUDGET_868, 0);
    CHECK(rf_policy_check(&policy, FREQ_868, HOUR_MS + MINUTE_MS) == RfPolicyVerdictAllowed);
    CHECK(rf_policy_remaining_ms(&policy, band, HOUR_MS + MINUTE_MS) == BUDGET_868);
}

static void test_budget_recovers_slot_by_slot(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    rf_policy_charge(&policy, FREQ_868, 18000U, 0);
    rf_policy_charge(&policy, FREQ_868, 18000U, 30U * MINUTE_MS);
    CHECK(rf_policy_remaining_ms(&policy, band, 30U * MINUTE_MS) == 0U);

    // The first half leaves the window, the second half stays counted
    CHECK(rf_policy_remaining_ms(&policy, band, 61U * MINUTE_MS) == BUDGET_868 - 18000U);
    CHECK(rf_policy_remaining_ms(&policy, band, 91U * MINUTE_MS) == BUDGET_868);
}

static void test_wait_time(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    CHECK(rf_policy_wait_ms(&policy, band, 0U) == 0U);

    rf_policy_charge(&policy, FREQ_868, BUDGET_868, 0U);
    const uint32_t wait = rf_policy_wait_ms(&policy, band, 10U * MINUTE_MS);
    CHECK(wait == 51U * MINUTE_MS);

    // The promised time must be exact: blocked just before, free right after
    const uint32_t ready = 10U * MINUTE_MS + wait;
    CHECK(rf_policy_check(&policy, FREQ_868, ready - 1U) == RfPolicyVerdictBlockedBudget);
    CHECK(rf_policy_check(&policy, FREQ_868, ready) == RfPolicyVerdictAllowed);
}

static void test_wait_time_uses_the_oldest_slot_that_frees_airtime(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    rf_policy_charge(&policy, FREQ_868, 1000U, 0U);
    rf_policy_charge(&policy, FREQ_868, 35000U, 20U * MINUTE_MS);

    // Dropping the first slot frees 1 s, which is enough to transmit again
    CHECK(rf_policy_wait_ms(&policy, band, 20U * MINUTE_MS) == 41U * MINUTE_MS);
}

static void test_counter_wrap(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    const uint32_t before_wrap = UINT32_MAX - 1000U;
    rf_policy_used_ms(&policy, band, before_wrap);
    rf_policy_charge(&policy, FREQ_868, BUDGET_868, before_wrap);

    // Still blocked right after the millisecond counter wraps around
    CHECK(rf_policy_check(&policy, FREQ_868, 5000U) == RfPolicyVerdictBlockedBudget);
    // And free again an hour later, on the other side of the wrap
    CHECK(rf_policy_check(&policy, FREQ_868, HOUR_MS + MINUTE_MS) == RfPolicyVerdictAllowed);
}

static void test_long_idle_clears_everything(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_433);
    rf_policy_charge(&policy, FREQ_433, BUDGET_433, 0U);
    CHECK(rf_policy_used_ms(&policy, band, 5U * HOUR_MS) == 0U);
}

static void test_charge_saturates(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);
    rf_policy_charge(&policy, FREQ_868, UINT32_MAX, 0U);
    rf_policy_charge(&policy, FREQ_868, UINT32_MAX, 0U);
    rf_policy_charge(&policy, FREQ_868, UINT32_MAX, MINUTE_MS);
    CHECK(rf_policy_used_ms(&policy, band, MINUTE_MS) == UINT32_MAX);
    CHECK(rf_policy_remaining_ms(&policy, band, MINUTE_MS) == 0U);
}

static void test_charge_outside_bands_is_ignored(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);
    rf_policy_charge(&policy, 315000000U, 1000U, 0U);
    CHECK(rf_policy_used_ms(&policy, rf_policy_band_find(FREQ_433), 0U) == 0U);
    CHECK(rf_policy_used_ms(&policy, rf_policy_band_find(FREQ_868), 0U) == 0U);
}

static void test_snapshot_round_trip(void) {
    RfPolicy before;
    RfPolicy after;
    RfPolicySnapshot snapshot;
    const RfPolicyBand* band_433 = rf_policy_band_find(FREQ_433);
    const RfPolicyBand* band_868 = rf_policy_band_find(FREQ_868);

    rf_policy_reset(&before);
    rf_policy_charge(&before, FREQ_433, 100050U, 5000U);
    rf_policy_charge(&before, FREQ_868, 7000U, 5000U);
    rf_policy_snapshot_save(&before, 5000U, 1000000U, &snapshot);

    // The tick counter starts over after a restart
    rf_policy_reset(&after);
    CHECK(rf_policy_snapshot_restore(&after, &snapshot, 0U, 1000010U));
    CHECK(rf_policy_used_ms(&after, band_433, 0U) == 100100U); // Rounded up
    CHECK(rf_policy_used_ms(&after, band_868, 0U) == 7000U);
}

static void test_snapshot_cleared_registers(void) {
    RfPolicy policy;
    const RfPolicySnapshot cleared = {0};

    rf_policy_reset(&policy);
    CHECK(!rf_policy_snapshot_restore(&policy, &cleared, 0U, 1000000U));
    CHECK(!rf_policy_snapshot_restore(&policy, &cleared, 0U, 10U));
    CHECK(rf_policy_remaining_ms(&policy, rf_policy_band_find(FREQ_433), 0U) == BUDGET_433);
}

static void test_snapshot_detects_corruption(void) {
    RfPolicy policy;
    RfPolicySnapshot snapshot;
    RfPolicySnapshot damaged;

    rf_policy_reset(&policy);
    rf_policy_charge(&policy, FREQ_868, 7000U, 0U);
    rf_policy_snapshot_save(&policy, 0U, 1000000U, &snapshot);

    damaged = snapshot;
    damaged.used ^= 1U;
    rf_policy_reset(&policy);
    CHECK(!rf_policy_snapshot_restore(&policy, &damaged, 0U, 1000000U));

    damaged = snapshot;
    damaged.time_s ^= 0x100U;
    CHECK(!rf_policy_snapshot_restore(&policy, &damaged, 0U, 1000000U));
}

static void test_snapshot_keeps_a_used_up_band_refused(void) {
    RfPolicy policy;
    RfPolicySnapshot snapshot;

    rf_policy_reset(&policy);
    rf_policy_charge(&policy, FREQ_433, BUDGET_433, 0U);
    rf_policy_charge(&policy, FREQ_868, UINT32_MAX, 0U);
    rf_policy_snapshot_save(&policy, 0U, 1000000U, &snapshot);

    rf_policy_reset(&policy);
    CHECK(rf_policy_snapshot_restore(&policy, &snapshot, 0U, 1000060U));
    CHECK(rf_policy_check(&policy, FREQ_433, 0U) == RfPolicyVerdictBlockedBudget);
    CHECK(rf_policy_check(&policy, FREQ_868, 0U) == RfPolicyVerdictBlockedBudget);
}

static void test_snapshot_never_forgets_within_the_hour(void) {
    RfPolicy policy;
    RfPolicySnapshot snapshot;
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    rf_policy_reset(&policy);
    rf_policy_charge(&policy, FREQ_868, 7000U, 0U);
    rf_policy_snapshot_save(&policy, 0U, 1000000U, &snapshot);

    // Restart 59 min 59 s after the record: it must last until the hour has passed
    rf_policy_reset(&policy);
    CHECK(rf_policy_snapshot_restore(&policy, &snapshot, 0U, 1000000U + 3599U));
    CHECK(rf_policy_used_ms(&policy, band, 0U) == 7000U);
    CHECK(rf_policy_used_ms(&policy, band, 1000U) == 7000U);

    // Restart 30 min after the record: still there 30 min later, gone once the slot ends
    rf_policy_reset(&policy);
    CHECK(rf_policy_snapshot_restore(&policy, &snapshot, 0U, 1000000U + 1800U));
    CHECK(rf_policy_used_ms(&policy, band, 30U * MINUTE_MS - 1U) == 7000U);
    CHECK(rf_policy_used_ms(&policy, band, 31U * MINUTE_MS) == 0U);
}

static void test_snapshot_expires(void) {
    RfPolicy policy;
    RfPolicySnapshot snapshot;

    rf_policy_reset(&policy);
    rf_policy_charge(&policy, FREQ_433, BUDGET_433, 0U);
    rf_policy_snapshot_save(&policy, 0U, 1000000U, &snapshot);

    rf_policy_reset(&policy);
    CHECK(!rf_policy_snapshot_restore(&policy, &snapshot, 0U, 1000000U + 3600U));
    CHECK(rf_policy_check(&policy, FREQ_433, 0U) == RfPolicyVerdictAllowed);
}

static void test_snapshot_clock_set_back(void) {
    RfPolicy policy;
    RfPolicySnapshot snapshot;
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    rf_policy_reset(&policy);
    rf_policy_charge(&policy, FREQ_868, 7000U, 0U);
    rf_policy_snapshot_save(&policy, 0U, 1000000U, &snapshot);

    rf_policy_reset(&policy);
    CHECK(rf_policy_snapshot_restore(&policy, &snapshot, 0U, 500000U));
    CHECK(rf_policy_used_ms(&policy, band, 60U * MINUTE_MS) == 7000U);
}

static void test_pa_values(void) {
    // Every value the stock presets and the TX Power setting can load
    static const uint8_t stock[] = {
        0x00, 0xC0, 0xCD, 0x86, 0x50, 0x26, 0x1D, 0x17, 0x03, 0xC8, 0x84, 0x60, 0x34, 0x0E, 0x12};
    for(size_t i = 0; i < sizeof(stock); i++) {
        CHECK(rf_policy_pa_value_is_allowed(stock[i]));
    }
    CHECK(!rf_policy_pa_value_is_allowed(0xFF));
    CHECK(!rf_policy_pa_value_is_allowed(0xC1));

    uint8_t clean[RF_POLICY_PATABLE_SIZE] = {0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    uint8_t expected[RF_POLICY_PATABLE_SIZE];
    memcpy(expected, clean, sizeof(expected));
    CHECK(!rf_policy_patable_sanitize(clean));
    CHECK(memcmp(clean, expected, sizeof(expected)) == 0);

    uint8_t dirty[RF_POLICY_PATABLE_SIZE] = {0x00, 0xFF, 0xC0, 0xC1, 0x00, 0x00, 0x00, 0x00};
    CHECK(rf_policy_patable_sanitize(dirty));
    CHECK(dirty[0] == 0x00);
    CHECK(dirty[1] == 0x50);
    CHECK(dirty[2] == 0xC0);
    CHECK(dirty[3] == 0x50);
}

static void test_verdict_text(void) {
    CHECK(strcmp(rf_policy_verdict_get_text(RfPolicyVerdictBlockedBand), "Allowed") != 0);
    CHECK(strcmp(rf_policy_verdict_get_text(RfPolicyVerdictAllowed), "Allowed") == 0);
    CHECK(strcmp(rf_policy_verdict_get_text((RfPolicyVerdict)99), "Unknown") == 0);
}

// Written out again on purpose: tuned_hz() above is the reference this module is held to
static void test_tuned_frequency(void) {
    CHECK(rf_policy_tuned_hz(433920000U) == 433919830U);
    CHECK(rf_policy_tuned_hz(868350000U) == 868349853U);
    CHECK(rf_policy_tuned_hz(315000000U) == 314999664U);

    // The chip only ever rounds down: by less than one step of 26 MHz / 65536, about 396.7 Hz,
    // and the result is itself cut to a whole number of hertz
    for(uint32_t frequency = 300000000U; frequency < 928000000U; frequency += 99991U) {
        const uint32_t tuned = rf_policy_tuned_hz(frequency);
        CHECK(tuned == tuned_hz(frequency));
        CHECK(tuned <= frequency);
        CHECK(frequency - tuned <= 397U);
    }
}

// Asking whether a frequency may transmit and transmitting on it must agree: both have to
// judge where the chip lands. 868.1625 MHz is the lowest carrier the margin allows, but the
// chip lands 300 Hz below it, inside the margin, and so do the 97 Hz above
static void test_tuned_frequency_at_the_margins(void) {
    RfPolicy policy;
    rf_policy_reset(&policy);

    CHECK(rf_policy_tuned_hz(868162500U) == 868162200U);
    for(uint32_t frequency = 868162500U; frequency < 868162598U; frequency++) {
        CHECK(rf_policy_check(&policy, frequency, 0) == RfPolicyVerdictAllowed);
        CHECK(
            rf_policy_check(&policy, rf_policy_tuned_hz(frequency), 0) ==
            RfPolicyVerdictBlockedEdge);
    }
    CHECK(rf_policy_check(&policy, rf_policy_tuned_hz(868162598U), 0) == RfPolicyVerdictAllowed);

    // 433.0625 MHz is a whole number of steps, and rounding down only helps at an upper limit
    CHECK(rf_policy_tuned_hz(433062500U) == 433062500U);
    CHECK(rf_policy_check(&policy, rf_policy_tuned_hz(433062500U), 0) == RfPolicyVerdictAllowed);
    CHECK(rf_policy_check(&policy, rf_policy_tuned_hz(434777500U), 0) == RfPolicyVerdictAllowed);
    CHECK(rf_policy_check(&policy, rf_policy_tuned_hz(868537500U), 0) == RfPolicyVerdictAllowed);

    // Rounding never lets in a request that is past an upper limit by a full step or more
    CHECK(
        rf_policy_check(&policy, rf_policy_tuned_hz(434777500U + 397U), 0) ==
        RfPolicyVerdictBlockedEdge);
    CHECK(
        rf_policy_check(&policy, rf_policy_tuned_hz(868537500U + 397U), 0) ==
        RfPolicyVerdictBlockedEdge);
}

static void test_tx_arming_an_open_carrier_is_the_same_transmission(void) {
    RfPolicy policy;
    RfPolicyTx tx = {0};
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_433);

    // set_tx keys the chip, start_async_tx then arms the signal on the same frequency
    CHECK(rf_policy_tx_open(&policy, &tx, FREQ_433, 1000U, true) == RfPolicyVerdictAllowed);
    CHECK(tx.open);
    CHECK(tx.frequency_hz == FREQ_433);
    CHECK(rf_policy_tx_open(&policy, &tx, FREQ_433, 1004U, false) == RfPolicyVerdictAllowed);
    CHECK(tx.open);
    CHECK(tx.charged_ms == 1000U);

    // The airtime runs from the first admission, and is charged once
    rf_policy_tx_close(&policy, &tx, 3000U);
    CHECK(!tx.open);
    CHECK(rf_policy_used_ms(&policy, band, 3000U) == 2000U);
    rf_policy_tx_close(&policy, &tx, 9000U);
    rf_policy_tx_settle(&policy, &tx, 9500U);
    CHECK(rf_policy_used_ms(&policy, band, 9500U) == 2000U);
}

// The chip goes idle on its own at the end of a packet. Tuned elsewhere and keyed again
// without a call that ends the transmission, it used to be let through unchecked
static void test_tx_open_is_judged_again_when_retuned(void) {
    static const uint32_t refused[] = {315000000U, 433049999U, 868800000U, 915000000U};
    static const uint32_t at_edge[] = {433055000U, 434785000U, 868155000U, 868545000U};

    for(int keying = 0; keying <= 1; keying++) {
        RfPolicy policy;
        RfPolicyTx tx = {0};
        rf_policy_reset(&policy);
        const RfPolicyBand* band = rf_policy_band_find(FREQ_433);

        CHECK(rf_policy_tx_open(&policy, &tx, FREQ_433, 0U, true) == RfPolicyVerdictAllowed);
        for(size_t i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
            CHECK(
                rf_policy_tx_open(&policy, &tx, refused[i], 10U, keying) ==
                RfPolicyVerdictBlockedBand);
        }
        for(size_t i = 0; i < sizeof(at_edge) / sizeof(at_edge[0]); i++) {
            CHECK(
                rf_policy_tx_open(&policy, &tx, at_edge[i], 10U, keying) ==
                RfPolicyVerdictBlockedEdge);
        }

        // A refusal ends nothing: the chip may still be on the air where it was admitted
        CHECK(tx.open);
        CHECK(tx.frequency_hz == FREQ_433);
        rf_policy_tx_close(&policy, &tx, 500U);
        CHECK(rf_policy_used_ms(&policy, band, 500U) == 500U);
    }
}

static void test_tx_retuned_inside_the_bands_moves_the_airtime(void) {
    RfPolicy policy;
    RfPolicyTx tx = {0};
    rf_policy_reset(&policy);
    const RfPolicyBand* band_433 = rf_policy_band_find(FREQ_433);
    const RfPolicyBand* band_868 = rf_policy_band_find(FREQ_868);

    CHECK(rf_policy_tx_open(&policy, &tx, FREQ_433, 0U, true) == RfPolicyVerdictAllowed);
    CHECK(rf_policy_tx_open(&policy, &tx, FREQ_868, 1000U, true) == RfPolicyVerdictAllowed);
    CHECK(tx.frequency_hz == FREQ_868);
    rf_policy_tx_close(&policy, &tx, 1500U);

    CHECK(rf_policy_used_ms(&policy, band_433, 1500U) == 1000U);
    CHECK(rf_policy_used_ms(&policy, band_868, 1500U) == 500U);
}

// A carrier left open used up the budget. Keying the chip again was let through, since only
// the first admission looked at the budget
static void test_tx_keyed_again_without_budget_is_refused(void) {
    RfPolicy policy;
    RfPolicyTx tx = {0};
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_868);

    CHECK(rf_policy_tx_open(&policy, &tx, FREQ_868, 0U, true) == RfPolicyVerdictAllowed);
    CHECK(
        rf_policy_tx_open(&policy, &tx, FREQ_868, BUDGET_868 - 1U, true) ==
        RfPolicyVerdictAllowed);
    CHECK(rf_policy_remaining_ms(&policy, band, BUDGET_868 - 1U) == 1U);
    CHECK(
        rf_policy_tx_open(&policy, &tx, FREQ_868, BUDGET_868, true) ==
        RfPolicyVerdictBlockedBudget);
    CHECK(rf_policy_remaining_ms(&policy, band, BUDGET_868) == 0U);

    // Still open, so still charged: the chip was not switched off by the refusal
    CHECK(tx.open);
    rf_policy_tx_settle(&policy, &tx, BUDGET_868 + 250U);
    CHECK(rf_policy_used_ms(&policy, band, BUDGET_868 + 250U) == BUDGET_868 + 250U);

    // Arming a signal on that carrier is not a new transmission: the signal gets no airtime
    // and ends at once, which is how furi_hal_subghz_start_async_tx() cuts it
    CHECK(
        rf_policy_tx_open(&policy, &tx, FREQ_868, BUDGET_868 + 250U, false) ==
        RfPolicyVerdictAllowed);

    // Once ended, nothing opens before the band has airtime again
    rf_policy_tx_close(&policy, &tx, BUDGET_868 + 300U);
    CHECK(
        rf_policy_tx_open(&policy, &tx, FREQ_868, BUDGET_868 + 400U, true) ==
        RfPolicyVerdictBlockedBudget);
    CHECK(
        rf_policy_tx_open(&policy, &tx, FREQ_868, BUDGET_868 + 400U, false) ==
        RfPolicyVerdictBlockedBudget);
    CHECK(!tx.open);
    // The other band is not concerned
    CHECK(
        rf_policy_tx_open(&policy, &tx, FREQ_433, BUDGET_868 + 500U, true) ==
        RfPolicyVerdictAllowed);
}

static void test_tx_refused_when_nothing_is_open(void) {
    RfPolicy policy;
    RfPolicyTx tx = {0};
    rf_policy_reset(&policy);

    for(int keying = 0; keying <= 1; keying++) {
        CHECK(
            rf_policy_tx_open(&policy, &tx, 315000000U, 0U, keying) == RfPolicyVerdictBlockedBand);
        CHECK(
            rf_policy_tx_open(&policy, &tx, 868545000U, 0U, keying) == RfPolicyVerdictBlockedEdge);
        CHECK(!tx.open);
    }
    // Nothing was charged for what never opened
    rf_policy_tx_close(&policy, &tx, 60000U);
    CHECK(rf_policy_used_ms(&policy, rf_policy_band_find(FREQ_868), 60000U) == 0U);
    CHECK(rf_policy_used_ms(&policy, rf_policy_band_find(FREQ_433), 60000U) == 0U);
}

static void test_tx_counter_wrap(void) {
    RfPolicy policy;
    RfPolicyTx tx = {0};
    rf_policy_reset(&policy);
    const RfPolicyBand* band = rf_policy_band_find(FREQ_433);

    const uint32_t start = UINT32_MAX - 255U;
    CHECK(rf_policy_tx_open(&policy, &tx, FREQ_433, start, true) == RfPolicyVerdictAllowed);
    rf_policy_tx_close(&policy, &tx, start + 512U);
    CHECK(rf_policy_used_ms(&policy, band, start + 512U) == 512U);
}

// The seven presets of the firmware, in lib/subghz/devices/cc1101_configs.c: pairs of
// register and value up to a zero, a second zero, then the eight values of the PA table
extern const uint8_t subghz_device_cc1101_preset_ook_270khz_async_regs[];
extern const uint8_t subghz_device_cc1101_preset_ook_650khz_async_regs[];
extern const uint8_t subghz_device_cc1101_preset_2fsk_dev2_38khz_async_regs[];
extern const uint8_t subghz_device_cc1101_preset_2fsk_dev12khz_async_regs[];
extern const uint8_t subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs[];
extern const uint8_t subghz_device_cc1101_preset_msk_99_97kb_async_regs[];
extern const uint8_t subghz_device_cc1101_preset_gfsk_9_99kb_async_regs[];

static void test_preset_filter_leaves_the_stock_presets_alone(void) {
    const uint8_t* const presets[] = {
        subghz_device_cc1101_preset_ook_270khz_async_regs,
        subghz_device_cc1101_preset_ook_650khz_async_regs,
        subghz_device_cc1101_preset_2fsk_dev2_38khz_async_regs,
        subghz_device_cc1101_preset_2fsk_dev12khz_async_regs,
        subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs,
        subghz_device_cc1101_preset_msk_99_97kb_async_regs,
        subghz_device_cc1101_preset_gfsk_9_99kb_async_regs,
    };

    size_t registers = 0;
    for(size_t p = 0; p < sizeof(presets) / sizeof(presets[0]); p++) {
        const uint8_t* preset = presets[p];
        size_t i = 0;
        for(; preset[i]; i += 2) {
            uint8_t value = preset[i + 1];
            CHECK(rf_policy_preset_reg_filter(preset[i], &value));
            CHECK(value == preset[i + 1]);
            registers++;
        }
        CHECK(i >= 20U);

        uint8_t patable[RF_POLICY_PATABLE_SIZE];
        memcpy(patable, &preset[i + 2], sizeof(patable));
        CHECK(!rf_policy_patable_sanitize(patable));
        CHECK(memcmp(patable, &preset[i + 2], sizeof(patable)) == 0);
    }
    CHECK(registers >= 7U * 10U);
}

static void test_preset_filter_drops_what_is_not_configuration(void) {
    // Every address above TEST0: the strobes from SRES to SNOP, the PA table, the FIFO, and
    // every address with the read or the burst bit, which reads or reaches the status registers
    for(unsigned reg = 0x2FU; reg <= 0xFFU; reg++) {
        for(unsigned value = 0; value <= 0xFFU; value += 0x33U) {
            uint8_t written = (uint8_t)value;
            CHECK(!rf_policy_preset_reg_filter((uint8_t)reg, &written));
            CHECK(written == value);
        }
    }

    // STX keys the chip, on the frequency that the three registers before it have just set
    uint8_t nop = 0x3D;
    CHECK(!rf_policy_preset_reg_filter(0x35, &nop));
    // SRX, SFSTXON, SCAL and SWOR as well: a preset has no business in the state machine
    CHECK(!rf_policy_preset_reg_filter(0x34, &nop));
    CHECK(!rf_policy_preset_reg_filter(0x31, &nop));
    CHECK(!rf_policy_preset_reg_filter(0x33, &nop));
    CHECK(!rf_policy_preset_reg_filter(0x38, &nop));
    // The PA table, with or without the burst bit, and the FIFO
    CHECK(!rf_policy_preset_reg_filter(0x3E, &nop));
    CHECK(!rf_policy_preset_reg_filter(0x7E, &nop));
    CHECK(!rf_policy_preset_reg_filter(0x3F, &nop));

    // Every configuration register is written as asked, MCSM1 apart
    for(unsigned reg = 0x00U; reg <= 0x2EU; reg++) {
        if(reg == 0x17U) continue;
        for(unsigned value = 0; value <= 0xFFU; value++) {
            uint8_t written = (uint8_t)value;
            CHECK(rf_policy_preset_reg_filter((uint8_t)reg, &written));
            CHECK(written == value);
        }
    }
}

static void test_preset_filter_keeps_receive_from_keying_the_chip(void) {
    for(unsigned value = 0; value <= 0xFFU; value++) {
        uint8_t written = (uint8_t)value;
        CHECK(rf_policy_preset_reg_filter(0x17, &written));

        // RXOFF_MODE, bits 3:2: 2 is "transmit once a packet is received"
        const unsigned rxoff = (value >> 2) & 3U;
        if(rxoff == 2U) {
            CHECK(((written >> 2) & 3U) == 0U);
            CHECK((written & 0xF3U) == (value & 0xF3U));
        } else {
            CHECK(written == value);
        }
        CHECK(((written >> 2) & 3U) != 2U);
    }

    // The reset value of MCSM1, which no stock preset changes, is left alone
    uint8_t reset_value = 0x30;
    CHECK(rf_policy_preset_reg_filter(0x17, &reset_value));
    CHECK(reset_value == 0x30);
}

int main(void) {
    test_band_edges();
    test_edge_margin();
    test_edge_margin_keeps_usual_frequencies();
    test_edge_margin_verdict_and_airtime();
    test_blocked_frequencies();
    test_budget_values();
    test_budget_runs_out();
    test_bands_are_independent();
    test_never_forgets_within_the_hour();
    test_budget_recovers();
    test_budget_recovers_slot_by_slot();
    test_wait_time();
    test_wait_time_uses_the_oldest_slot_that_frees_airtime();
    test_counter_wrap();
    test_long_idle_clears_everything();
    test_charge_saturates();
    test_charge_outside_bands_is_ignored();
    test_snapshot_round_trip();
    test_snapshot_cleared_registers();
    test_snapshot_detects_corruption();
    test_snapshot_keeps_a_used_up_band_refused();
    test_snapshot_never_forgets_within_the_hour();
    test_snapshot_expires();
    test_snapshot_clock_set_back();
    test_pa_values();
    test_verdict_text();
    test_tuned_frequency();
    test_tuned_frequency_at_the_margins();
    test_tx_arming_an_open_carrier_is_the_same_transmission();
    test_tx_open_is_judged_again_when_retuned();
    test_tx_retuned_inside_the_bands_moves_the_airtime();
    test_tx_keyed_again_without_budget_is_refused();
    test_tx_refused_when_nothing_is_open();
    test_tx_counter_wrap();
    test_preset_filter_leaves_the_stock_presets_alone();
    test_preset_filter_drops_what_is_not_configuration();
    test_preset_filter_keeps_receive_from_keying_the_chip();

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
