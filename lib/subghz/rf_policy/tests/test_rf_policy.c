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

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
