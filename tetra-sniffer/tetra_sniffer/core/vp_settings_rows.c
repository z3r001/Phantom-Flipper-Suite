#include "core/vp_settings_rows.h"

#include <string.h>

#include "core/vp_config.h"
#include "core/vp_settings_text.h"
#include "core/vp_util.h"

_Static_assert(SENSITIVITY_MIN == 0, "The value index of the Sensitivity row is the sensitivity itself");
_Static_assert(SettingsItemCount >= SETTINGS_VISIBLE_ROWS, "The window of the settings screen must not be taller than the list");
_Static_assert(SettingsItemCount <= 99, "The position indicator of the header has room for two digits");

// The translated label of every row.
static const VpStr row_labels[SettingsItemCount] = {
    [SettingsItemAbout] = VpStrRowAbout,
    [SettingsItemReadReports] = VpStrRowReadReports,
    [SettingsItemNfcReport] = VpStrRowNfcReport,
    [SettingsItemMode] = VpStrRowMode,
    [SettingsItemAutoScan] = VpStrRowAutoScan,
    [SettingsItemAutoCal] = VpStrRowAutoCal,
    [SettingsItemThreshold] = VpStrRowThreshold,
    [SettingsItemSensitivity] = VpStrRowSensitivity,
    [SettingsItemManual] = VpStrRowManual,
    [SettingsItemMute] = VpStrRowMute,
    [SettingsItemStealth] = VpStrRowStealth,
    [SettingsItemSiren] = VpStrRowSirenVolume,
    [SettingsItemCustom] = VpStrRowCustom,
    [SettingsItemCustomFile] = VpStrRowCustomFile,
    [SettingsItemCalibrateQuick] = VpStrRowCalibrateQuick,
    [SettingsItemCalibrateFull] = VpStrRowCalibrateFull,
    [SettingsItemClearList] = VpStrRowClearList,
    [SettingsItemClearReports] = VpStrRowClearReports,
    [SettingsItemCsvLog] = VpStrRowCsvLog,
    [SettingsItemGps] = VpStrRowGps,
    [SettingsItemNoiseDl] = VpStrRowNoiseDl,
    [SettingsItemNoiseUl] = VpStrRowNoiseUl,
    [SettingsItemNoisePmr] = VpStrRowNoisePmr,
    [SettingsItemAntenna] = VpStrRowAntenna,
    [SettingsItemDebug] = VpStrRowDebug,
    [SettingsItemSafeMode] = VpStrRowSafeMode,
    [SettingsItemLanguage] = VpStrRowLanguage,
    [SettingsItemResetSettings] = VpStrRowResetSettings,
};

// The kind of every row: a switch only where the row is a real boolean.
static const SettingsKind row_kinds[SettingsItemCount] = {
    [SettingsItemAbout] = SettingsKindAbout,
    [SettingsItemReadReports] = SettingsKindAbout,
    [SettingsItemNfcReport] = SettingsKindSwitch,
    [SettingsItemMode] = SettingsKindChoice,
    [SettingsItemAutoScan] = SettingsKindChoice,
    [SettingsItemAutoCal] = SettingsKindChoice,
    [SettingsItemThreshold] = SettingsKindChoice,
    [SettingsItemSensitivity] = SettingsKindChoice,
    [SettingsItemManual] = SettingsKindChoice,
    [SettingsItemMute] = SettingsKindSwitch,
    [SettingsItemStealth] = SettingsKindSwitch,
    [SettingsItemSiren] = SettingsKindChoice,
    [SettingsItemCustom] = SettingsKindSwitch,
    [SettingsItemCustomFile] = SettingsKindChoice,
    [SettingsItemCalibrateQuick] = SettingsKindAction,
    [SettingsItemCalibrateFull] = SettingsKindAction,
    [SettingsItemClearList] = SettingsKindAction,
    [SettingsItemClearReports] = SettingsKindAction,
    [SettingsItemCsvLog] = SettingsKindSwitch,
    [SettingsItemGps] = SettingsKindSwitch,
    [SettingsItemNoiseDl] = SettingsKindLevel,
    [SettingsItemNoiseUl] = SettingsKindLevel,
    [SettingsItemNoisePmr] = SettingsKindLevel,
    [SettingsItemAntenna] = SettingsKindAntenna,
    [SettingsItemDebug] = SettingsKindSwitch,
    [SettingsItemSafeMode] = SettingsKindSwitch,
    [SettingsItemLanguage] = SettingsKindLanguage,
    [SettingsItemResetSettings] = SettingsKindAction,
};

