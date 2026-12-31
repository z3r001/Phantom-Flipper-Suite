#include "core/vp_lang.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_datetime.h"
#include "core/vp_lang_pack.h"

// One row per text: X(id, Romanian, English). The rows are one list, expanded three times: into one block of characters (every
// text with its NUL, one after the other), into the 16-bit offsets of each text in that block and into a count; a pointer would
// cost 4 bytes per text, an offset costs 2 (the image must stay under 74,000 B). The count must equal VpStrCount and an id written twice is
// an error (-Woverride-init), so the table cannot slip against the enum; tests/test_lang.inc checks that every cell is filled,
// printable ASCII and that the two columns differ where the languages do. The widths noted in core/vp_lang.h were measured with the
// Flipper's fonts.
#define VP_STRINGS(X) \
    /* ---- settings: labels ---- */ \
    X(VpStrRowMode, "Mod", "Mode") \
    X(VpStrRowAutoScan, "Scan auto", "Auto Scan") \
    X(VpStrRowAutoCal, "Calibrare auto", "Auto Calib.") \
    X(VpStrRowThreshold, "Prag", "Threshold") \
    X(VpStrRowSensitivity, "Sensibilitate", "Sensitivity") \
    X(VpStrRowManual, "Prag manual", "Manual Level") \
    X(VpStrRowMute, "Alerte mute", "Mute Alerts") \
    X(VpStrRowStealth, "Mod discret", "Stealth Mode") \
    X(VpStrRowSirenVolume, "Volum sirena", "Siren Volume") \
    X(VpStrRowCustom, "Custom", "Custom") \
    X(VpStrRowCustomFile, "Fisier sunet", "Custom File") \
    X(VpStrCustomNoFile, "Nicio melodie valida in sounds/", "No valid melody in sounds/") \
    X(VpStrCustomInvalid, "invalid, sirena standard", "invalid, built-in siren") \
    X(VpStrCustomOkHint, "OK = o alegi", "OK = use it") \
    X(VpStrCustomOpenHint, "OK = deschide", "OK = open") \
    X(VpStrCustomUpHint, "OK/Back = sus", "OK/Back = up") \
    X(VpStrRowCalibrateQuick, "Calibrare rapida", "Quick Calibration") \
    X(VpStrRowCalibrateFull, "Calibrare completa", "Full Calibration") /* the noise floor and the discovery of the stations */ \
    X(VpStrRowClearList, "Sterge lista uplink", "Clear Uplink List") \
    X(VpStrRowReadReports, "Citeste rapoarte", "Read Reports") \
    X(VpStrRowNfcReport, "Raport NFC", "NFC Report") \
    X(VpStrRowClearReports, "Sterge rapoartele", "Clear Reports") \
    X(VpStrRowCsvLog, "Jurnal CSV", "CSV Log") \
    /* "Fond" = "zgomot de fond" (the noise floor): "Zgomot PMR" (64 px) would overrun the level control that begins at x 72 */ \
    X(VpStrRowNoiseDl, "Fond DL", "Noise DL") \
    X(VpStrRowNoiseUl, "Fond UL", "Noise UL") \
    X(VpStrRowNoisePmr, "Fond PMR", "Noise PMR") \
    X(VpStrRowAntenna, "Antena", "Antenna") \
    X(VpStrRowDebug, "Jurnal depanare", "Debug Trace") \
    X(VpStrRowSafeMode, "Mod sigur", "Safe Mode") \
    X(VpStrRowLanguage, "Limba", "Language") \
    /* the label of the About accordion (80 px in both languages: it ends 16 px before the chevron) */ \
    X(VpStrRowAbout, "De Ciocanul lui Calin", "By Ciocanul lui Calin") \
    X(VpStrSettingsTitle, "SETARI", "SETTINGS") \
    /* ---- settings: values ---- */ \
    X(VpStrOn, "Da", "On") \
    X(VpStrOff, "Nu", "Off") \
    X(VpStrAuto, "Auto", "Auto") \
    X(VpStrManual, "Manual", "Manual") \
    X(VpStrModeHybrid, "Hibrid", "Hybrid") \
    X(VpStrModeTetra, "TETRA", "TETRA") \
    X(VpStrModePmr, "PMR", "PMR") \
    X(VpStrLevelOff, "Oprit", "Off") \
    X(VpStrLevelLow, "Mic", "Low") \
    X(VpStrLevelMid, "Mediu", "Mid") /* "Mid" leaves "Siren Volume" room for its pill */ \
    X(VpStrLevelHigh, "Mare", "High") \
    X(VpStrBusy, "...", "...") \
    X(VpStrAntennaInternal, "Interna", "Internal") \
    X(VpStrAntennaExternal, "Externa", "External") \
    /* ---- radar ---- */ \
    X(VpStrRadarSens, "Sensib.", "Sens") \
    X(VpStrRadarMan, "Manual", "Manual") \
    X(VpStrRadarNoUplinks, "fara uplink-uri", "no uplinks") \
    X(VpStrRadarThr, "PRAG", "THR") \
    X(VpStrRadarLive, "ACTIV", "LIVE") \
    X(VpStrRadarMute, "MUT", "MUTE") \
    X(VpStrRadarStealth, "DISCRET", "STEALTH") \
    /* ---- calibration ---- */ \
    X(VpStrCalibrating, "CALIBRARE", "CALIBRATING") \
    X(VpStrCalFloor, "zgomot de fond", "noise floor") \
    X(VpStrCalFloorDiscovery, "zgomot + descoperire", "noise floor + discovery") \
    /* ---- the About accordion (wrapped to the width of the screen when it is drawn) ---- */ \
    X(VpStrDisclaimer, "Avertisment: merge cel mai bine cu placa de dezvoltare si antena externe.", "Disclaimer: Works best with an external dev board and external antenna.") \
    X(VpStrInfoVersion, "Versiune", "Version") \
    X(VpStrInfoAppFile, "Fisierul aplicatiei", "App file") \
    X(VpStrInfoHeap, "Memorie", "Heap") \
    X(VpStrInfoFree, "libera", "free") \
    X(VpStrInfoOf, "din", "of") \
    X(VpStrInfoHeapMin, "Minimul de memorie libera", "Lowest free heap") \
    X(VpStrInfoFirmware, "Firmware", "Firmware") \
    X(VpStrInfoRadio, "Radio", "Radio") \
    X(VpStrInfoRadioInternal, "CC1101 intern", "internal CC1101") \
    X(VpStrInfoRadioExternal, "CC1101 extern", "external CC1101") \
    X(VpStrInfoUnknown, "necunoscut", "unknown") \
    X(VpStrDecimalSeparator, ",", ".") \
    /* ---- the GPS ---- */ \
    X(VpStrRowGps, "GPS", "GPS") \
    X(VpStrGpsNote, "Necesita placa de dezvoltare externa cu modul GPS.", "Needs an external dev board with a GPS module.") \
    X(VpStrGpsBusy, "Ocupat", "Busy") \
    X(VpStrBuildLabel, "Build", "Build") \
    X(VpStrBuildTime, "ora", "at") \
    X(VpStrBuildWeek, "saptamana", "week") \
    X(VpStrBuildNone, "Build: -", "Build: -") \
    X(VpStrRowResetSettings, "Reseteaza setarile", "Reset Settings") \
    /* ---- the pages over the radar ---- */ \
    X(VpStrKeysShort, "Apasare scurta", "Short press") \
    X(VpStrKeysLong, "Apasare lunga", "Long press") \
    X(VpStrKeys, "Lista de butoane", "List of keys") \
    X(VpStrKeysSettings, "Setari", "Settings") \
    X(VpStrKeysExit, "Iesire", "Exit") \
    X(VpStrHits, "Detectii", "Detections") \
    X(VpStrHitLasted, "Durata", "Lasted") \
    X(VpStrHitOnAir, "In emisie", "On the air") \
    X(VpStrReportsNone, "Niciun raport de citit.", "No report to read.") \
    X(VpStrSignalStrong, "semnal puternic", "strong signal") \
    X(VpStrSignalMedium, "semnal mediu", "medium signal") \
    X(VpStrSignalWeak, "semnal slab", "weak signal") \
    X(VpStrNfcTouch, "Atinge cu telefonul", "Tap with your phone") \
