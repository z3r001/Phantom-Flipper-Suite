/**
 * vp_lang.h - the languages of the screens and every text they show
 *
 * Layer: 0 (core, pure)
 * One table holds each on-screen text in the two built-in languages, English (the default) and Romanian; the other twelve are
 * packs (core/vp_lang_pack.h). A screen carries no literal of its own and the two columns cannot
 * drift apart (a host test checks every cell). The texts are ASCII: the Flipper's fonts hold no Romanian letters
 * (core/vp_text.h), so the Romanian column is written the way the screen can show it ("Limba", "Sterge lista uplink"). The
 * session log on the card is not drawn by these fonts and has its own texts with the real spelling (core/vp_csvlog.c).
 * The English column is written for English readers, in Title Case for the labels and values of the settings list, not
 * translated word for word.
 * Every text was measured with the real fonts against the place where it is drawn, and the simulator measures every frame
 * again (a settings label must end 3 px before the control of its row, whatever its value; a radar line fits 124 px).
 * The choice of the owner is made on the Language row of the settings and kept in settings.cfg (core/vp_prefs.h); a missing or
 * unreadable file means English.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_cc1101.h"
#include "core/vp_channels.h"
#include "core/vp_siren.h"

// Fourteen languages. Romanian and English are built into the program; the other twelve are packs read from the card while
// they are in use (core/vp_lang_pack.h): a text a pack does not give is the English one. The order of this enum is the order of
// nothing on the screen (the Language row lists them by their own names: vp_language_at).
typedef enum {
    VpLanguageRo = 0,
    VpLanguageEn,
    VpLanguageDa,
    VpLanguageDe,
    VpLanguageEs,
    VpLanguageFi,
    VpLanguageFr,
    VpLanguageHu,
    VpLanguageIt,
    VpLanguageNl,
    VpLanguageNo,
    VpLanguagePl,
    VpLanguagePt,
    VpLanguageSv,
    VpLanguageCount,
} VpLanguage;

#define VP_LANGUAGE_BUILTIN 2U // Ro, En: the columns of the tables of this module (and of the session log, core/vp_csvlog.c)

// English at the first start (no settings.cfg yet) and as the fallback of a language out of range.
#define VP_LANGUAGE_DEFAULT VpLanguageEn

typedef enum {
    // ---- the labels of the settings list (one per row of SettingsItem that has a translated label) ----
    VpStrRowMode = 0,
    VpStrRowAutoScan, // the full calibration of BACK short, repeated by itself (Off / 30 / 60 / 90 min)
    VpStrRowAutoCal, // a quick calibration, repeated by itself (Off / 5 .. 180 min)
    VpStrRowThreshold,
    VpStrRowSensitivity,
    VpStrRowManual,
    VpStrRowMute,
    VpStrRowStealth,
    VpStrRowSirenVolume,
    VpStrRowCustom, // the switch of the custom melody
    VpStrRowCustomFile, // the choice of its file (.csv or .fmf)
    VpStrCustomNoFile, // the note under Custom File when the folder holds no file
    VpStrCustomInvalid, // ... after the name of a file that is not played
    VpStrCustomOkHint, // ... after the name of a file shown while browsing: OK makes it the siren's melody
    VpStrCustomOpenHint, // after the name of a folder: OK opens it
    VpStrCustomUpHint, // after "..": OK or Back goes up one folder
    VpStrRowCalibrateQuick,
    VpStrRowCalibrateFull,
    VpStrRowClearList,
    VpStrRowReadReports, // the first row: a report of the card, in words
    VpStrRowNfcReport, // under it: an open report is an NFC tag too
    VpStrRowClearReports, // OK deletes every report of reports/
    VpStrRowCsvLog, // the session log on the card
    VpStrRowNoiseDl,
    VpStrRowNoiseUl,
    VpStrRowNoisePmr,
    VpStrRowAntenna,
    VpStrRowDebug,
    VpStrRowSafeMode,
    VpStrRowLanguage,
    VpStrRowAbout, // the last row, the About accordion: "By Ciocanul lui Calin" (the brand is a name, the word before it is not)
    VpStrSettingsTitle, // the header of the settings screen
    // ---- the values of the settings list ----
    VpStrOn,
    VpStrOff,
    VpStrAuto,
    VpStrManual,
    VpStrModeHybrid,
    VpStrModeTetra,
    VpStrModePmr,
    VpStrLevelOff,
    VpStrLevelLow,
    VpStrLevelMid,
    VpStrLevelHigh,
    VpStrBusy, // "...": a measurement that is not ready (the GPS row)
    VpStrAntennaInternal,
    VpStrAntennaExternal,
    // ---- the radar ----
    VpStrRadarSens, // the AUTO threshold: "<this> <sensitivity>" (an abbreviation: the line is shared with the threshold)
    VpStrRadarMan, // the MANUAL threshold: "<this> <dBm>"
    VpStrRadarNoUplinks, // "--- (<this>)": no uplink to measure yet
    VpStrRadarThr, // "<this> <dBm> dBm": the threshold row
    VpStrRadarLive,
    VpStrRadarMute,
    VpStrRadarStealth,
    // ---- the calibration screen ----
    VpStrCalibrating,
    VpStrCalFloor, // a quick calibration: "<percent>%  <this>"
    VpStrCalFloorDiscovery, // a full calibration
    // ---- the About accordion (core/vp_about.c): the disclaimer first, then the facts of the build and of the Flipper ----
    VpStrDisclaimer, // "Disclaimer: Works best with an external dev board and external antenna."
    VpStrInfoVersion, // "Version: 2.6.1.202612250430"
    VpStrInfoAppFile, // "App file: 136.4 KB" (the .fap on the card)
    VpStrInfoHeap, // "Heap: 41.2 KB free of 186.4 KB"
    VpStrInfoFree,
    VpStrInfoOf,
    VpStrInfoHeapMin, // "Lowest free heap: 38.0 KB" (since the Flipper started)
    VpStrInfoFirmware, // "Firmware: mntm-012, API 87.1"
    VpStrInfoRadio, // "Radio: internal CC1101"
    VpStrInfoRadioInternal,
    VpStrInfoRadioExternal,
    VpStrInfoUnknown, // a fact the Flipper did not give
    VpStrDecimalSeparator, // "." / ",": the decimal mark of the language (41.2 KB / 41,2 KB)
    // ---- the GPS ----
    VpStrRowGps, // "GPS" (the name of the system, the same in every language)
    VpStrGpsNote, // the note under the locked GPS row, wrapped to the width of the screen
    VpStrGpsBusy, // the USART is held by another program: the GPS cannot start
    VpStrBuildLabel, // the build of the .fap in words
    VpStrBuildTime, // "ora" / "at" before the hour
    VpStrBuildWeek, // "saptamana" / "week"
    VpStrBuildNone, // a build without a stamp
    // ---- Reset Settings (the row above About) ----
    VpStrRowResetSettings, // OK: settings.cfg is deleted and every choice goes back to its default
    // ---- the pages that cover the radar: the list of the keys, a detection of the list ----
    VpStrKeysShort, // the titles of its two pages: "Short press", "Long press"
    VpStrKeysLong,
    VpStrKeys, // what UP held does: it shows this list
    VpStrKeysSettings,
    VpStrKeysExit,
    VpStrHits, // the title of the list, and what LEFT / RIGHT do
    VpStrHitLasted, // "<this> 4.2 s"
    VpStrHitOnAir, // ... of one that is not over yet
    // ---- Read Reports (core/vp_reader.c) ----
    VpStrReportsNone, // there is nothing to read
    VpStrSignalStrong,
    VpStrSignalMedium,
    VpStrSignalWeak,
    VpStrNfcTouch, // in the bar over an open report: it is an NFC tag
    VpStrCount,
} VpStr;

// The text of `id` in `language`: never NULL, ASCII only. A language out of range falls back to VP_LANGUAGE_DEFAULT, an id out
// of range gives "?".
const char* vp_str(VpLanguage language, VpStr id);

// The Language row lists the languages by their own names, in the order of those names, English first: English, Dansk,
// Deutsch, Espanol, Francais, Italiano, Magyar, Nederlands, Norsk, Polski, Portugues, Romana, Suomi, Svenska. LEFT / RIGHT walk
// it without wrapping, OK applies the language shown.
VpLanguage vp_language_at(uint32_t position); // clamps to the last position
uint32_t vp_language_position(VpLanguage language);
const char* vp_language_name(VpLanguage language); // its own name, ASCII ("Deutsch", "Francais")
const char* vp_language_token(VpLanguage language); // its value in settings.cfg and the name of its pack: "ro", "en", "de" ...
// The column of the built-in tables a language reads: Romanian, or English (every pack language).
uint32_t vp_language_builtin(VpLanguage language);
// The pack the screens read for its language (NULL: none). Set by the main thread only while no screen is drawn (the
// settings model is held, or before the views exist / after they are gone: ui/vp_view_settings.c, app/vp_app.c).
struct VpLangPack;
void vp_lang_use_pack(const struct VpLangPack* pack);

// The texts of the values that the screens show for the app's enums.
const char* vp_lang_mode(VpLanguage language, AppMode mode);
// The build stamp in words, for the people who get the .fap: "Build: miercuri, 18 noiembrie 2026, ora 05:57, saptamana 47" /
// "Build: Wednesday, 18 November 2026, at 05:57, week 47". Returns `out`; "Build: -" for a build without a stamp.
const char* vp_lang_build_text(VpLanguage language, const char* stamp, char* out, size_t cap);
const char* vp_lang_siren_level(VpLanguage language, SirenLevel level);
const char* vp_lang_antenna(VpLanguage language, VpRadioSource source);