static bool row_valid(SettingsItem which) {
    return (uint32_t)which < (uint32_t)SettingsItemCount;
}

const char* vp_settings_label(SettingsItem which, VpLanguage language) {
    if(!row_valid(which)) return "?";
    return vp_str(language, row_labels[which]);
}

SettingsKind vp_settings_kind(SettingsItem which) {
    return row_valid(which) ? row_kinds[which] : SettingsKindCount;
}

uint8_t vp_settings_value_count(const SettingsValues* values, SettingsItem which) {
    switch(which) {
    case SettingsItemCustomFile: // the chosen file and its neighbours: the arrows of the pill say where LEFT / RIGHT can go
        return (uint8_t)(1U + (values->custom.has_prev ? 1U : 0U) + (values->custom.has_next ? 1U : 0U));
    case SettingsItemMode:
        return (uint8_t)ModeCount;
    case SettingsItemSensitivity:
        return (uint8_t)(SENSITIVITY_MAX - SENSITIVITY_MIN + 1);
    case SettingsItemManual:
        return (uint8_t)(MANUAL_THRESHOLD_MAX - MANUAL_THRESHOLD_MIN + 1);
    case SettingsItemSiren:
        return (uint8_t)SirenLevelCount;
    case SettingsItemAutoScan:
        return (uint8_t)AutoScanCount;
    case SettingsItemAutoCal:
        return (uint8_t)AutoCalCount;
    case SettingsItemLanguage:
        return (uint8_t)VpLanguageCount;
    case SettingsItemThreshold:
        return 2U;
    default:
        return (vp_settings_kind(which) == SettingsKindSwitch) ? 2U : 1U;
    }
}

static uint8_t index_clamped(const SettingsValues* values, int32_t value, SettingsItem which) {
    return (uint8_t)vp_clamp_i32(value, 0, (int32_t)vp_settings_value_count(values, which) - 1);
}

bool vp_settings_row_visible(const SettingsValues* values, SettingsItem which) {
    (void)values; // every row is always shown
    return row_valid(which);
}

uint32_t vp_settings_visible_rows(const SettingsValues* values, SettingsItem* rows) {
    uint32_t count = 0;
    for(uint32_t i = 0; i < (uint32_t)SettingsItemCount; i++) {
        if(vp_settings_row_visible(values, (SettingsItem)i)) rows[count++] = (SettingsItem)i;
    }
    return count;
}