/* the end of the list */

typedef struct {
#define VP_STR_FIELDS(id, ro, en) char id##_ro[sizeof(ro)]; char id##_en[sizeof(en)];
    VP_STRINGS(VP_STR_FIELDS)
#undef VP_STR_FIELDS
} LangBlob;
_Static_assert(sizeof(LangBlob) <= UINT16_MAX, "every text is reached with a 16-bit offset");

static const LangBlob blob = {
#define VP_STR_VALUES(id, ro, en) ro, en,
    VP_STRINGS(VP_STR_VALUES)
#undef VP_STR_VALUES
};

static const uint16_t offsets[VpStrCount][VP_LANGUAGE_BUILTIN] = {
#define VP_STR_OFFSETS(id, ro, en) [id] = {offsetof(LangBlob, id##_ro), offsetof(LangBlob, id##_en)},
    VP_STRINGS(VP_STR_OFFSETS)
#undef VP_STR_OFFSETS
};

enum {
#define VP_STR_ONE(id, ro, en) +1
    LANG_ROWS = 0 VP_STRINGS(VP_STR_ONE)
#undef VP_STR_ONE
};
_Static_assert(LANG_ROWS == (int)VpStrCount, "one row of texts per VpStr");


// The names of the days (Monday first) and of the months, in both languages (Romanian without diacritics: the fonts are ASCII).
static const char* const weekday_names[7][VP_LANGUAGE_BUILTIN] = {
    {"luni", "Monday"},
    {"marti", "Tuesday"},
    {"miercuri", "Wednesday"},
    {"joi", "Thursday"},
    {"vineri", "Friday"},
    {"sambata", "Saturday"},
    {"duminica", "Sunday"},
};
static const char* const month_names[12][VP_LANGUAGE_BUILTIN] = {
    {"ianuarie", "January"},
    {"februarie", "February"},
    {"martie", "March"},
    {"aprilie", "April"},
    {"mai", "May"},
    {"iunie", "June"},
    {"iulie", "July"},
    {"august", "August"},
    {"septembrie", "September"},
    {"octombrie", "October"},
    {"noiembrie", "November"},
    {"decembrie", "December"},
};

