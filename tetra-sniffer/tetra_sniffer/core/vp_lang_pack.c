#include "core/vp_lang_pack.h"

#include <string.h>

// The key of every text: the name of its VpStr without "VpStr", in snake case, kept as a 16-bit hash (184 bytes in the
// image instead of 1.5 KB of names; vp_lang_pack_hash). The names are in the program only for the host tests and the tools
// (VP_HOST_TESTS), which check that every hash is the hash of its name and that no two collide. Changing a key breaks
// every pack: tests/check_source_contracts.py checks every pack against the names.
static const uint16_t key_hashes[VpStrCount] = {
    [VpStrRowMode] = 0x7C0FU, // row_mode
    [VpStrRowAutoScan] = 0x64B7U, // row_auto_scan
    [VpStrRowAutoCal] = 0x7868U, // row_auto_calibration
    [VpStrRowThreshold] = 0xD270U, // row_threshold
    [VpStrRowSensitivity] = 0x6E68U, // row_sensitivity
    [VpStrRowManual] = 0xCFA5U, // row_manual
    [VpStrRowMute] = 0xDEE2U, // row_mute
    [VpStrRowStealth] = 0x9997U, // row_stealth
    [VpStrRowSirenVolume] = 0x419DU, // row_siren_volume
    [VpStrRowCustom] = 0x6829U, // row_custom
    [VpStrRowCustomFile] = 0xFB37U, // row_custom_file
    [VpStrCustomNoFile] = 0x23D1U, // custom_no_file
    [VpStrCustomInvalid] = 0x61BAU, // custom_invalid
    [VpStrCustomOkHint] = 0x77F0U, // custom_ok_hint
    [VpStrCustomOpenHint] = 0xE83FU, // custom_open_hint
    [VpStrCustomUpHint] = 0x8BF1U, // custom_up_hint
    [VpStrRowCalibrateQuick] = 0x8FC0U, // row_calibrate_quick
    [VpStrRowCalibrateFull] = 0xBC57U, // row_calibrate_full
    [VpStrRowClearList] = 0x7815U, // row_clear_list
    [VpStrRowClearReports] = 0x7342U, // row_clear_reports
    [VpStrRowCsvLog] = 0x7CF4U, // row_csv_log
    [VpStrRowNoiseDl] = 0x3351U, // row_noise_dl
    [VpStrRowNoiseUl] = 0xFA1BU, // row_noise_ul
    [VpStrRowNoisePmr] = 0x8948U, // row_noise_pmr
    [VpStrRowAntenna] = 0x0933U, // row_antenna
    [VpStrRowDebug] = 0x539AU, // row_debug
    [VpStrRowSafeMode] = 0xEC08U, // row_safe_mode
    [VpStrRowLanguage] = 0x28C9U, // row_language
    [VpStrRowAbout] = 0xB0D6U, // row_about
    [VpStrSettingsTitle] = 0x7F4FU, // settings_title
    [VpStrOn] = 0x4EE4U, // on
    [VpStrOff] = 0x2130U, // off
    [VpStrAuto] = 0x31A9U, // auto
    [VpStrManual] = 0x2072U, // manual
    [VpStrModeHybrid] = 0x4BE5U, // mode_hybrid
    [VpStrModeTetra] = 0x44C4U, // mode_tetra
    [VpStrModePmr] = 0x4A50U, // mode_pmr
    [VpStrLevelOff] = 0x93E9U, // level_off
    [VpStrLevelLow] = 0x6430U, // level_low
    [VpStrLevelMid] = 0x533BU, // level_mid
    [VpStrLevelHigh] = 0x734AU, // level_high
    [VpStrBusy] = 0x3C7BU, // busy
    [VpStrAntennaInternal] = 0xC89FU, // antenna_internal
    [VpStrAntennaExternal] = 0x3013U, // antenna_external
    [VpStrRadarSens] = 0x5B93U, // radar_sens
    [VpStrRadarMan] = 0xAAB7U, // radar_man
    [VpStrRadarNoUplinks] = 0x63EAU, // radar_no_uplinks
    [VpStrRadarThr] = 0x9DBDU, // radar_thr
    [VpStrRadarLive] = 0xA3C4U, // radar_live
    [VpStrRadarMute] = 0x6D1BU, // radar_mute
    [VpStrRadarStealth] = 0x15E5U, // radar_stealth
    [VpStrCalibrating] = 0x395EU, // calibrating
    [VpStrCalFloor] = 0x0705U, // cal_floor
    [VpStrCalFloorDiscovery] = 0x8454U, // cal_floor_discovery
    [VpStrDisclaimer] = 0x1A5CU, // disclaimer
    [VpStrInfoVersion] = 0x3F68U, // info_version
    [VpStrInfoAppFile] = 0x023DU, // info_app_file
    [VpStrInfoHeap] = 0x408AU, // info_heap
    [VpStrInfoFree] = 0x7BDEU, // info_free
    [VpStrInfoOf] = 0x6E03U, // info_of
    [VpStrInfoHeapMin] = 0xCA38U, // info_heap_min
    [VpStrInfoFirmware] = 0xD5BCU, // info_firmware
    [VpStrInfoRadio] = 0xA4A9U, // info_radio
    [VpStrInfoRadioInternal] = 0x70D7U, // info_radio_internal
    [VpStrInfoRadioExternal] = 0xB38CU, // info_radio_external
    [VpStrInfoUnknown] = 0x4A58U, // info_unknown
    [VpStrDecimalSeparator] = 0x5FF0U, // decimal_separator
    [VpStrRowGps] = 0x1AC1U, // row_gps
    [VpStrGpsNote] = 0xB49FU, // gps_note
    [VpStrGpsBusy] = 0xD841U, // gps_busy
    [VpStrBuildLabel] = 0x16DAU, // build_label
    [VpStrBuildTime] = 0x5899U, // build_time
    [VpStrBuildWeek] = 0x85D8U, // build_week
    [VpStrBuildNone] = 0xFC4AU, // build_none
    [VpStrRowResetSettings] = 0xE03CU, // row_reset_settings
    [VpStrKeysShort] = 0xDEB5U, // keys_short
    [VpStrKeysLong] = 0xCC89U, // keys_long
    [VpStrKeys] = 0xF187U, // keys
    [VpStrKeysSettings] = 0x7D24U, // keys_settings
    [VpStrKeysExit] = 0xEF8BU, // keys_exit
    [VpStrHits] = 0xB723U, // hits
    [VpStrHitLasted] = 0x52A8U, // hit_lasted
    [VpStrHitOnAir] = 0x0899U, // hit_on_air
    [VpStrRowReadReports] = 0xAAFBU, // row_read_reports
    [VpStrReportsNone] = 0x0E36U, // reports_none
    [VpStrSignalStrong] = 0x8EC8U, // signal_strong
    [VpStrSignalMedium] = 0x1E6DU, // signal_medium
    [VpStrSignalWeak] = 0x94DEU, // signal_weak
    [VpStrRowNfcReport] = 0x42B6U, // row_nfc_report
    [VpStrNfcTouch] = 0x50E3U, // nfc_touch
};

