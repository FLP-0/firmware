#include <furi_hal.h>

#include "../desktop_i.h"

#define DesktopFaultEventExit 0x00FF00FF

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

    const char* message = (const char*)furi_hal_rtc_get_fault_data();
    const uint32_t pc = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultPc);
    const uint32_t lr = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultLr);
    const uint32_t thread = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultThread);

    // Bounded: after an update, the message pointer may lead anywhere in the flash
    desktop->fault_text = furi_string_alloc_printf("%.64s", message ? message : "");
    if(pc) furi_string_cat_printf(desktop->fault_text, "\nPC %08lX", pc);
    if(lr) furi_string_cat_printf(desktop->fault_text, " LR %08lX", lr);
    if(thread) {
        furi_string_cat_printf(
            desktop->fault_text,
            "\n%.4s, %lu s after boot",
            (const char*)&thread,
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

void desktop_scene_fault_on_exit(void* context) {
    Desktop* desktop = (Desktop*)context;
    furi_assert(desktop);

    Popup* popup = desktop->popup;
    popup_reset(popup);
    furi_string_free(desktop->fault_text);

    furi_hal_rtc_set_fault_data(0);
}
