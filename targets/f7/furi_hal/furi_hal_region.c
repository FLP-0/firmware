#include <furi_hal_region.h>
#include <furi_hal_region_i.h>
#include <furi.h>

// Sillage: the European Union table applies on every device, whatever its hardware
// region says and whatever a region file on the SD card holds. Same bands as rf_policy.
// Power is in dBm e.r.p. and duty cycle in percent, from bands 44b and 48 of Decision
// (EU) 2022/180. The firmware enforces the duty cycle through rf_policy; it cannot measure e.r.p.
static const FuriHalRegion furi_hal_region_eu = {
    .country_code = "EU",
    .bands_count = 2,
    .bands = {
        {
            .start = 433050000,
            .end = 434790000,
            .power_limit = 10,
            .duty_cycle = 10,
        },
        {
            .start = 868150000,
            .end = 868550000,
            .power_limit = 14,
            .duty_cycle = 1,
        }}};

void furi_hal_region_init(void) {
}

const FuriHalRegion* furi_hal_region_get(void) {
    return &furi_hal_region_eu;
}

void furi_hal_region_set(FuriHalRegion* region) {
    UNUSED(region);
}

bool furi_hal_region_is_provisioned(void) {
    return true;
}

const char* furi_hal_region_get_name(void) {
    return furi_hal_region_eu.country_code;
}

bool _furi_hal_region_is_frequency_allowed(uint32_t frequency) {
    return furi_hal_region_get_band(frequency) != NULL;
}

bool furi_hal_region_is_frequency_allowed(uint32_t frequency) {
    return _furi_hal_region_is_frequency_allowed(frequency);
}

const FuriHalRegionBand* furi_hal_region_get_band(uint32_t frequency) {
    const FuriHalRegion* region = furi_hal_region_get();

    for(size_t i = 0; i < region->bands_count; i++) {
        if(region->bands[i].start <= frequency && region->bands[i].end >= frequency) {
            return &region->bands[i];
        }
    }

    return NULL;
}
