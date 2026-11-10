// Native tests for the small helpers of the crash screen and of the Passport.
// Run with scripts/sillage_host_tests.sh
#include <fault_text.h>
#include <passport_gauge.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static void test_message_is_copied(void) {
    char out[FAULT_TEXT_MESSAGE_SIZE];

    CHECK(fault_text_copy_message(out, sizeof(out), "furi_check failed") == 17);
    CHECK(strcmp(out, "furi_check failed") == 0);
    CHECK(fault_text_copy_message(out, sizeof(out), "NULL pointer dereference") == 24);
    CHECK(strcmp(out, "NULL pointer dereference") == 0);

    CHECK(fault_text_copy_message(out, sizeof(out), "") == 0);
    CHECK(out[0] == '\0');
    memset(out, 'x', sizeof(out));
    CHECK(fault_text_copy_message(out, sizeof(out), NULL) == 0);
    CHECK(out[0] == '\0');
}

static void test_message_is_cut_to_the_room(void) {
    char source[200];
    memset(source, 'a', sizeof(source) - 1);
    source[sizeof(source) - 1] = '\0';

    // A guard on each side shows any write outside the room given
    char room[1 + FAULT_TEXT_MESSAGE_SIZE + 1];
    memset(room, '#', sizeof(room));
    CHECK(fault_text_copy_message(room + 1, FAULT_TEXT_MESSAGE_SIZE, source) == 64);
    CHECK(room[0] == '#');
    CHECK(room[1 + 63] == 'a');
    CHECK(room[1 + 64] == '\0');
    CHECK(room[1 + 65] == '#');

    memset(room, '#', sizeof(room));
    CHECK(fault_text_copy_message(room + 1, 1, source) == 0);
    CHECK(room[1] == '\0');
    CHECK(room[2] == '#');

    memset(room, '#', sizeof(room));
    CHECK(fault_text_copy_message(room + 1, 0, source) == 0);
    CHECK(room[1] == '#');
}

// After an update the pointer leads into another firmware: there may be no end of string
// for a long way. The sanitizers stop the test if one byte too many is read
static void test_message_without_an_end_is_not_read_past_the_room(void) {
    const size_t length = FAULT_TEXT_MESSAGE_SIZE - 1;
    char* source = malloc(length);
    memset(source, 0xB5, length);

    char out[FAULT_TEXT_MESSAGE_SIZE];
    CHECK(fault_text_copy_message(out, sizeof(out), source) == length);
    CHECK(out[length] == '\0');
    for(size_t i = 0; i < length; i++) {
        CHECK(out[i] == '?');
    }
    free(source);
}

static void test_message_is_made_printable(void) {
    char out[FAULT_TEXT_MESSAGE_SIZE];

    CHECK(fault_text_copy_message(out, sizeof(out), "a\x01\x7f\xff\n\tb") == 7);
    CHECK(strcmp(out, "a?????b") == 0);
    // A quote would end the message early in a line of crashes.log
    CHECK(fault_text_copy_message(out, sizeof(out), "say \"hi\"") == 8);
    CHECK(strcmp(out, "say ?hi?") == 0);

    for(int byte = 1; byte < 256; byte++) {
        const char source[2] = {(char)byte, '\0'};
        CHECK(fault_text_copy_message(out, sizeof(out), source) == 1);
        const unsigned char written = (unsigned char)out[0];
        CHECK(written >= ' ' && written <= '~' && written != '"');
        const int kept = byte >= ' ' && byte <= '~' && byte != '"';
        CHECK(kept ? written == byte : written == '?');
    }
}

// As furi/core/check.c packs it: the first letter in the lowest byte
static uint32_t pack_thread(const char* name) {
    uint32_t thread = 0;
    for(size_t i = 0; i < sizeof(thread) && name[i]; i++) {
        thread |= (uint32_t)(uint8_t)name[i] << (i * 8U);
    }
    return thread;
}

static void test_thread_name(void) {
    char out[FAULT_TEXT_THREAD_SIZE];

    fault_text_thread(out, pack_thread("Crash Test"));
    CHECK(strcmp(out, "Cras") == 0);
    fault_text_thread(out, pack_thread("ISR"));
    CHECK(strcmp(out, "ISR") == 0);
    fault_text_thread(out, pack_thread("main"));
    CHECK(strcmp(out, "main") == 0);
    fault_text_thread(out, pack_thread("x"));
    CHECK(strcmp(out, "x") == 0);

    // Registers that were never written, or that another firmware used for something else
    fault_text_thread(out, 0);
    CHECK(strcmp(out, "?") == 0);
    fault_text_thread(out, 0xFFFFFFFFU);
    CHECK(strcmp(out, "????") == 0);
    fault_text_thread(out, 0x41000000U);
    CHECK(strcmp(out, "?") == 0);
    fault_text_thread(out, pack_thread("a\"\x01z"));
    CHECK(strcmp(out, "a??z") == 0);

    for(uint32_t packed = 0; packed < 0x01000000U; packed += 0x00010203U) {
        char guarded[FAULT_TEXT_THREAD_SIZE + 1];
        memset(guarded, '#', sizeof(guarded));
        fault_text_thread(guarded, packed);
        CHECK(guarded[FAULT_TEXT_THREAD_SIZE] == '#');
        CHECK(memchr(guarded, '\0', FAULT_TEXT_THREAD_SIZE) != NULL);
        CHECK(strlen(guarded) >= 1);
    }
}

