#include "ui/vp_radar_draw.h"

#include <stdio.h>
#include <string.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"
#include "core/vp_csvlog.h"
#include "core/vp_detect.h"
#include "core/vp_keys.h"
#include "core/vp_lang.h"
#include "core/vp_present.h"
#include "core/vp_telemetry.h"
#include "core/vp_text.h"
#include "ui/vp_widgets.h"
#include "law_enforcement_sniffer_icons.h"

// ============================================================================
// UI: RADAR VIEW, THE PICTURE
//   One text buffer on the stack serves the whole frame (RADAR_TEXT_CHARS: the longest line the view writes is the calibration's
//   "100%  <what it measures>", under 40 characters). Nothing here reads the shared state: everything comes from the model.
// ============================================================================

#define RADAR_TEXT_CHARS 48
#define ROW_STATUS       9 // baselines
#define ROW_CHANNEL      19
#define ROW_THRESHOLD    38
#define METER_TOP        22
#define METER_W          88
#define METER_H          8
#define COUNTERS_TOP     41
#define LAST_TOP         53
#define LAST_H           11
#define TEXT_RIGHT       126 // right aligned texts end here (their advance included)
#define HIT_METER_FULL_DBM (-40) // the meter of a detection: the one of the radar ends at the threshold, and every detection is over that

// The pills of the confirmed events, in the order the owner reads them: TDL, TUL, PMR; the counts are written in FontSecondary after
// the cap of the tag.
typedef struct {
    VpHitBand band;
    int32_t left;
    int32_t width;
} RadarCounter;

static const RadarCounter counters[] = {
    {VpHitTetraDl, 0, 42},
    {VpHitTetraUl, 43, 42},
    {VpHitPmr, 86, 42},
};

static const Icon* radar_band_glyph(VpHitBand band) {
    switch(band) {
    case VpHitTetraUl:
        return &I_t_ul;
    case VpHitTetraDl:
        return &I_t_dl;
    case VpHitPmr:
        return &I_t_pmr;
    default:
        return NULL;
    }
}

// Banner label of the alert: PMR or TETRA.
static const char* radar_alert_label(const UiSnapshot* snap) {
    return (vp_signal_class(snap->alert_kind, snap->alert_frequency) == SignalPmr) ? "PMR " : "TETRA ";
}

// The tag of what is measured now and how many channels its list has.
static const char* radar_channel_tag(const UiSnapshot* snap, uint32_t* total) {
    switch(snap->look.kind) {
    case KindPmr:
        *total = PMR_CHANNEL_COUNT;
        return "CH";
    case KindUplink:
        *total = snap->uplink_count;
        return "UL";
    default:
        *total = snap->uplink_count;
        return "DL";
    }
}

// "<before>381.43750<after>"
static void radar_put_freq(char* text, size_t cap, const char* before, uint32_t hz, const char* after) {
    snprintf(text, cap, "%s%lu.%05lu%s", before, vp_freq_whole_mhz(hz), vp_freq_frac_5(hz), after);
}

static void radar_text_right(Canvas* canvas, int32_t baseline, const char* text) {
    canvas_draw_str(canvas, TEXT_RIGHT - (int32_t)canvas_string_width(canvas, text), baseline, text);
}

// y 0 .. 10: the mode and the state of the alerts, or the inverted banner of an alert.
static void radar_draw_status(Canvas* canvas, const UiSnapshot* snap, char* text, size_t cap) {
    const VpLanguage language = snap->language;
    if(snap->alert_active) {
        canvas_draw_rbox(canvas, 0, 0, 128, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        radar_put_freq(text, cap, radar_alert_label(snap), snap->alert_frequency, "");
        canvas_draw_str(canvas, 2, ROW_STATUS, text);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontSecondary);
        return;
    }
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, ROW_STATUS, vp_lang_mode(language, snap->mode));
    canvas_set_font(canvas, FontSecondary);
    const VpStr state = snap->stealth ? VpStrRadarStealth : (snap->muted ? VpStrRadarMute : VpStrRadarLive);
    radar_text_right(canvas, ROW_STATUS, vp_str(language, state));
}

// y 12 .. 20: where the radio listens now and which channels of its list that covers ("UL 3-4/12"; without the length of the list when
// the line would be too long). Nothing to measure: no uplink found yet.
static void radar_draw_channel(Canvas* canvas, const UiSnapshot* snap, char* text, size_t cap) {
    const VpLook* look = &snap->look;
    if(look->freq == 0U) {
        snprintf(text, cap, "--- (%s)", vp_str(snap->language, VpStrRadarNoUplinks));
        canvas_draw_str(canvas, 2, ROW_CHANNEL, text);
        return;
    }
    radar_put_freq(text, cap, "", look->freq, " MHz");
    canvas_draw_str(canvas, 2, ROW_CHANNEL, text);
    const int32_t used = 2 + (int32_t)canvas_string_width(canvas, text) + 4;

    uint32_t total = 0;
    const char* tag = radar_channel_tag(snap, &total);
    const unsigned from = look->place + 1U;
    const unsigned to = look->place + look->count;
    const int length = (to > from) ? snprintf(text, cap, "%s %u-%u", tag, from, to) : snprintf(text, cap, "%s %u", tag, from);
    snprintf(&text[length], cap - (size_t)length, "/%lu", total);
    if(used + (int32_t)canvas_string_width(canvas, text) > TEXT_RIGHT) text[length] = '\0';
    radar_text_right(canvas, ROW_CHANNEL, text);
}

