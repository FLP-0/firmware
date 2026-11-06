// SPDX-License-Identifier: GPL-3.0-only
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>

#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/hcs301_rx.h"

_Static_assert(ATOMIC_BOOL_LOCK_FREE == 2, "ISR overflow flag must be lock-free");

typedef enum {
    ScreenMenu,
    ScreenCapture,
    ScreenFrame,
    ScreenInfo,
} LabScreen;

typedef enum {
    LabErrorNone,
    LabErrorRadio,
    LabErrorOverflow,
} LabError;

typedef struct {
    bool level;
    uint32_t duration_us;
} LabPulse;

typedef struct {
    LabScreen screen;
    LabError error;
    unsigned selection;
    unsigned frequency;
    unsigned info_page;
    bool has_frame;
    bool synthetic;
    Hcs301Frame frame;
} LabModel;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMutex* mutex;
    FuriMessageQueue* input;
    FuriMessageQueue* pulses;
    const SubGhzDevice* radio;
    bool radio_ready;
    bool capturing;
    atomic_bool overflow;
    Hcs301Rx rx;
    LabModel model;
} LabApp;

static const uint32_t frequencies[] = {315000000, 433920000, 868350000};
static const char* const frequency_labels[] = {"315.00 MHz", "433.92 MHz", "868.35 MHz"};
static const char* const menu[] = {"Capturer", "Analyser", "Demo locale", "Informations"};

static void lab_capture_callback(bool level, uint32_t duration, void* context) {
    LabApp* app = context;
    // ISR: fixed-size copy only, no decoding, allocation, GUI, or blocking call.
    const LabPulse pulse = {.level = level, .duration_us = duration};
    if(furi_message_queue_put(app->pulses, &pulse, 0) != FuriStatusOk) {
        atomic_store_explicit(&app->overflow, true, memory_order_relaxed);
    }
}

static void lab_input_callback(InputEvent* event, void* context) {
    LabApp* app = context;
    if(event->type == InputTypeShort || event->type == InputTypeLong) {
        furi_message_queue_put(app->input, event, 0);
    }
}

static void lab_draw(Canvas* canvas, void* context) {
    LabApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const LabModel m = app->model;
    furi_mutex_release(app->mutex);
    char line[40];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 10, "KeeLoq RX Lab");
    canvas_set_font(canvas, FontSecondary);

    switch(m.screen) {
    case ScreenMenu:
        for(unsigned i = 0; i < COUNT_OF(menu); i++) {
            snprintf(line, sizeof(line), "%c %s", i == m.selection ? '>' : ' ', menu[i]);
            canvas_draw_str(canvas, 0, 21 + 9 * i, line);
        }
        snprintf(line, sizeof(line), "< %s >  OOK", frequency_labels[m.frequency]);
        canvas_draw_str(canvas, 0, 63, line);
        break;
    case ScreenCapture:
        canvas_draw_str(canvas, 0, 23, frequency_labels[m.frequency]);
        if(m.error == LabErrorOverflow) {
            canvas_draw_str(canvas, 0, 35, "RX arretee: debordement");
            canvas_draw_str(canvas, 0, 47, "OK: recommencer");
        } else if(m.error == LabErrorRadio) {
            canvas_draw_str(canvas, 0, 35, "Radio indisponible");
        } else {
            canvas_draw_str(canvas, 0, 35, "Ecoute HCS301 / 66 bits");
            canvas_draw_str(canvas, 0, 47, "Attente d'une trame...");
        }
        canvas_draw_str(canvas, 0, 63, "Retour: arreter");
        break;
    case ScreenFrame:
        if(!m.has_frame) {
            canvas_draw_str(canvas, 0, 28, "Aucune trame capturee");
            canvas_draw_str(canvas, 0, 44, "Retour: menu");
            break;
        }
        snprintf(line, sizeof(line), "Serial: %07" PRIX32 "  Btn: %X", m.frame.serial,
                 (unsigned)m.frame.button);
        canvas_draw_str(canvas, 0, 22, line);
        snprintf(line, sizeof(line), "Bloc: %08" PRIX32, m.frame.hopping_opaque);
        canvas_draw_str(canvas, 0, 32, line);
        snprintf(line, sizeof(line), "Bat:%u Rpt:%u Te:%u us", (unsigned)m.frame.battery_low,
                 (unsigned)m.frame.repeat, (unsigned)m.frame.te_us);
        canvas_draw_str(canvas, 0, 42, line);
        canvas_draw_str(canvas, 0, 52, "Compteur: inconnu");
        canvas_draw_str(canvas, 0, 63, m.synthetic ? "DEMO / aucun signal RF" : "Non authentifie / 66 bits");
        break;
    case ScreenInfo:
        if(m.info_page == 0) {
            canvas_draw_str(canvas, 0, 24, "Reception uniquement");
            canvas_draw_str(canvas, 0, 36, "Aucune ouverture");
            canvas_draw_str(canvas, 0, 48, "Aucun demarrage");
        } else {
            canvas_draw_str(canvas, 0, 24, "Rejeu: risque de desync,");
            canvas_draw_str(canvas, 0, 36, "desappairage / blacklist");
            canvas_draw_str(canvas, 0, 48, "Source: FAQ Unleashed");
        }
        canvas_draw_str(canvas, 0, 63, "< > page / Retour: menu");
        break;
    }
}

static void lab_stop_rx(LabApp* app) {
    if(app->capturing) {
        subghz_devices_stop_async_rx(app->radio);
        subghz_devices_idle(app->radio);
        subghz_devices_sleep(app->radio);
        app->capturing = false;
    }
}