uint8_t vp_settings_value_index(const SettingsValues* values, SettingsItem which) {
    switch(which) {
    case SettingsItemMode:
        return index_clamped(values, (int32_t)values->mode, which);
    case SettingsItemThreshold:
        return (values->threshold_mode == ThresholdManual) ? 1U : 0U;
    case SettingsItemSensitivity:
        return index_clamped(values, (int32_t)values->sensitivity - SENSITIVITY_MIN, which);
    case SettingsItemManual:
        return index_clamped(values, (int32_t)values->manual_dbm - MANUAL_THRESHOLD_MIN, which);
    case SettingsItemMute:
        return values->muted ? 1U : 0U;
    case SettingsItemStealth:
        return values->stealth ? 1U : 0U;
    case SettingsItemAutoScan:
        return index_clamped(values, (int32_t)values->auto_scan, which);
    case SettingsItemAutoCal:
        return index_clamped(values, (int32_t)values->auto_calibration, which);
    case SettingsItemSiren:
        return index_clamped(values, (int32_t)values->siren_level, which);
    case SettingsItemCustom:
        return values->custom.on ? 1U : 0U;
    case SettingsItemCustomFile:
        return values->custom.has_prev ? 1U : 0U;
    case SettingsItemNfcReport:
        return values->nfc_report ? 1U : 0U;
    case SettingsItemCsvLog:
        return values->csv_log ? 1U : 0U;
    case SettingsItemGps:
        return (values->gps && !values->gps_locked) ? 1U : 0U;
    case SettingsItemDebug:
        return values->trace_enabled ? 1U : 0U;
    case SettingsItemSafeMode:
        return values->safe_mode ? 1U : 0U;
    case SettingsItemLanguage:
        return index_clamped(values, (int32_t)vp_language_position(values->language_pick), which);
    default:
        return 0U;
    }
}

const char* vp_settings_value_text_at(const SettingsValues* values, SettingsItem which, uint8_t index, char* scratch, size_t cap) {
    const VpLanguage language = values->language;
    if(!row_valid(which) || (index >= vp_settings_value_count(values, which))) return "";
    switch(which) {
    case SettingsItemMode:
        return vp_lang_mode(language, (AppMode)index);
    case SettingsItemThreshold:
        return vp_str(language, (index == 1U) ? VpStrManual : VpStrAuto);
    case SettingsItemSensitivity: // the margin over the noise floor that this sensitivity gives
        return vp_settings_format_number(MARGIN_MAX_DB - (SENSITIVITY_MIN + (int32_t)index), "+", " dB", scratch, cap);
    case SettingsItemManual:
        return vp_settings_format_number(MANUAL_THRESHOLD_MIN + (int32_t)index, "", "", scratch, cap);
    case SettingsItemSiren:
        return vp_lang_siren_level(language, (SirenLevel)index);
    case SettingsItemAutoScan: // Off, then the period in minutes
        if(index == (uint8_t)AutoScanOff) return vp_str(language, VpStrLevelOff);
        return vp_settings_format_number((int32_t)(vp_auto_scan_period_ms((VpAutoScan)index) / 60000U), "", " m", scratch, cap);
    case SettingsItemAutoCal: // the same way
        if(index == (uint8_t)AutoCalOff) return vp_str(language, VpStrLevelOff);
        return vp_settings_format_number((int32_t)(vp_auto_cal_period_ms((VpAutoCal)index) / 60000U), "", " m", scratch, cap);
    case SettingsItemLanguage:
        return vp_language_name(vp_language_at(index));
    case SettingsItemCustomFile: { // "3/7", "12/99+"; "--" for an empty folder
        if(values->custom.count == 0U) return "--";
        char digits[10];
        size_t at = vp_u32_to_dec((uint32_t)values->custom.rank + 1U, digits);
        if((at + 8U) > cap) return "";
        memcpy(scratch, digits, at);
        scratch[at++] = '/';
        const size_t total = vp_u32_to_dec(values->custom.count, digits);
        memcpy(&scratch[at], digits, total);
        at += total;
        if(values->custom.more) scratch[at++] = '+';
        scratch[at] = '\0';
        return scratch;
    }
    default:
        return ""; // a switch, an action, a read-only row: no value words of their own
    }
}

bool vp_settings_custom_browsing(const SettingsValues* values) {
    const VpMelodyChoice* custom = &values->custom;
    if(custom->kind != (uint8_t)MelodyEntryFile) return custom->count > 0U; // a folder or ".." is shown: never the file in use
    return custom->browsing;
}