#ifdef VP_HOST_TESTS
static const char* const keys[VpStrCount] = {
    [VpStrRowMode] = "row_mode",
    [VpStrRowAutoScan] = "row_auto_scan",
    [VpStrRowAutoCal] = "row_auto_calibration",
    [VpStrRowThreshold] = "row_threshold",
    [VpStrRowSensitivity] = "row_sensitivity",
    [VpStrRowManual] = "row_manual",
    [VpStrRowMute] = "row_mute",
    [VpStrRowStealth] = "row_stealth",
    [VpStrRowSirenVolume] = "row_siren_volume",
    [VpStrRowCustom] = "row_custom",
    [VpStrRowCustomFile] = "row_custom_file",
    [VpStrCustomNoFile] = "custom_no_file",
    [VpStrCustomInvalid] = "custom_invalid",
    [VpStrCustomOkHint] = "custom_ok_hint",
    [VpStrCustomOpenHint] = "custom_open_hint",
    [VpStrCustomUpHint] = "custom_up_hint",
    [VpStrRowCalibrateQuick] = "row_calibrate_quick",
    [VpStrRowCalibrateFull] = "row_calibrate_full",
    [VpStrRowClearList] = "row_clear_list",
    [VpStrRowClearReports] = "row_clear_reports",
    [VpStrRowCsvLog] = "row_csv_log",
    [VpStrRowNoiseDl] = "row_noise_dl",
    [VpStrRowNoiseUl] = "row_noise_ul",
    [VpStrRowNoisePmr] = "row_noise_pmr",
    [VpStrRowAntenna] = "row_antenna",
    [VpStrRowDebug] = "row_debug",
    [VpStrRowSafeMode] = "row_safe_mode",
    [VpStrRowLanguage] = "row_language",
    [VpStrRowAbout] = "row_about",
    [VpStrSettingsTitle] = "settings_title",
    [VpStrOn] = "on",
    [VpStrOff] = "off",
    [VpStrAuto] = "auto",
    [VpStrManual] = "manual",
    [VpStrModeHybrid] = "mode_hybrid",
    [VpStrModeTetra] = "mode_tetra",
    [VpStrModePmr] = "mode_pmr",
    [VpStrLevelOff] = "level_off",
    [VpStrLevelLow] = "level_low",
    [VpStrLevelMid] = "level_mid",
    [VpStrLevelHigh] = "level_high",
    [VpStrBusy] = "busy",
    [VpStrAntennaInternal] = "antenna_internal",
    [VpStrAntennaExternal] = "antenna_external",
    [VpStrRadarSens] = "radar_sens",
    [VpStrRadarMan] = "radar_man",
    [VpStrRadarNoUplinks] = "radar_no_uplinks",
    [VpStrRadarThr] = "radar_thr",
    [VpStrRadarLive] = "radar_live",
    [VpStrRadarMute] = "radar_mute",
    [VpStrRadarStealth] = "radar_stealth",
    [VpStrCalibrating] = "calibrating",
    [VpStrCalFloor] = "cal_floor",
    [VpStrCalFloorDiscovery] = "cal_floor_discovery",
    [VpStrDisclaimer] = "disclaimer",
    [VpStrInfoVersion] = "info_version",
    [VpStrInfoAppFile] = "info_app_file",
    [VpStrInfoHeap] = "info_heap",
    [VpStrInfoFree] = "info_free",
    [VpStrInfoOf] = "info_of",
    [VpStrInfoHeapMin] = "info_heap_min",
    [VpStrInfoFirmware] = "info_firmware",
    [VpStrInfoRadio] = "info_radio",
    [VpStrInfoRadioInternal] = "info_radio_internal",
    [VpStrInfoRadioExternal] = "info_radio_external",
    [VpStrInfoUnknown] = "info_unknown",
    [VpStrDecimalSeparator] = "decimal_separator",
    [VpStrRowGps] = "row_gps",
    [VpStrGpsNote] = "gps_note",
    [VpStrGpsBusy] = "gps_busy",
    [VpStrBuildLabel] = "build_label",
    [VpStrBuildTime] = "build_time",
    [VpStrBuildWeek] = "build_week",
    [VpStrBuildNone] = "build_none",
    [VpStrRowResetSettings] = "row_reset_settings",
    [VpStrKeysShort] = "keys_short",
    [VpStrKeysLong] = "keys_long",
    [VpStrKeys] = "keys",
    [VpStrKeysSettings] = "keys_settings",
    [VpStrKeysExit] = "keys_exit",
    [VpStrHits] = "hits",
    [VpStrHitLasted] = "hit_lasted",
    [VpStrHitOnAir] = "hit_on_air",
    [VpStrRowReadReports] = "row_read_reports",
    [VpStrReportsNone] = "reports_none",
    [VpStrSignalStrong] = "signal_strong",
    [VpStrSignalMedium] = "signal_medium",
    [VpStrSignalWeak] = "signal_weak",
    [VpStrRowNfcReport] = "row_nfc_report",
    [VpStrNfcTouch] = "nfc_touch",
};
#endif