// All model changes and radio operations run on the application thread.
static void lab_start_rx(LabApp* app) {
    lab_stop_rx(app);
    furi_message_queue_reset(app->pulses);
    atomic_store_explicit(&app->overflow, false, memory_order_relaxed);
    hcs301_rx_reset(&app->rx);
    app->model.screen = ScreenCapture;
    app->model.has_frame = false;
    app->model.synthetic = false;
    app->model.error = LabErrorRadio;
    if(!app->radio_ready) return;
    const uint32_t frequency = frequencies[app->model.frequency];
    if(!subghz_devices_is_frequency_valid(app->radio, frequency)) return;
    subghz_devices_reset(app->radio);
    subghz_devices_idle(app->radio);
    subghz_devices_load_preset(app->radio, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(app->radio, frequency);
    subghz_devices_flush_rx(app->radio);
    app->capturing = true;
    app->model.error = LabErrorNone;
    subghz_devices_start_async_rx(app->radio, lab_capture_callback, app);
}

static bool lab_handle_input(LabApp* app, const InputEvent* event) {
    if(event->key == InputKeyBack) {
        lab_stop_rx(app);
        if(app->model.screen == ScreenMenu) return false;
        app->model.screen = ScreenMenu;
    } else if(app->model.screen == ScreenMenu) {
        switch(event->key) {
        case InputKeyUp:
            app->model.selection = (app->model.selection + COUNT_OF(menu) - 1) % COUNT_OF(menu);
            break;
        case InputKeyDown:
            app->model.selection = (app->model.selection + 1) % COUNT_OF(menu);
            break;
        case InputKeyLeft:
            app->model.frequency = (app->model.frequency + COUNT_OF(frequencies) - 1) % COUNT_OF(frequencies);
            break;
        case InputKeyRight:
            app->model.frequency = (app->model.frequency + 1) % COUNT_OF(frequencies);
            break;
        case InputKeyOk:
            if(app->model.selection == 0) {
                lab_start_rx(app);
            } else if(app->model.selection == 1) {
                app->model.screen = ScreenFrame;
            } else if(app->model.selection == 2) {
                app->model.frame = (Hcs301Frame){
                    .hopping_opaque = UINT32_C(0x89ABCDEF),
                    .serial = UINT32_C(0x01234567),
                    .button = 2,
                    .te_us = 400,
                };
                app->model.has_frame = true;
                app->model.synthetic = true;
                app->model.screen = ScreenFrame;
            } else {
                app->model.info_page = 0;
                app->model.screen = ScreenInfo;
            }
            break;
        default:
            break;
        }
    } else if(app->model.screen == ScreenCapture && event->key == InputKeyOk) {
        lab_start_rx(app);
    } else if(app->model.screen == ScreenInfo &&
              (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        app->model.info_page ^= 1;
    }
    return true;
}

int32_t keeloq_rx_lab_app(void* context) {
    UNUSED(context);
    LabApp* app = calloc(1, sizeof(LabApp));
    furi_check(app);
    atomic_init(&app->overflow, false);
    app->model.frequency = 1;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(16, sizeof(InputEvent));
    app->pulses = furi_message_queue_alloc(512, sizeof(LabPulse));
    hcs301_rx_reset(&app->rx);
    subghz_devices_init();
    app->radio = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    // The internal device is initialized by the HAL and has no begin callback.
    // In Sillage, subghz_devices_begin() returns false for this device.
    app->radio_ready = app->radio && subghz_devices_is_connect(app->radio);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, lab_draw, app);
    view_port_input_callback_set(app->view_port, lab_input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    bool running = true;
    while(running) {
        bool redraw = false;
        InputEvent input;
        const uint32_t wait = app->capturing ? 0 : 20;
        if(furi_message_queue_get(app->input, &input, wait) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            running = lab_handle_input(app, &input);
            furi_mutex_release(app->mutex);
            redraw = true;
        }
        if(app->capturing) {
            Hcs301Frame frame = {0};
            LabPulse pulse;
            bool found = false;
            // Bounded batch preserves input responsiveness under RF noise.
            for(unsigned n = 0; n < 64 && !found; n++) {
                if(furi_message_queue_get(app->pulses, &pulse, n == 0 ? 10 : 0) != FuriStatusOk) break;
                found = hcs301_rx_feed(&app->rx, pulse.level, pulse.duration_us, &frame);
            }
            if(found || atomic_load_explicit(&app->overflow, memory_order_relaxed)) {
                // Stop the ISR first, then recheck overflow; reject any lossy capture.
                lab_stop_rx(app);
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                if(atomic_load_explicit(&app->overflow, memory_order_relaxed)) {
                    app->model.error = LabErrorOverflow;
                    app->model.has_frame = false;
                } else {
                    app->model.frame = frame;
                    app->model.has_frame = true;
                    app->model.synthetic = false;
                    app->model.screen = ScreenFrame;
                }
                furi_mutex_release(app->mutex);
                hcs301_rx_reset(&app->rx);
                furi_message_queue_reset(app->pulses);
                redraw = true;
            }
        }
        if(redraw) view_port_update(app->view_port);
    }

    lab_stop_rx(app);
    if(app->radio_ready) {
        subghz_devices_sleep(app->radio);
        subghz_devices_end(app->radio);
    }
    subghz_devices_deinit();
    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->pulses);
    furi_message_queue_free(app->input);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