void vp_settings_custom_note(const SettingsValues* values, char* out, size_t cap) {
    if(cap == 0U) return;
    out[0] = '\0';
    const VpMelodyChoice* custom = &values->custom;
    const VpLanguage language = values->language;
    const bool empty = (custom->count == 0U) || (custom->name[0] == '\0');
    const char* status = empty                                        ? vp_str(language, VpStrCustomNoFile) :
                         (custom->kind == (uint8_t)MelodyEntryUp)     ? vp_str(language, VpStrCustomUpHint) :
                         (custom->kind == (uint8_t)MelodyEntryFolder) ? vp_str(language, VpStrCustomOpenHint) :
                         !custom->valid                               ? vp_str(language, VpStrCustomInvalid) :
                         vp_settings_custom_browsing(values)          ? vp_str(language, VpStrCustomOkHint) :
                                                                        "";
    const size_t name_len = empty ? 0U : (vp_melody_name_len(custom->name) % MELODY_NAME_CHARS); // an unterminated array: no name
    size_t at = (name_len < cap) ? name_len : (cap - 1U);
    memcpy(out, custom->name, at);
    if((custom->kind == (uint8_t)MelodyEntryFolder) && !empty && ((at + 1U) < cap)) out[at++] = '/'; // a folder reads as one
    if((status[0] != '\0') && (at > 0U) && ((at + 3U) < cap)) {
        memcpy(&out[at], " - ", 3U);
        at += 3U;
    }
    const size_t status_len = strlen(status);
    const size_t room = cap - 1U - at;
    memcpy(&out[at], status, (status_len < room) ? status_len : room);
    at += (status_len < room) ? status_len : room;
    out[at] = '\0';
}

const char* vp_settings_gps_text(const SettingsValues* values, char* scratch, size_t cap) {
    if(!values->gps || values->gps_locked) return "";
    switch(values->gps_status) {
    case VpGpsBusy:
        return vp_str(values->language, VpStrGpsBusy);
    case VpGpsSearching:
        return vp_str(values->language, VpStrBusy);
    case VpGpsFixed:
        return vp_settings_format_number(values->gps_satellites, "", "", scratch, cap);
    default: // switched on, nothing heard yet (or Off while the thread winds down)
        return "--";
    }
}

const char* vp_settings_value_text(const SettingsValues* values, SettingsItem which, char* scratch, size_t cap) {
    switch(which) {
    case SettingsItemNoiseDl:
        return vp_settings_format_number(values->floors[KindDownlink], "", "", scratch, cap);
    case SettingsItemNoiseUl:
        return vp_settings_format_number(values->floors[KindUplink], "", "", scratch, cap);
    case SettingsItemNoisePmr:
        return vp_settings_format_number(values->floors[KindPmr], "", "", scratch, cap);
    case SettingsItemClearReports: // how many it deleted, for a moment once it ran
        return (values->reports_cleared >= 0) ? vp_settings_format_number(values->reports_cleared, "", "", scratch, cap) : "";
    case SettingsItemAntenna:
        return vp_lang_antenna(values->language, values->antenna);
    case SettingsItemGps: // the readout by its switch ("" while it is off)
        return vp_settings_gps_text(values, scratch, cap);
    default:
        return vp_settings_value_text_at(values, which, vp_settings_value_index(values, which), scratch, cap);
    }
}