size_t vp_lang_pack_bytes(size_t file_length) {
    return sizeof(VpLangPack) + file_length + 1U;
}

uint16_t vp_lang_pack_hash(const char* key, size_t length) {
    uint32_t hash = 0x811C9DC5U; // FNV-1a
    for(size_t i = 0; i < length; i++) hash = (hash ^ (uint8_t)key[i]) * 0x01000193U;
    return (uint16_t)((hash >> 16) ^ (hash & 0xFFFFU));
}

#ifdef VP_HOST_TESTS
uint16_t vp_lang_pack_key_hash(VpStr id) {
    return ((uint32_t)id < (uint32_t)VpStrCount) ? key_hashes[id] : 0U;
}

const char* vp_lang_pack_key(VpStr id) {
    return ((uint32_t)id < (uint32_t)VpStrCount) ? keys[id] : NULL;
}
#endif

static bool pack_text_valid(const char* text, size_t length) {
    if((length == 0U) || (length > LANG_PACK_VALUE_MAX) || (text[0] == ' ') || (text[length - 1U] == ' ')) return false;
    for(size_t i = 0; i < length; i++) {
        if((text[i] < 0x20) || (text[i] > 0x7E)) return false;
    }
    return true;
}

static int32_t pack_key_index(const char* key, size_t length) {
    if(length == 0U) return -1;
    const uint16_t hash = vp_lang_pack_hash(key, length);
    for(uint32_t id = 0; id < (uint32_t)VpStrCount; id++) {
        if(key_hashes[id] == hash) return (int32_t)id;
    }
    return -1;
}

