/**
 * @file fault_text.h
 * Text of a crash, made safe to show and to log.
 *
 * The crash screen and /ext/sillage/crashes.log read the same two things from the RTC backup
 * registers: a pointer to the message, and the first letters of the thread. Both were written
 * by the firmware that crashed. After an update the pointer leads into another firmware, in
 * the middle of anything, so what it gives is cut short and kept printable here, once, for
 * the screen and for the log alike.
 *
 * No dependency on the firmware: scripts/sillage_host_tests.sh builds this natively.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Room for the longest message kept, and for its end */
#define FAULT_TEXT_MESSAGE_SIZE 65U

/** Room for the four letters of a thread name, and for its end */
#define FAULT_TEXT_THREAD_SIZE 5U

/** A character that can go on the screen and between the quotes of a line of the log */
static inline char fault_text_char(char c) {
    return (c < ' ' || c > '~' || c == '"') ? '?' : c;
}

/**
 * Copy a crash message, cut to what fits and with only printable characters.
 * @param[out] out    where to write, always ended
 * @param      size   room at `out`, its end included
 * @param      message message to copy, may be NULL
 * @return number of characters written, the end not counted
 */
static inline size_t fault_text_copy_message(char* out, size_t size, const char* message) {
    if(!size) return 0;

    size_t length = 0;
    if(message) {
        while(length + 1 < size && message[length]) {
            out[length] = fault_text_char(message[length]);
            length++;
        }
    }
    out[length] = '\0';
    return length;
}

/**
 * Unpack the thread name kept in one RTC register: up to four letters, the first one in the
 * lowest byte. A register that holds nothing gives "?".
 */
static inline void fault_text_thread(char out[FAULT_TEXT_THREAD_SIZE], uint32_t packed) {
    size_t length = 0;
    while(length < FAULT_TEXT_THREAD_SIZE - 1U) {
        const char c = (char)((packed >> (length * 8U)) & 0xFFU);
        if(!c) break;
        out[length++] = fault_text_char(c);
    }
    if(!length) out[length++] = '?';
    out[length] = '\0';
}

#ifdef __cplusplus
}
#endif