SettingsEffect vp_settings_effect(const SettingsValues* values, SettingsItem which, SettingsAction action) {
    const SettingsEffect none = {.kind = SettingsEffectNone, .index = 0U};
    if(!row_valid(which)) return none;
    if(which == SettingsItemAbout) {
        // The accordion: OK long opens or closes it at once; a short OK is one of the three taps that do the same.
        if(action == SettingsActionOk) return (SettingsEffect){.kind = SettingsEffectAboutTap, .index = 0U};
        if(action == SettingsActionOkLong) return (SettingsEffect){.kind = SettingsEffectAboutToggle, .index = 0U};
        return none;
    }
    if(which == SettingsItemReadReports) {
        if(action == SettingsActionOk) return (SettingsEffect){.kind = SettingsEffectReportToggle, .index = 0U};
        if(action == SettingsActionLeft) return (SettingsEffect){.kind = SettingsEffectReportStep, .index = 0U};
        if(action == SettingsActionRight) return (SettingsEffect){.kind = SettingsEffectReportStep, .index = 1U};
        return none;
    }
    if(which == SettingsItemLanguage) {
        // Fourteen languages: LEFT / RIGHT walk the list (no wrap) without applying anything, OK applies the one shown
        const uint32_t at = vp_language_position(values->language_pick);
        if((action == SettingsActionLeft) && (at > 0U)) return (SettingsEffect){.kind = SettingsEffectLanguagePick, .index = (uint8_t)(at - 1U)};
        if((action == SettingsActionRight) && ((at + 1U) < (uint32_t)VpLanguageCount)) {
            return (SettingsEffect){.kind = SettingsEffectLanguagePick, .index = (uint8_t)(at + 1U)};
        }
        if((action == SettingsActionOk) && (values->language_pick != values->language)) return (SettingsEffect){.kind = SettingsEffectLanguageApply, .index = (uint8_t)at};
        return none;
    }
    if((which == SettingsItemGps) && values->gps_locked) return none;
    if(which == SettingsItemCustomFile) { // the folder decides: no wrap, nothing at either end; OK applies the shown file
        if((action == SettingsActionLeft) && values->custom.has_prev) return (SettingsEffect){.kind = SettingsEffectCustomFile, .index = 0U};
        if((action == SettingsActionRight) && values->custom.has_next) return (SettingsEffect){.kind = SettingsEffectCustomFile, .index = 1U};
        if((action == SettingsActionOk) && (values->custom.count > 0U)) return (SettingsEffect){.kind = SettingsEffectCustomApply, .index = 0U};
        return none;
    } // LEFT, RIGHT and OK do nothing without a dev board
    if(which == SettingsItemSafeMode) {
        // One way only: the app switches it on after a crash; the owner can only switch it off (OK or LEFT).
        const bool clear = values->safe_mode && ((action == SettingsActionOk) || (action == SettingsActionLeft));
        return clear ? (SettingsEffect){.kind = SettingsEffectClearSafeMode, .index = 0U} : none;
    }
    const SettingsKind kind = vp_settings_kind(which);
    const uint8_t count = vp_settings_value_count(values, which);
    const uint8_t index = vp_settings_value_index(values, which);
    switch(action) {
    case SettingsActionLeft:
        return ((count > 1U) && (index > 0U)) ? (SettingsEffect){.kind = SettingsEffectSet, .index = (uint8_t)(index - 1U)} : none;
    case SettingsActionRight:
        return ((count > 1U) && ((uint32_t)index + 1U < count)) ? (SettingsEffect){.kind = SettingsEffectSet, .index = (uint8_t)(index + 1U)} :
                                                                   none;
    case SettingsActionOk:
        if(kind == SettingsKindAction) return (SettingsEffect){.kind = SettingsEffectRun, .index = 0U};
        if(count == 2U) return (SettingsEffect){.kind = SettingsEffectSet, .index = (index == 0U) ? 1U : 0U};
        return none;
    default:
        return none;
    }
}

bool vp_settings_about_tap(SettingsTaps* taps, uint32_t now_ms) {
    // Ticks wrap after 49.7 days: the unsigned difference stays right across the wrap.
    if((taps->count == 0U) || ((uint32_t)(now_ms - taps->first_ms) > ABOUT_TAP_WINDOW_MS)) {
        taps->count = 1U;
        taps->first_ms = now_ms;
        return false;
    }
    taps->count++;
    if(taps->count < 3U) return false;
    taps->count = 0U;
    return true;
}

uint8_t vp_settings_level_bars(int32_t dbm) {
    const int32_t level = vp_clamp_i32(dbm, -130, 0); // the sum below can then never overflow
    return (uint8_t)vp_clamp_i32((level + 120) / 10, 0, 4);
}