static VpLanguage language_or_default(VpLanguage language) {
    return ((uint32_t)language < (uint32_t)VpLanguageCount) ? language : VP_LANGUAGE_DEFAULT;
}

static const VpLangPack* active_pack = NULL; // see vp_lang_use_pack

uint32_t vp_language_builtin(VpLanguage language) {
    return (language_or_default(language) == VpLanguageRo) ? (uint32_t)VpLanguageRo : (uint32_t)VpLanguageEn;
}

void vp_lang_use_pack(const struct VpLangPack* pack) {
    active_pack = pack;
}

const char* vp_str(VpLanguage language, VpStr id) {
    if((uint32_t)id >= (uint32_t)VpStrCount) return "?";
    const VpLanguage lang = language_or_default(language);
    if((uint32_t)lang >= VP_LANGUAGE_BUILTIN) {
        const char* packed = vp_lang_pack_text(active_pack, lang, id);
        if(packed != NULL) return packed;
    }
    return (const char*)&blob + offsets[id][vp_language_builtin(lang)];
}

// The Language row, in the order of the languages' own names (English first).
static const VpLanguage row_order[VpLanguageCount] = {
    VpLanguageEn, VpLanguageDa, VpLanguageDe, VpLanguageEs, VpLanguageFr, VpLanguageIt, VpLanguageHu,
    VpLanguageNl, VpLanguageNo, VpLanguagePl, VpLanguagePt, VpLanguageRo, VpLanguageFi, VpLanguageSv,
};
static const char* const own_names[VpLanguageCount] = {
    [VpLanguageRo] = "Romana", [VpLanguageEn] = "English", [VpLanguageDa] = "Dansk", [VpLanguageDe] = "Deutsch",
    [VpLanguageEs] = "Espanol", [VpLanguageFi] = "Suomi", [VpLanguageFr] = "Francais", [VpLanguageHu] = "Magyar",
    [VpLanguageIt] = "Italiano", [VpLanguageNl] = "Nederlands", [VpLanguageNo] = "Norsk", [VpLanguagePl] = "Polski",
    [VpLanguagePt] = "Portugues", [VpLanguageSv] = "Svenska",
};
static const char* const tokens[VpLanguageCount] = {
    [VpLanguageRo] = "ro", [VpLanguageEn] = "en", [VpLanguageDa] = "da", [VpLanguageDe] = "de", [VpLanguageEs] = "es",
    [VpLanguageFi] = "fi", [VpLanguageFr] = "fr", [VpLanguageHu] = "hu", [VpLanguageIt] = "it", [VpLanguageNl] = "nl",
    [VpLanguageNo] = "no", [VpLanguagePl] = "pl", [VpLanguagePt] = "pt", [VpLanguageSv] = "sv",
};

