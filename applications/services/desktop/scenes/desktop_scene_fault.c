#include <furi_hal.h>
#include <storage/storage.h>

#include "../desktop_i.h"
#include "../helpers/fault_text.h"

#define DesktopFaultEventExit 0x00FF00FF

#define FAULT_LOG_DIR      EXT_PATH("sillage")
#define FAULT_LOG_PATH     FAULT_LOG_DIR "/crashes.log"
#define FAULT_LOG_OLD_PATH FAULT_LOG_DIR "/crashes.old.log"
#define FAULT_LOG_MAX_SIZE (16 * 1024)

void desktop_scene_fault_callback(void* context) {
    Desktop* desktop = (Desktop*)context;
    view_dispatcher_send_custom_event(desktop->view_dispatcher, DesktopFaultEventExit);
}

void desktop_scene_fault_on_enter(void* context) {
    Desktop* desktop = (Desktop*)context;

    Popup* popup = desktop->popup;
    popup_set_context(popup, desktop);
    popup_set_header(
        popup, "Flipper crashed", 64, 6 + STATUS_BAR_Y_SHIFT, AlignCenter, AlignCenter);

    const uint32_t pc = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultPc);
    const uint32_t lr = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultLr);
    const uint32_t thread = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultThread);

    // Cut short and kept printable, as in the log: after an update, the message pointer may
    // lead anywhere in the flash
    char message[FAULT_TEXT_MESSAGE_SIZE];
    fault_text_copy_message(message, sizeof(message), (const char*)furi_hal_rtc_get_fault_data());
    desktop->fault_text = furi_string_alloc_set(message);
    if(pc) furi_string_cat_printf(desktop->fault_text, "\nPC %08lX", pc);
    if(lr) furi_string_cat_printf(desktop->fault_text, " LR %08lX", lr);
    if(thread) {
        char name[FAULT_TEXT_THREAD_SIZE];
        fault_text_thread(name, thread);
        furi_string_cat_printf(
            desktop->fault_text,
            "\n%s, %lu s after boot",
            name,
            furi_hal_rtc_get_register(FuriHalRtcRegisterFaultUptime) / 1000);
    }

    popup_set_text(
        popup,
        furi_string_get_cstr(desktop->fault_text),
        64,
        29 + STATUS_BAR_Y_SHIFT,
        AlignCenter,
        AlignCenter);
    popup_set_callback(popup, desktop_scene_fault_callback);

    view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdPopup);
}

bool desktop_scene_fault_on_event(void* context, SceneManagerEvent event) {
    Desktop* desktop = (Desktop*)context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case DesktopFaultEventExit:
            scene_manager_previous_scene(desktop->scene_manager);
            consumed = true;
            break;
        default:
            break;
        }
    }

    return consumed;
}

// Written here and not on enter: by the time the screen is dismissed, the SD card is mounted
static void desktop_scene_fault_log(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);

    if(storage_sd_status(storage) == FSE_OK) {
        storage_common_mkdir(storage, FAULT_LOG_DIR);

        FileInfo info;
        if(storage_common_stat(storage, FAULT_LOG_PATH, &info) == FSE_OK &&
           info.size >= FAULT_LOG_MAX_SIZE) {
            storage_common_remove(storage, FAULT_LOG_OLD_PATH);
            storage_common_rename(storage, FAULT_LOG_PATH, FAULT_LOG_OLD_PATH);
        }

        // The same text as on the screen
        char message[FAULT_TEXT_MESSAGE_SIZE];
        fault_text_copy_message(
            message, sizeof(message), (const char*)furi_hal_rtc_get_fault_data());
        char thread[FAULT_TEXT_THREAD_SIZE];
        fault_text_thread(thread, furi_hal_rtc_get_register(FuriHalRtcRegisterFaultThread));

        DateTime now;
        furi_hal_rtc_get_datetime(&now);
        FuriString* line = furi_string_alloc_printf(
            "%04u-%02u-%02u %02u:%02u:%02u %s \"%s\" PC=%08lX LR=%08lX thread=%s uptime=%lus\n",
            now.year,
            now.month,
            now.day,
            now.hour,
            now.minute,
            now.second,
            version_get_version(furi_hal_version_get_firmware_version()),
            message,
            furi_hal_rtc_get_register(FuriHalRtcRegisterFaultPc),
            furi_hal_rtc_get_register(FuriHalRtcRegisterFaultLr),
            thread,
            furi_hal_rtc_get_register(FuriHalRtcRegisterFaultUptime) / 1000);

        File* file = storage_file_alloc(storage);
        if(storage_file_open(file, FAULT_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
            storage_file_write(file, furi_string_get_cstr(line), furi_string_size(line));
        }
        storage_file_close(file);
        storage_file_free(file);
        furi_string_free(line);
    }

    furi_record_close(RECORD_STORAGE);
}

void desktop_scene_fault_on_exit(void* context) {
    Desktop* desktop = (Desktop*)context;
    furi_assert(desktop);

    desktop_scene_fault_log();

    Popup* popup = desktop->popup;
    popup_reset(popup);
    furi_string_free(desktop->fault_text);

    furi_hal_rtc_set_fault_data(0);
}
