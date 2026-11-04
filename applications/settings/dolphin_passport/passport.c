#include <furi.h>
#include <furi_hal_info.h>
#include <furi_hal_rtc.h>
#include <furi_hal_subghz.h>
#include <furi_hal_version.h>

#include <gui/gui.h>
#include <dolphin/dolphin.h>
#include <dolphin/helpers/dolphin_state.h>

#include <assets_icons.h>

#include <momentum/momentum.h>

// The card's frame and wordmark come from I_passport_128x64. Everything else is drawn here
#define PASSPORT_REFRESH_MS 1000
#define PASSPORT_LEFT       6
#define PASSPORT_RIGHT      122
#define PASSPORT_COLUMN     54
#define PASSPORT_RULE_Y     15

// The airtime gauge used all over Sillage
#define CHEVRON_PITCH  5
#define CHEVRON_HEIGHT 7

typedef enum {
    PassportPageIdentity,
    PassportPageRadio,
    PassportPageFirmware,
    PassportPageCount,
} PassportPage;

typedef struct {
    FuriSemaphore* semaphore;
    DolphinStats* stats;
    ViewPort* view_port;
    bool progress_total;
    uint8_t page;
} PassportContext;

static void input_callback(InputEvent* input, void* _ctx) {
    PassportContext* ctx = _ctx;

    if(input->type != InputTypeShort) return;

    if(input->key == InputKeyOk) {
        ctx->progress_total = !ctx->progress_total;
        view_port_update(ctx->view_port);
    } else if(input->key == InputKeyRight) {
        ctx->page = (ctx->page + 1) % PassportPageCount;
        view_port_update(ctx->view_port);
    } else if(input->key == InputKeyLeft) {
        ctx->page = (ctx->page + PassportPageCount - 1) % PassportPageCount;
        view_port_update(ctx->view_port);
    } else if(input->key == InputKeyBack) {
        furi_semaphore_release(ctx->semaphore);
    }
}

// Filled chevrons are solid, the others are dotted so that the scale stays readable
static void draw_chevrons(Canvas* canvas, int32_t x, int32_t y, uint32_t count, uint32_t filled) {
    const int32_t half = CHEVRON_HEIGHT / 2;

    for(uint32_t i = 0; i < count; i++) {
        const int32_t left = x + (int32_t)i * CHEVRON_PITCH;
        for(int32_t row = -half; row <= half; row++) {
            const int32_t offset = half - (row < 0 ? -row : row);
            if(i < filled) {
                canvas_draw_line(
                    canvas, left + offset, y + half + row, left + offset + 1, y + half + row);
            } else if(row & 1) {
                canvas_draw_dot(canvas, left + offset, y + half + row);
            }
        }
    }
}

// To the nearest chevron, so that an unused band reads as full. Never down to zero while something
// is left, so that a nearly empty band does not read as an empty one
static uint32_t chevrons_for(uint32_t have, uint32_t total, uint32_t count) {
    if(!total || !have) return 0;
    if(have >= total) return count;
    const uint32_t filled = ((uint64_t)have * count + total / 2) / total;
    return filled ? filled : 1;
}

static void draw_page_marks(Canvas* canvas, uint8_t page) {
    const int32_t y = 57;
    const int32_t right = PASSPORT_RIGHT;
    const int32_t left = right - 25;

    // Arrows at both ends tell that the card has other pages
    canvas_draw_line(canvas, left, y, left + 2, y - 2);
    canvas_draw_line(canvas, left, y, left + 2, y + 2);
    canvas_draw_line(canvas, right, y, right - 2, y - 2);
    canvas_draw_line(canvas, right, y, right - 2, y + 2);

    for(uint8_t i = 0; i < PassportPageCount; i++) {
        const int32_t x = left + 6 + i * 5;
        if(i == page) {
            canvas_draw_box(canvas, x, y - 1, 3, 3);
        } else {
            canvas_draw_dot(canvas, x + 1, y);
        }
    }
}

static void draw_title(Canvas* canvas, const char* left, const char* right) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, PASSPORT_LEFT, 13, left);
    canvas_set_font(canvas, FontSecondary);
    if(right) {
        canvas_draw_str_aligned(canvas, PASSPORT_RIGHT, 13, AlignRight, AlignBottom, right);
    }
    canvas_draw_line(canvas, PASSPORT_LEFT, PASSPORT_RULE_Y, PASSPORT_RIGHT, PASSPORT_RULE_Y);
}