VpLanguage vp_language_at(uint32_t position) {
    return row_order[(position < (uint32_t)VpLanguageCount) ? position : ((uint32_t)VpLanguageCount - 1U)];
}

uint32_t vp_language_position(VpLanguage language) {
    const VpLanguage lang = language_or_default(language);
    for(uint32_t position = 0; position < (uint32_t)VpLanguageCount; position++) {
        if(row_order[position] == lang) return position;
    }
    return 0U;
}

const char* vp_language_name(VpLanguage language) {
    return own_names[language_or_default(language)];
}

const char* vp_language_token(VpLanguage language) {
    return tokens[language_or_default(language)];
}

const char* vp_lang_mode(VpLanguage language, AppMode mode) {
    switch(mode) {
    case ModeHybrid:
        return vp_str(language, VpStrModeHybrid);
    case ModeMonitorUl:
        return vp_str(language, VpStrModeTetra);
    case ModePmr:
        return vp_str(language, VpStrModePmr);
    default:
        return "?";
    }
}

const char* vp_lang_siren_level(VpLanguage language, SirenLevel level) {
    switch(level) {
    case SirenOff:
        return vp_str(language, VpStrLevelOff);
    case SirenLow:
        return vp_str(language, VpStrLevelLow);
    case SirenMid:
        return vp_str(language, VpStrLevelMid);
    case SirenHigh:
        return vp_str(language, VpStrLevelHigh);
    default:
        return "?";
    }
}

const char* vp_lang_antenna(VpLanguage language, VpRadioSource source) {
    return vp_str(language, (source == VpRadioExternal) ? VpStrAntennaExternal : VpStrAntennaInternal);
}

const char* vp_lang_build_text(VpLanguage language, const char* stamp, char* out, size_t cap) {
    if(cap == 0U) return "";
    const VpLanguage lang = language_or_default(language);
    const uint32_t column = vp_language_builtin(lang); // a pack language says the build in English
    VpDateTime when;
    if(!vp_build_datetime(stamp, &when)) {
        snprintf(out, cap, "%s", vp_str((VpLanguage)column, VpStrBuildNone));
        return out;
    }
    const uint8_t weekday = vp_weekday(when.year, when.month, when.day);
    const uint8_t week = vp_iso_week(when.year, when.month, when.day);
    const int written = snprintf(
        out,
        cap,
        "%s: %s, %u %s %u, %s %02u:%02u, %s %u",
        vp_str((VpLanguage)column, VpStrBuildLabel),
        weekday_names[weekday][column],
        (unsigned)when.day,
        month_names[(when.month - 1U) % 12U][column],
        (unsigned)when.year,
        vp_str((VpLanguage)column, VpStrBuildTime),
        (unsigned)when.hour,
        (unsigned)when.minute,
        vp_str((VpLanguage)column, VpStrBuildWeek),
        (unsigned)week);
    if((written < 0) || ((size_t)written >= cap)) out[0] = '\0';
    return out;
}