// y 22 .. 29: the S-meter, full at `full_dbm`, and the RSSI beside it.
static void radar_draw_meter(Canvas* canvas, int32_t rssi_dbm, int32_t full_dbm, char* text, size_t cap) {
    canvas_draw_frame(canvas, 0, METER_TOP, METER_W, METER_H);
    canvas_draw_box(canvas, 2, METER_TOP + 2, vp_meter_px(rssi_dbm, full_dbm, METER_W - 4U), METER_H - 4U);
    snprintf(text, cap, "%lddBm", rssi_dbm);
    radar_text_right(canvas, METER_TOP + METER_H - 1, text);
}

// y 22 .. 38: the level heard now, then the threshold and how it is set.
static void radar_draw_levels(Canvas* canvas, const UiSnapshot* snap, char* text, size_t cap) {
    const VpLanguage language = snap->language;
    const int32_t high = vp_threshold_high_dbm(snap->threshold_mode, snap->floors[snap->look.kind], snap->sensitivity, snap->manual_dbm);

    radar_draw_meter(canvas, snap->rssi_dbm, high, text, cap);

    snprintf(text, cap, "%s %ld dBm", vp_str(language, VpStrRadarThr), high);
    canvas_draw_str(canvas, 2, ROW_THRESHOLD, text);
    if(snap->threshold_mode == ThresholdAuto) {
        snprintf(text, cap, "%s %u", vp_str(language, VpStrRadarSens), (unsigned)snap->sensitivity);
    } else {
        snprintf(text, cap, "%s %d", vp_str(language, VpStrRadarMan), (int)snap->manual_dbm);
    }
    radar_text_right(canvas, ROW_THRESHOLD, text);
}

// y 0 .. 38 while a calibration runs: what it measures and how far it is.
static void radar_draw_calibration(Canvas* canvas, const UiSnapshot* snap, char* text, size_t cap) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, ROW_STATUS, AlignCenter, AlignBottom, vp_str(snap->language, VpStrCalibrating));
    canvas_set_font(canvas, FontSecondary);
    if(snap->look.freq != 0U) {
        snprintf(text, cap, "%lu.%05lu MHz  %ld dBm", vp_freq_whole_mhz(snap->look.freq), vp_freq_frac_5(snap->look.freq), snap->rssi_dbm);
        canvas_draw_str_aligned(canvas, 64, ROW_CHANNEL, AlignCenter, AlignBottom, text);
    }
    canvas_draw_frame(canvas, 8, METER_TOP, 112, METER_H);
    canvas_draw_box(canvas, 10, METER_TOP + 2, ((uint32_t)snap->calibrate_percent * 108U) / 100U, METER_H - 4U);
    // The run is named: the noise floor alone (quick), or the floor and the discovery of the stations (full).
    snprintf(
        text,
        cap,
        "%u%%  %s",
        (unsigned)snap->calibrate_percent,
        vp_str(snap->language, snap->calibrating_full ? VpStrCalFloorDiscovery : VpStrCalFloor));
    canvas_draw_str_aligned(canvas, 64, ROW_THRESHOLD, AlignCenter, AlignBottom, text);
}