static void render_identity_page(Canvas* canvas, PassportContext* ctx) {
    DolphinStats* stats = ctx->stats;
    const Icon* portrait = NULL;
    const char* mood_str = NULL;
    char line[24];

    if(stats->butthurt <= 4) {
        portrait = &I_passport_happy_46x49;
        mood_str = "Sea: Calm";
    } else if(stats->butthurt <= 9) {
        portrait = &I_passport_okay_46x49;
        mood_str = "Sea: Swell";
    } else {
        portrait = &I_passport_bad_46x49;
        mood_str = "Sea: Storm";
    }

    furi_assert((stats->level > 0) && (stats->level <= DOLPHIN_LEVEL_COUNT + 1));
    canvas_draw_icon(canvas, 4, 4, portrait);

    const char* my_name = furi_hal_version_get_name_ptr();
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, PASSPORT_COLUMN, 13, my_name ? my_name : "Unknown");
    canvas_draw_line(canvas, PASSPORT_COLUMN, PASSPORT_RULE_Y, PASSPORT_RIGHT, PASSPORT_RULE_Y);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, PASSPORT_COLUMN, 25, mood_str);
    snprintf(line, sizeof(line), "Level %hu", stats->level);
    canvas_draw_str(canvas, PASSPORT_COLUMN, 35, line);

    const uint32_t count = (PASSPORT_RIGHT - PASSPORT_COLUMN + 2) / CHEVRON_PITCH;
    uint32_t filled = count;
    if(stats->level == DOLPHIN_LEVEL_COUNT + 1) {
        snprintf(line, sizeof(line), "Max level");
    } else {
        uint32_t xp_have = 0;
        uint32_t xp_target = 0;
        if(ctx->progress_total) {
            xp_have = stats->icounter;
            xp_target = DOLPHIN_LEVELS[DOLPHIN_LEVEL_COUNT - 1];
        } else {
            xp_have = dolphin_state_xp_above_last_levelup(stats->icounter);
            xp_target = dolphin_state_xp_to_levelup(stats->icounter) + xp_have;
        }
        // Here an empty gauge is a fair answer: this level has just begun
        filled = xp_target ? (uint64_t)xp_have * count / xp_target : 0;
        snprintf(line, sizeof(line), "%lu/%lu", xp_have, xp_target);
    }
    draw_chevrons(canvas, PASSPORT_COLUMN, 38, count, filled);
    canvas_set_font(canvas, FontBatteryPercent);
    canvas_draw_str(canvas, PASSPORT_COLUMN, 52, line);
    canvas_set_font(canvas, FontSecondary);
}

static void render_radio_page(Canvas* canvas) {
    const uint32_t count = (PASSPORT_RIGHT - PASSPORT_LEFT + 2) / CHEVRON_PITCH;
    char line[24];

    draw_title(canvas, "Radio budget", "EU, 1 h");

    FuriHalSubGhzBandStatus band;
    int32_t y = 25;
    for(size_t i = 0; furi_hal_subghz_policy_get_band(i, &band) && (i < 2); i++) {
        if(band.wait_ms) {
            snprintf(line, sizeof(line), "wait %lu min", (band.wait_ms + 59999) / 60000);
        } else {
            snprintf(line, sizeof(line), "%lu s left", band.remaining_ms / 1000);
        }
        canvas_draw_str(canvas, PASSPORT_LEFT, y, band.name);
        canvas_draw_str_aligned(canvas, PASSPORT_RIGHT, y, AlignRight, AlignBottom, line);
        draw_chevrons(
            canvas,
            PASSPORT_LEFT,
            y + 2,
            count,
            chevrons_for(band.remaining_ms, band.budget_ms, count));
        y += 18;
    }
}

static void render_firmware_page(Canvas* canvas) {
    const Version* version = furi_hal_version_get_firmware_version();
    char line[24];

    draw_title(canvas, version_get_firmware_origin(version), version_get_version(version));

    uint16_t api_major = 0;
    uint16_t api_minor = 0;
    furi_hal_info_get_api_version(&api_major, &api_minor);
    canvas_draw_str(canvas, PASSPORT_LEFT, 25, version_get_builddate(version));
    snprintf(line, sizeof(line), "API %hu.%hu", api_major, api_minor);
    canvas_draw_str_aligned(canvas, PASSPORT_RIGHT, 25, AlignRight, AlignBottom, line);

    const uint32_t minutes = furi_get_tick() / furi_kernel_get_tick_frequency() / 60;
    snprintf(line, sizeof(line), "Up %luh %02lum", minutes / 60, minutes % 60);
    canvas_draw_str(canvas, PASSPORT_LEFT, 36, line);
    snprintf(line, sizeof(line), "RAM %u KB", (unsigned int)(memmgr_get_free_heap() / 1024));
    canvas_draw_str_aligned(canvas, PASSPORT_RIGHT, 36, AlignRight, AlignBottom, line);

    const uint32_t crash_pc = furi_hal_rtc_get_register(FuriHalRtcRegisterFaultPc);
    if(crash_pc) {
        snprintf(line, sizeof(line), "Last crash %08lX", crash_pc);
    } else {
        snprintf(line, sizeof(line), "No crash recorded");
    }
    canvas_draw_str(canvas, PASSPORT_LEFT, 47, line);
}

static void render_callback(Canvas* canvas, void* _ctx) {
    PassportContext* ctx = _ctx;

    canvas_draw_icon(canvas, 0, 0, &I_passport_128x64);
    draw_page_marks(canvas, ctx->page);

    if(ctx->page == PassportPageRadio) {
        render_radio_page(canvas);
    } else if(ctx->page == PassportPageFirmware) {
        render_firmware_page(canvas);
    } else {
        render_identity_page(canvas, ctx);
    }
}

int32_t passport_app(void* p) {
    UNUSED(p);
    FuriSemaphore* semaphore = furi_semaphore_alloc(1, 0);
    ViewPort* view_port = view_port_alloc();

    Dolphin* dolphin = furi_record_open(RECORD_DOLPHIN);
    DolphinStats stats = dolphin_stats(dolphin);
    PassportContext* ctx = malloc(sizeof(PassportContext));
    ctx->stats = &stats;
    ctx->view_port = view_port;
    ctx->semaphore = semaphore;
    ctx->progress_total = false;
    ctx->page = PassportPageIdentity;
    furi_record_close(RECORD_DOLPHIN);
    view_port_draw_callback_set(view_port, render_callback, ctx);
    view_port_input_callback_set(view_port, input_callback, ctx);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);
    view_port_update(view_port);

    // The airtime budget and the uptime change while the card is open
    while(furi_semaphore_acquire(semaphore, furi_ms_to_ticks(PASSPORT_REFRESH_MS)) !=
          FuriStatusOk) {
        view_port_update(view_port);
    }

    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    furi_semaphore_free(semaphore);
    free(ctx);

    return 0;
}
