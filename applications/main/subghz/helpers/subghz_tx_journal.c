#include "subghz_tx_journal.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <storage/storage.h>

#define SUBGHZ_TX_JOURNAL_PATH     EXT_PATH("subghz/tx_journal.log")
#define SUBGHZ_TX_JOURNAL_OLD_PATH EXT_PATH("subghz/tx_journal.old.log")
#define SUBGHZ_TX_JOURNAL_MAX_SIZE (64U * 1024U)

void subghz_tx_journal_add(uint32_t frequency, uint32_t duration_ms, const char* result) {
    Storage* storage = furi_record_open(RECORD_STORAGE);

    FileInfo info;
    if(storage_common_stat(storage, SUBGHZ_TX_JOURNAL_PATH, &info) == FSE_OK &&
       info.size >= SUBGHZ_TX_JOURNAL_MAX_SIZE) {
        storage_simply_remove(storage, SUBGHZ_TX_JOURNAL_OLD_PATH);
        storage_common_rename(storage, SUBGHZ_TX_JOURNAL_PATH, SUBGHZ_TX_JOURNAL_OLD_PATH);
    }

    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    FuriString* line = furi_string_alloc_printf(
        "%04u-%02u-%02u %02u:%02u:%02u %lu Hz %lu ms %s\n",
        now.year,
        now.month,
        now.day,
        now.hour,
        now.minute,
        now.second,
        frequency,
        duration_ms,
        result);

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, SUBGHZ_TX_JOURNAL_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        storage_file_write(file, furi_string_get_cstr(line), furi_string_size(line));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(line);

    furi_record_close(RECORD_STORAGE);
}
