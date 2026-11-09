// SPDX-License-Identifier: GPL-3.0-only
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "core/hcs301_rx.h"

typedef enum {
    ScreenMenu,
    ScreenCapture,
    ScreenFrame,
    ScreenInfo,
} LabScreen;

typedef enum {
    LabErrorNone,
    LabErrorRadio,
} LabError;

// What the application thread has to do with the radio after an input
typedef enum {
    LabActionNone,
    LabActionStartRx,
    LabActionStopRx,
    LabActionExit,
} LabAction;

typedef struct {
    uint32_t duration_us;
    uint16_t lost_before; // Intervals dropped on a full queue just before this one
    bool level;
} LabPulse;

typedef struct {
    LabScreen screen;
    LabError error;
    unsigned selection;
    unsigned frequency;
    unsigned info_page;
    bool has_frame;
    bool synthetic;
    uint32_t lost; // Intervals dropped since the capture started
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
    // Only the capture ISR touches this while RX runs; it is reset with RX stopped.
    uint32_t isr_lost;
    Hcs301Rx rx;
    LabModel model;
} LabApp;

static const uint32_t frequencies[] = {315000000, 433920000, 868350000};
static const char* const frequency_labels[] = {"315.00 MHz", "433.92 MHz", "868.35 MHz"};
static const char* const menu[] = {"Capture", "Analyze", "Local demo", "About"};

static void lab_capture_callback(bool level, uint32_t duration, void* context) {
    LabApp* app = context;
    // ISR: fixed-size copy only, no decoding, allocation, GUI, or blocking call.
    // A full queue drops this interval. The next one queued carries the count,
    // so the decoder restarts there instead of joining both sides of the gap.
    const LabPulse pulse = {
        .duration_us = duration,
        .lost_before = app->isr_lost > UINT16_MAX ? UINT16_MAX : (uint16_t)app->isr_lost,
        .level = level,
    };
    if(furi_message_queue_put(app->pulses, &pulse, 0) == FuriStatusOk) {
        app->isr_lost = 0;
    } else if(app->isr_lost < UINT32_MAX) {
        app->isr_lost++;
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
        if(m.error == LabErrorRadio) {
            canvas_draw_str(canvas, 0, 35, "Radio unavailable");
        } else {
            canvas_draw_str(canvas, 0, 35, "Listening: HCS301 / 66 bits");
            if(m.lost == 0) {
                canvas_draw_str(canvas, 0, 47, "Waiting for a frame...");
            } else {
                // Dropped intervals only cost the frame they fell in.
                snprintf(line, sizeof(line), "Waiting, lost: %" PRIu32, m.lost);
                canvas_draw_str(canvas, 0, 47, line);
            }
        }
        canvas_draw_str(canvas, 0, 63, "Back: stop");
        break;
    case ScreenFrame:
        if(!m.has_frame) {
            canvas_draw_str(canvas, 0, 28, "No frame captured");
            canvas_draw_str(canvas, 0, 44, "Back: menu");
            break;
        }
        snprintf(line, sizeof(line), "Serial: %07" PRIX32 "  Btn: %X", m.frame.serial,
                 (unsigned)m.frame.button);
        canvas_draw_str(canvas, 0, 22, line);
        snprintf(line, sizeof(line), "Block: %08" PRIX32, m.frame.hopping_opaque);
        canvas_draw_str(canvas, 0, 32, line);
        snprintf(line, sizeof(line), "Bat:%u Rpt:%u Te:%u us", (unsigned)m.frame.battery_low,
                 (unsigned)m.frame.repeat, (unsigned)m.frame.te_us);
        canvas_draw_str(canvas, 0, 42, line);
        canvas_draw_str(canvas, 0, 52, "Counter: unknown");
        canvas_draw_str(canvas, 0, 63, m.synthetic ? "DEMO / no RF signal" : "Not authenticated / 66 bits");
        break;
    case ScreenInfo:
        if(m.info_page == 0) {
            canvas_draw_str(canvas, 0, 24, "Receive only");
            canvas_draw_str(canvas, 0, 36, "Opens nothing");
            canvas_draw_str(canvas, 0, 48, "Starts nothing");
        } else {
            canvas_draw_str(canvas, 0, 24, "Replay: risk of desync,");
            canvas_draw_str(canvas, 0, 36, "unpairing / blacklist");
            canvas_draw_str(canvas, 0, 48, "Source: Unleashed FAQ");
        }
        canvas_draw_str(canvas, 0, 63, "< > page / Back: menu");
        break;
    }
}

// The radio is driven from the application thread, and never with the model mutex held:
// the draw callback takes that mutex, and must not wait for the SPI bus.
static void lab_stop_rx(LabApp* app) {
    if(app->capturing) {
        subghz_devices_stop_async_rx(app->radio);
        subghz_devices_idle(app->radio);
        subghz_devices_sleep(app->radio);
        app->capturing = false;
    }
}