// y 41 .. 63: the pills of the session's events and the LAST bar (the last hit, persistent until the next one).
static void radar_draw_telemetry(Canvas* canvas, const RadarModel* model, char* text, size_t cap) {
    const VpTelemetry* telemetry = &model->snap.telemetry;
    for(size_t i = 0; i < (sizeof(counters) / sizeof(counters[0])); i++) {
        vp_telemetry_count_text(vp_telemetry_count(telemetry, counters[i].band), text, cap);
        vp_widget_counter(canvas, counters[i].left, COUNTERS_TOP, counters[i].width, radar_band_glyph(counters[i].band), text);
    }

    const bool hot = model->last_hot;
    const bool hit = (telemetry->last_hit_band != VpHitNone);
    if(hot) {
        canvas_draw_rbox(canvas, 0, LAST_TOP, 128, LAST_H, 2);
    } else {
        canvas_draw_rframe(canvas, 0, LAST_TOP, 128, LAST_H, 2);
    }
    const int32_t tag_right = vp_widget_tag(canvas, 2, LAST_TOP + 1, &I_t_last, hit ? radar_band_glyph(telemetry->last_hit_band) : NULL, hot);
    canvas_set_color(canvas, hot ? ColorWhite : ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    const int32_t baseline = LAST_TOP + 8;
    if(!hit) {
        canvas_draw_str(canvas, tag_right + 5, baseline, "---");
    } else {
        radar_put_freq(text, cap, "", telemetry->last_hit_freq_hz, "");
        canvas_draw_str(canvas, tag_right + 5, baseline, text);
        // The RSSI and its unit, right aligned inside the bar.
        const int32_t unit_left = 125 - (int32_t)icon_get_width(&I_t_dbm) + 1;
        canvas_draw_icon(canvas, unit_left, baseline - (int32_t)icon_get_height(&I_t_dbm), &I_t_dbm);
        snprintf(text, cap, "%d", (int)telemetry->last_hit_rssi_dbm);
        canvas_draw_str(canvas, unit_left - 1 - (int32_t)canvas_string_width(canvas, text), baseline, text);
    }
    canvas_set_color(canvas, ColorBlack);
}

// The list of the keys, on the whole screen: what a short press of each does, then what a long one does.
#define KEY_ROWS  5U
#define KEY_ICONS 23 // the column of the keys, "3x OK" the widest of them
static const struct {
    const Icon* key;
    uint8_t does; // VpStr
} key_rows[2][KEY_ROWS] = {
    {{&I_k_updown, VpStrRowMode},
     {&I_k_sides, VpStrHits},
     {&I_k_ok, VpStrRowMute},
     {&I_k_ok3, VpStrRowStealth},
     {&I_k_back, VpStrRowCalibrateFull}},
    {{&I_k_up, VpStrKeys},
     {&I_k_down, VpStrRowStealth},
     {&I_k_sides, VpStrRowSensitivity},
     {&I_k_ok, VpStrKeysSettings},
     {&I_k_back, VpStrKeysExit}},
};

static void radar_draw_keys(Canvas* canvas, const UiSnapshot* snap) {
    const bool held = vp_keys_long(snap->keys_page);
    vp_widget_header(canvas, vp_str(snap->language, held ? VpStrKeysLong : VpStrKeysShort), held ? "2/2" : "1/2");
    int32_t baseline = 21;
    for(size_t i = 0; i < KEY_ROWS; i++, baseline += 10) {
        const Icon* key = key_rows[held][i].key;
        canvas_draw_icon(canvas, 1 + ((KEY_ICONS - (int32_t)icon_get_width(key)) / 2), baseline - 7, key);
        canvas_draw_str(canvas, KEY_ICONS + 5, baseline, vp_str(snap->language, (VpStr)key_rows[held][i].does));
    }
}

// y 0 .. 39: one transmission of the list: its channel, its peak, when it was and how long it lasted.
static void radar_draw_hit(Canvas* canvas, const UiSnapshot* snap, char* text, size_t cap) {
    const VpLanguage language = snap->language;
    const VpHit* hit = &snap->hit;
    const bool none = (hit->freq_hz == 0U);
    snprintf(text, cap, "%u/%u", none ? 0U : (unsigned)snap->hit_shown, (unsigned)snap->hit_count);
    vp_widget_header(canvas, vp_str(language, VpStrHits), text);
    if(none) {
        canvas_draw_str(canvas, 2, ROW_CHANNEL + 1, "---");
        return;
    }
    radar_put_freq(text, cap, "", hit->freq_hz, " MHz");
    canvas_draw_str(canvas, 2, ROW_CHANNEL + 1, text);
    snprintf(text, cap, (hit->band == VpHitPmr) ? "PMR CH %lu" : "TETRA", vp_csvlog_grid_channel(KindPmr, hit->freq_hz));
    radar_text_right(canvas, ROW_CHANNEL + 1, text);
    radar_draw_meter(canvas, hit->rssi_dbm, HIT_METER_FULL_DBM, text, cap);

    snprintf(text, cap, "%02u:%02u:%02u", hit->hour, hit->minute, hit->second);
    canvas_draw_str(canvas, 2, ROW_THRESHOLD, text);
    if(hit->on_air) {
        radar_text_right(canvas, ROW_THRESHOLD, vp_str(language, VpStrHitOnAir));
    } else {
        snprintf(
            text, cap, "%s %lu%s%lu s", vp_str(language, VpStrHitLasted), hit->lasted_ms / 1000U, vp_str(language, VpStrDecimalSeparator),
            (hit->lasted_ms % 1000U) / 100U);
        radar_text_right(canvas, ROW_THRESHOLD, text);
    }
}

void vp_radar_draw(Canvas* canvas, const RadarModel* model) {
    char text[RADAR_TEXT_CHARS];
    const UiSnapshot* snap = &model->snap;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(snap->keys_page != KeysHidden) {
        radar_draw_keys(canvas, snap);
        return;
    }
    if(snap->calibrating) {
        radar_draw_calibration(canvas, snap, text, sizeof(text));
    } else if(snap->hit_shown > 0U) {
        radar_draw_hit(canvas, snap, text, sizeof(text));
    } else {
        radar_draw_status(canvas, snap, text, sizeof(text));
        radar_draw_channel(canvas, snap, text, sizeof(text));
        radar_draw_levels(canvas, snap, text, sizeof(text));
    }
    radar_draw_telemetry(canvas, model, text, sizeof(text));
}