// One line (without its end) of the pack: a comment, an empty line, or key=text (the text is cut out in place).
static void pack_line(VpLangPack* pack, size_t start, size_t end, VpLangPackParse* result) {
    char* line = &pack->text[start];
    size_t length = end - start;
    if((length > 0U) && (line[length - 1U] == '\r')) length--; // CR LF
    if((length == 0U) || (line[0] == '#')) return;
    const char* equals = memchr(line, '=', length);
    if(equals == NULL) {
        result->invalid++;
        return;
    }
    const size_t key_length = (size_t)(equals - line);
    const size_t text_start = key_length + 1U;
    const int32_t id = pack_key_index(line, key_length);
    if(id < 0) {
        result->unknown++;
        return;
    }
    if(!pack_text_valid(&line[text_start], length - text_start)) {
        result->invalid++;
        return;
    }
    if(pack->offset[id] != 0U) {
        result->duplicate++;
        return;
    }
    line[length] = '\0'; // the end of the line (or its CR) becomes the end of the text
    pack->offset[id] = (uint16_t)(start + text_start + 1U);
    result->accepted++;
}

VpLangPackParse vp_lang_pack_parse(VpLangPack* pack, VpLanguage language) {
    VpLangPackParse result = {.header_ok = false, .accepted = 0U, .unknown = 0U, .duplicate = 0U, .invalid = 0U};
    pack->language = language;
    memset(pack->offset, 0, sizeof(pack->offset));
    const size_t length = (pack->length < LANG_PACK_FILE_MAX) ? pack->length : LANG_PACK_FILE_MAX;
    pack->text[length] = '\0';
    size_t start = 0;
    bool first = true;
    while(start < length) {
        const char* newline = memchr(&pack->text[start], '\n', length - start);
        const size_t end = (newline != NULL) ? (size_t)(newline - pack->text) : length;
        if(first) {
            size_t line_length = end - start;
            if((line_length > 0U) && (pack->text[end - 1U] == '\r')) line_length--;
            result.header_ok = (line_length == strlen(LANG_PACK_MAGIC_LINE)) && (memcmp(&pack->text[start], LANG_PACK_MAGIC_LINE, line_length) == 0);
            if(!result.header_ok) return result; // not a pack: nothing is taken from it
            first = false;
        } else {
            pack_line(pack, start, end, &result);
        }
        start = end + 1U;
    }
    return result;
}

const char* vp_lang_pack_text(const VpLangPack* pack, VpLanguage language, VpStr id) {
    if((pack == NULL) || (pack->language != language) || ((uint32_t)id >= (uint32_t)VpStrCount)) return NULL;
    const uint16_t offset = pack->offset[id];
    return (offset == 0U) ? NULL : &pack->text[offset - 1U];
}
