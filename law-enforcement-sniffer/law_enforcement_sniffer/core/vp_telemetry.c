#include "core/vp_telemetry.h"

#include <string.h>

#include "core/vp_util.h"

void vp_telemetry_reset(VpTelemetry* telemetry) {
    memset(telemetry, 0, sizeof(*telemetry));
    telemetry->last_hit_band = VpHitNone;
}

VpHitBand vp_hit_band(ChannelKind kind, uint32_t freq_hz) {
    switch(kind) {
    case KindUplink:
        (void)freq_hz;
        return VpHitTetraUl;
    case KindDownlink:
        return VpHitTetraDl;
    case KindPmr:
        return VpHitPmr;
    default:
        return VpHitNone;
    }
}

// The counter of `band`, NULL for a band that has none.
static uint16_t* telemetry_counter(VpTelemetry* telemetry, VpHitBand band) {
    switch(band) {
    case VpHitTetraUl:
        return &telemetry->events_tetra_ul;
    case VpHitTetraDl:
        return &telemetry->events_tetra_dl;
    case VpHitPmr:
        return &telemetry->events_pmr;
    default:
        return NULL;
    }
}

void vp_telemetry_touch(VpTelemetry* telemetry, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm, uint32_t tick) {
    if(telemetry_counter(telemetry, band) == NULL) return;
    telemetry->last_hit_freq_hz = freq_hz;
    telemetry->last_hit_rssi_dbm = (int16_t)vp_clamp_i32(rssi_dbm, INT16_MIN, INT16_MAX);
    telemetry->last_hit_band = band;
    telemetry->last_hit_tick = tick;
}

bool vp_telemetry_record(VpTelemetry* telemetry, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm, uint32_t tick) {
    uint16_t* counter = telemetry_counter(telemetry, band);
    if(counter == NULL) return false;
    if(*counter < UINT16_MAX) (*counter)++; // saturates: a counter never wraps back to a small number
    vp_telemetry_touch(telemetry, band, freq_hz, rssi_dbm, tick);
    return true;
}

uint16_t vp_telemetry_count(const VpTelemetry* telemetry, VpHitBand band) {
    switch(band) {
    case VpHitTetraUl:
        return telemetry->events_tetra_ul;
    case VpHitTetraDl:
        return telemetry->events_tetra_dl;
    case VpHitPmr:
        return telemetry->events_pmr;
    default:
        return 0U;
    }
}

const char* vp_hit_band_name(VpHitBand band) {
    switch(band) {
    case VpHitTetraUl:
        return "TETRA UL";
    case VpHitTetraDl:
        return "TETRA DL";
    case VpHitPmr:
        return "PMR";
    default:
        return "NONE";
    }
}

void vp_telemetry_count_text(uint16_t count, char* out, size_t cap) {
    if(cap == 0U) return;
    if(cap < VP_COUNT_TEXT_CHARS) {
        out[0] = '\0';
        return;
    }
    char digits[10];
    const bool thousands = (count > 999U);
    const size_t length = vp_u32_to_dec(thousands ? (uint32_t)count / 1000U : (uint32_t)count, digits); // <= 3 digits ("65")
    memcpy(out, digits, length);
    size_t end = length;
    if(thousands) out[end++] = 'k';
    out[end] = '\0';
}

bool vp_telemetry_hot(const VpTelemetry* telemetry, uint32_t now, uint32_t hot_ticks) {
    if(telemetry->last_hit_band == VpHitNone) return false;
    return !vp_ticks_elapsed(now, telemetry->last_hit_tick, hot_ticks);
}