// The two bands of the Passport: 23 chevrons for 359.5 s and for 35.5 s
#define CHEVRONS   23U
#define BUDGET_433 359500U
#define BUDGET_868 35500U

static void test_gauge_ends(void) {
    CHECK(passport_gauge_chevrons(0, BUDGET_433, CHEVRONS) == 0);
    CHECK(passport_gauge_chevrons(BUDGET_433, BUDGET_433, CHEVRONS) == CHEVRONS);
    CHECK(passport_gauge_chevrons(BUDGET_433 + 1, BUDGET_433, CHEVRONS) == CHEVRONS);
    CHECK(passport_gauge_chevrons(UINT32_MAX, BUDGET_433, CHEVRONS) == CHEVRONS);
    CHECK(passport_gauge_chevrons(100, 0, CHEVRONS) == 0);
    CHECK(passport_gauge_chevrons(100, 200, 0) == 0);
}

static void test_gauge_rounds_to_the_nearest_chevron(void) {
    // Seen on a real screen in slg-008: 359 s left of 359.5 showed one empty chevron
    CHECK(passport_gauge_chevrons(359000, BUDGET_433, CHEVRONS) == CHEVRONS);
    CHECK(passport_gauge_chevrons(35000, BUDGET_868, CHEVRONS) == CHEVRONS);

    // Half a chevron either way of the eleventh
    const uint32_t chevron = BUDGET_433 / CHEVRONS;
    CHECK(passport_gauge_chevrons(11 * chevron - chevron / 2 + 10, BUDGET_433, CHEVRONS) == 11);
    CHECK(passport_gauge_chevrons(11 * chevron + chevron / 2 - 10, BUDGET_433, CHEVRONS) == 11);
    CHECK(passport_gauge_chevrons(11 * chevron + chevron / 2 + 10, BUDGET_433, CHEVRONS) == 12);
    CHECK(passport_gauge_chevrons(BUDGET_868 / 2, BUDGET_868, CHEVRONS) == 12);

    // Values whose product does not fit 32 bits
    CHECK(passport_gauge_chevrons(1500000000U, 3000000000U, CHEVRONS) == 12);
    CHECK(passport_gauge_chevrons(UINT32_MAX / 2U, UINT32_MAX, 64) == 32);
    CHECK(passport_gauge_chevrons(UINT32_MAX - 1U, UINT32_MAX, 64) == 64);
}

static void test_gauge_is_never_empty_while_something_is_left(void) {
    CHECK(passport_gauge_chevrons(1, BUDGET_433, CHEVRONS) == 1);
    CHECK(passport_gauge_chevrons(1, BUDGET_868, CHEVRONS) == 1);
    CHECK(passport_gauge_chevrons(1, UINT32_MAX, CHEVRONS) == 1);
    CHECK(passport_gauge_chevrons(1, UINT32_MAX, 1) == 1);
}

static void test_gauge_only_grows_with_what_is_left(void) {
    static const uint32_t totals[] = {BUDGET_433, BUDGET_868, 1, 7, 1000, UINT32_MAX};
    static const uint32_t counts[] = {1, 2, 5, CHEVRONS, 64};

    for(size_t t = 0; t < sizeof(totals) / sizeof(totals[0]); t++) {
        for(size_t c = 0; c < sizeof(counts) / sizeof(counts[0]); c++) {
            const uint32_t total = totals[t];
            const uint32_t count = counts[c];
            const uint32_t step = total / 997U + 1U;
            uint32_t last = 0;
            for(uint64_t have = 0; have <= total; have += step) {
                const uint32_t filled = passport_gauge_chevrons((uint32_t)have, total, count);
                CHECK(filled >= last);
                CHECK(filled <= count);
                CHECK(have == 0 ? filled == 0 : filled >= 1);
                last = filled;
            }
            CHECK(passport_gauge_chevrons(total, total, count) == count);
        }
    }
}

int main(void) {
    test_message_is_copied();
    test_message_is_cut_to_the_room();
    test_message_without_an_end_is_not_read_past_the_room();
    test_message_is_made_printable();
    test_thread_name();
    test_gauge_ends();
    test_gauge_rounds_to_the_nearest_chevron();
    test_gauge_is_never_empty_while_something_is_left();
    test_gauge_only_grows_with_what_is_left();

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