// Returns false when the radio cannot listen on this frequency
static bool lab_start_rx(LabApp* app, unsigned frequency_index) {
    lab_stop_rx(app);
    furi_message_queue_reset(app->pulses);
    app->isr_lost = 0;
    hcs301_rx_reset(&app->rx);
    if(!app->radio_ready) return false;
    const uint32_t frequency = frequencies[frequency_index];
    if(!subghz_devices_is_frequency_valid(app->radio, frequency)) return false;
    subghz_devices_reset(app->radio);
    subghz_devices_idle(app->radio);
    subghz_devices_load_preset(app->radio, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(app->radio, frequency);
    subghz_devices_flush_rx(app->radio);
    app->capturing = true;
    subghz_devices_start_async_rx(app->radio, lab_capture_callback, app);
    return true;
}

static LabAction lab_model_capture(LabModel* model) {
    model->screen = ScreenCapture;
    model->has_frame = false;
    model->synthetic = false;
    model->lost = 0;
    model->error = LabErrorNone;
    return LabActionStartRx;
}

// Changes the model only, with its mutex held, and says what the radio has to do
static LabAction lab_handle_input(LabModel* model, const InputEvent* event) {
    if(event->key == InputKeyBack) {
        if(model->screen == ScreenMenu) return LabActionExit;
        model->screen = ScreenMenu;
        return LabActionStopRx;
    }

    if(model->screen == ScreenMenu) {
        switch(event->key) {
        case InputKeyUp:
            model->selection = (model->selection + COUNT_OF(menu) - 1) % COUNT_OF(menu);
            break;
        case InputKeyDown:
            model->selection = (model->selection + 1) % COUNT_OF(menu);
            break;
        case InputKeyLeft:
            model->frequency =
                (model->frequency + COUNT_OF(frequencies) - 1) % COUNT_OF(frequencies);
            break;
        case InputKeyRight:
            model->frequency = (model->frequency + 1) % COUNT_OF(frequencies);
            break;
        case InputKeyOk:
            if(model->selection == 0) {
                return lab_model_capture(model);
            } else if(model->selection == 1) {
                model->screen = ScreenFrame;
            } else if(model->selection == 2) {
                model->frame = (Hcs301Frame){
                    .hopping_opaque = UINT32_C(0x89ABCDEF),
                    .serial = UINT32_C(0x01234567),
                    .button = 2,
                    .te_us = 400,
                };
                model->has_frame = true;
                model->synthetic = true;
                model->screen = ScreenFrame;
            } else {
                model->info_page = 0;
                model->screen = ScreenInfo;
            }
            break;
        default:
            break;
        }
    } else if(model->screen == ScreenCapture && event->key == InputKeyOk) {
        return lab_model_capture(model);
    } else if(
        model->screen == ScreenInfo &&
        (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        model->info_page ^= 1;
    }
    return LabActionNone;
}

int32_t keeloq_rx_lab_app(void* context) {
    UNUSED(context);
    LabApp* app = calloc(1, sizeof(LabApp));
    furi_check(app);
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
            const LabAction action = lab_handle_input(&app->model, &input);
            const unsigned frequency = app->model.frequency;
            furi_mutex_release(app->mutex);

            if(action == LabActionExit) {
                running = false;
            } else if(action == LabActionStopRx) {
                lab_stop_rx(app);
            } else if(action == LabActionStartRx && !lab_start_rx(app, frequency)) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->model.error = LabErrorRadio;
                furi_mutex_release(app->mutex);
            }
            redraw = true;
        }
        if(app->capturing) {
            Hcs301Frame frame = {0};
            LabPulse pulse;
            bool found = false;
            uint32_t lost = 0;
            // Bounded batch preserves input responsiveness under RF noise.
            for(unsigned n = 0; n < 64 && !found; n++) {
                if(furi_message_queue_get(app->pulses, &pulse, n == 0 ? 10 : 0) != FuriStatusOk) break;
                if(pulse.lost_before) {
                    // Intervals are missing before this one: no frame may span the gap.
                    hcs301_rx_reset(&app->rx);
                    lost += pulse.lost_before;
                }
                found = hcs301_rx_feed(&app->rx, pulse.level, pulse.duration_us, &frame);
            }
            if(found) lab_stop_rx(app);
            if(found || lost) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->model.lost = lost > UINT32_MAX - app->model.lost ? UINT32_MAX :
                                                                        app->model.lost + lost;
                if(found) {
                    app->model.frame = frame;
                    app->model.has_frame = true;
                    app->model.synthetic = false;
                    app->model.screen = ScreenFrame;
                }
                furi_mutex_release(app->mutex);
                redraw = true;
            }
            if(found) {
                hcs301_rx_reset(&app->rx);
                furi_message_queue_reset(app->pulses);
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
