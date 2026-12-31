/* ---------------------------------------------------------------------------------------------------------------- */
/* The two languages of the app, checked without a Flipper (English is the default).
     core/vp_lang.c           every on-screen text, Romanian (ASCII: the fonts have no Romanian letters) and English
     core/vp_settings_rows.c  the label of every row of the settings screen in both languages
     core/vp_prefs.c          settings.cfg: the language and the switches of the session log, the debug trace, the GPS,
                              Remember Mode and the mode it keeps, written and read back, tolerant of damage; the retired keys
                              of the Custom band and the siren sound are read and dropped
   The texts of the session log (UTF-8) are checked by test_csvlog.inc.
   The widths on the 128 x 64 screen are measured by the simulator with the real fonts (tests/sim, scenario lang_screens_fit). */

/* The texts that are the same word in both languages: names, units and the two words that English and Romanian share. Every
   other text must differ between the columns (a cell copied into the wrong column would show up here). */
static bool lang_same_allowed(VpStr id) {
    switch(id) {
    case VpStrAuto: case VpStrManual: case VpStrModeTetra: case VpStrModePmr: case VpStrBusy: case VpStrRadarMan:
    case VpStrBuildLabel: case VpStrBuildNone: /* "Build" */
    case VpStrInfoFirmware: case VpStrInfoRadio: /* the same words in the About accordion */
    case VpStrRowGps: /* "GPS" in every language */
    case VpStrRowCustom: /* "Custom" in Romanian too (the word of the owner) */
        return true;
    default:
        return false;
    }
}

static bool lang_printable_ascii(const char* text) {
    if(text == NULL || text[0] == '\0' || text[0] == ' ' || text[strlen(text) - 1U] == ' ') return false;
    for(const char* p = text; *p; p++) if((unsigned char)*p < 0x20U || (unsigned char)*p > 0x7EU) return false;
    return true;
}

/* Title Case of the English settings: every word starts with a capital, except the short joining words of English titles. */
static bool lang_title_case(const char* text) {
    char copy[64];
    snprintf(copy, sizeof copy, "%s", text);
    char* save = NULL;
    bool first = true;
    for(char* word = strtok_r(copy, " ", &save); word; word = strtok_r(NULL, " ", &save)) {
        const bool joining = !strcmp(word, "to") || !strcmp(word, "on") || !strcmp(word, "of") || !strcmp(word, "+");
        const bool capital = (word[0] >= 'A' && word[0] <= 'Z') || (word[0] >= '0' && word[0] <= '9') || word[0] == '-';
        if(first ? !capital : !(capital || joining)) return false;
        first = false;
    }
    return true;
}

static void test_lang_screen_texts(void) {
    CHECK(VpLanguageRo == 0 && VpLanguageEn == 1 && VpLanguageCount == 14 && VP_LANGUAGE_BUILTIN == 2U && VP_LANGUAGE_DEFAULT == VpLanguageEn); /* the first start is English; 14 */
    for(int id = 0; id < (int)VpStrCount; id++) {
        const char* ro = vp_str(VpLanguageRo, (VpStr)id);
        const char* en = vp_str(VpLanguageEn, (VpStr)id);
        CHECK(lang_printable_ascii(ro) && lang_printable_ascii(en));       /* filled, ASCII, no blank at either end */
        CHECK(strcmp(ro, "?") != 0 && strcmp(en, "?") != 0);
        if(!lang_same_allowed((VpStr)id)) {
            if(strcmp(ro, en) == 0) printf("   same text in both columns: %d \"%s\"\n", id, ro);
            CHECK(strcmp(ro, en) != 0);
        }
        CHECK(vp_str((VpLanguage)7, (VpStr)id) == en && vp_str(VpLanguageCount, (VpStr)id) == en);   /* a bad language: the default one (English) */
    }
    CHECK(!strcmp(vp_str(VpLanguageEn, VpStrCount), "?") && !strcmp(vp_str(VpLanguageRo, (VpStr)-1), "?") && !strcmp(vp_str(VpLanguageRo, (VpStr)999), "?"));

    /* the language itself: its name in its own words, its token in settings.cfg, the index of the settings row */
    /* The Language row lists the fourteen by their own names, in the order of those names, English first */
    {   static const char* const names[VpLanguageCount] = {"English", "Dansk", "Deutsch", "Espanol", "Francais", "Italiano", "Magyar", "Nederlands",
                                                           "Norsk", "Polski", "Portugues", "Romana", "Suomi", "Svenska"};
        static const char* const tokens[VpLanguageCount] = {"en", "da", "de", "es", "fr", "it", "hu", "nl", "no", "pl", "pt", "ro", "fi", "sv"};
        for(uint32_t p = 0; p < (uint32_t)VpLanguageCount; p++) {
            const VpLanguage l = vp_language_at(p);
            CHECK(!strcmp(vp_language_name(l), names[p]) && !strcmp(vp_language_token(l), tokens[p]) && vp_language_position(l) == p);
            CHECK(vp_language_builtin(l) == ((l == VpLanguageRo) ? 0U : 1U));
            for(uint32_t q = p + 1U; q < (uint32_t)VpLanguageCount; q++) CHECK(vp_language_at(q) != l);
            if(p > 0U) CHECK(strcmp(names[p - 1U], names[p]) < 0 || p == 1U); /* after English, alphabetical */
        }
        CHECK(vp_language_at(99U) == VpLanguageSv && vp_language_at(0xFFFFFFFFu) == VpLanguageSv && vp_language_position((VpLanguage)77) == 0U);
        CHECK(!strcmp(vp_language_name((VpLanguage)77), "English") && !strcmp(vp_language_token((VpLanguage)77), "en")); }
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        const char* token = vp_language_token((VpLanguage)lang);
        char line[24]; snprintf(line, sizeof line, "language=%s", token);
        VpPrefs read; CHECK(vp_prefs_parse(line, strlen(line), &read).accepted == 1U && read.language == (VpLanguage)lang);
    }
    {   static const char* const bad[] = {"", "r", "eng", "english", "romana", "e", "r o"};
        for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            char file[48]; snprintf(file, sizeof file, "language=ro\nlanguage=%s\n", bad[i]);
            VpPrefs read; const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &read);
            CHECK(r.accepted == 1U && r.skipped == 1U && read.language == VpLanguageRo);
        } }

    /* the values of the enums: distinct inside each group, and a value outside the enum is never shown as a real one */
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        const VpLanguage l = (VpLanguage)lang;
        CHECK(strcmp(vp_str(l, VpStrOn), vp_str(l, VpStrOff)) != 0);
        for(int a = 0; a < (int)ModeCount; a++) {
            CHECK(lang_printable_ascii(vp_lang_mode(l, (AppMode)a)) && strcmp(vp_lang_mode(l, (AppMode)a), "?") != 0);
            for(int b = a + 1; b < (int)ModeCount; b++) CHECK(strcmp(vp_lang_mode(l, (AppMode)a), vp_lang_mode(l, (AppMode)b)) != 0);
        }
        CHECK(!strcmp(vp_lang_mode(l, ModeCount), "?") && !strcmp(vp_lang_mode(l, (AppMode)99), "?"));
        for(int a = 0; a < (int)SirenLevelCount; a++) {
            CHECK(lang_printable_ascii(vp_lang_siren_level(l, (SirenLevel)a)) && strcmp(vp_lang_siren_level(l, (SirenLevel)a), "?") != 0);
            for(int b = a + 1; b < (int)SirenLevelCount; b++) CHECK(strcmp(vp_lang_siren_level(l, (SirenLevel)a), vp_lang_siren_level(l, (SirenLevel)b)) != 0);
        }
        CHECK(!strcmp(vp_lang_siren_level(l, SirenLevelCount), "?") && !strcmp(vp_lang_siren_level(l, (SirenLevel)99), "?"));
    }
    /* the English words the screens show, as an English reader expects them */
    CHECK(!strcmp(vp_lang_mode(VpLanguageEn, ModeHybrid), "Hybrid") && !strcmp(vp_lang_mode(VpLanguageEn, ModeMonitorUl), "TETRA") && !strcmp(vp_lang_mode(VpLanguageEn, ModePmr), "PMR"));
    CHECK(!strcmp(vp_lang_mode(VpLanguageRo, ModeHybrid), "Hibrid") && !strcmp(vp_lang_mode(VpLanguageRo, ModeMonitorUl), "TETRA"));
    CHECK(!strcmp(vp_lang_siren_level(VpLanguageEn, SirenMid), "Mid") && !strcmp(vp_lang_siren_level(VpLanguageRo, SirenMid), "Mediu")); /* "Mid" fits the pill */
    CHECK(!strcmp(vp_str(VpLanguageEn, VpStrOn), "On") && !strcmp(vp_str(VpLanguageRo, VpStrOn), "Da") && !strcmp(vp_str(VpLanguageRo, VpStrOff), "Nu"));
    CHECK(!strcmp(vp_str(VpLanguageEn, VpStrBusy), "...") && !strcmp(vp_str(VpLanguageRo, VpStrBusy), "...")); /* a GPS that searches */
}

static void test_lang_settings_rows(void) {
    /* Read Reports right under the disclaimer, then the order of the importance: what the radar listens to, how it warns, the measurements, the log, the application, then the
       read-only rows, and the About accordion is the LAST row (the disclaimer of the head stays above the first). 24 rows: the Custom
       band, the siren tone and the WAV sound are gone; the custom melody (Custom, Custom File) follows Siren Volume. */
    /* Five groups: the radar, the alerts and the sound, the actions, the log / system / language, the read-only rows (About last) */
    CHECK(SettingsItemCount == 28 && SettingsItemReadReports == 0 && SettingsItemNfcReport == 1 && SettingsItemMode == 2 && SettingsItemAbout + 1 == SettingsItemCount && SettingsItemThreshold == SettingsItemMode + 1 && SettingsItemSensitivity == SettingsItemThreshold + 1);
    CHECK(SettingsItemManual == SettingsItemSensitivity + 1 && SettingsItemAntenna == SettingsItemManual + 1 && SettingsItemAutoScan == SettingsItemAntenna + 1 && SettingsItemAutoCal == SettingsItemAutoScan + 1);
    CHECK(SettingsItemMute == SettingsItemAutoCal + 1 && SettingsItemStealth == SettingsItemMute + 1 && SettingsItemSiren == SettingsItemStealth + 1 && SettingsItemCustom == SettingsItemSiren + 1 && SettingsItemCustomFile == SettingsItemCustom + 1);
    CHECK(SettingsItemCalibrateQuick == SettingsItemCustomFile + 1 && SettingsItemCalibrateFull == SettingsItemCalibrateQuick + 1 && SettingsItemClearList == SettingsItemCalibrateFull + 1 && SettingsItemClearReports == SettingsItemClearList + 1);
    CHECK(SettingsItemCsvLog == SettingsItemClearReports + 1 && SettingsItemGps == SettingsItemCsvLog + 1 && SettingsItemDebug == SettingsItemGps + 1 && SettingsItemSafeMode == SettingsItemDebug + 1 && SettingsItemLanguage == SettingsItemSafeMode + 1 && SettingsItemResetSettings == SettingsItemLanguage + 1);
    CHECK(SettingsItemNoiseDl == SettingsItemResetSettings + 1 && SettingsItemNoiseUl == SettingsItemNoiseDl + 1 && SettingsItemNoisePmr == SettingsItemNoiseUl + 1 && SettingsItemAbout == SettingsItemNoisePmr + 1);
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        for(int a = 0; a < (int)SettingsItemCount; a++) {
            const char* label = vp_settings_label((SettingsItem)a, (VpLanguage)lang);
            CHECK(lang_printable_ascii(label) && strlen(label) < SETTINGS_TEXT_CHARS + 8U && strcmp(label, "?") != 0);
            /* the About row carries a name ("By Ciocanul lui Calin") */
            if((lang == (int)VpLanguageEn) && (a != (int)SettingsItemAbout)) {
                if(!lang_title_case(label)) printf("   not Title Case: \"%s\"\n", label);
                CHECK(lang_title_case(label));
            }
            for(int b = a + 1; b < (int)SettingsItemCount; b++) CHECK(strcmp(label, vp_settings_label((SettingsItem)b, (VpLanguage)lang)) != 0);
        }
        CHECK(!strcmp(vp_settings_label(SettingsItemCount, (VpLanguage)lang), "?") && !strcmp(vp_settings_label((SettingsItem)-1, (VpLanguage)lang), "?"));
        CHECK(vp_settings_kind(SettingsItemCsvLog) == SettingsKindSwitch && vp_settings_kind(SettingsItemGps) == SettingsKindSwitch &&
              vp_settings_kind(SettingsItemDebug) == SettingsKindSwitch);
    }
    CHECK(!strcmp(vp_settings_label(SettingsItemAbout, VpLanguageRo), "De Ciocanul lui Calin") && !strcmp(vp_settings_label(SettingsItemAbout, VpLanguageEn), "By Ciocanul lui Calin"));
    CHECK(!strcmp(vp_settings_label(SettingsItemAutoScan, VpLanguageRo), "Scan auto") && !strcmp(vp_settings_label(SettingsItemAutoScan, VpLanguageEn), "Auto Scan"));
    CHECK(vp_settings_kind(SettingsItemAutoScan) == SettingsKindChoice && vp_settings_kind(SettingsItemAbout) == SettingsKindAbout);
    /* The disclaimer the owner asked for, word for word, and its Romanian translation (ASCII on the screen) */
    CHECK(!strcmp(vp_str(VpLanguageEn, VpStrDisclaimer), "Disclaimer: Works best with an external dev board and external antenna."));
    CHECK(!strcmp(vp_str(VpLanguageRo, VpStrDisclaimer), "Avertisment: merge cel mai bine cu placa de dezvoltare si antena externe."));
    CHECK(!strcmp(vp_str(VpLanguageEn, VpStrDecimalSeparator), ".") && !strcmp(vp_str(VpLanguageRo, VpStrDecimalSeparator), ","));
    CHECK(!strcmp(vp_settings_label(SettingsItemCsvLog, VpLanguageRo), "Jurnal CSV") && !strcmp(vp_settings_label(SettingsItemCsvLog, VpLanguageEn), "CSV Log"));
    CHECK(!strcmp(vp_settings_label(SettingsItemLanguage, VpLanguageRo), "Limba") && !strcmp(vp_settings_label(SettingsItemLanguage, VpLanguageEn), "Language"));
    CHECK(!strcmp(vp_settings_label(SettingsItemSafeMode, VpLanguageEn), "Safe Mode") && !strcmp(vp_settings_label(SettingsItemCalibrateFull, VpLanguageEn), "Full Calibration") && !strcmp(vp_str(VpLanguageEn, VpStrSettingsTitle), "SETTINGS"));
}

/* A preference read back is always a valid one: a language and a mode that exist. */
static bool lang_prefs_valid(const VpPrefs* prefs) {
    return (uint32_t)prefs->language < (uint32_t)VpLanguageCount && (uint32_t)prefs->mode < (uint32_t)ModeCount &&
           (uint32_t)prefs->siren_level < (uint32_t)SirenLevelCount && (uint32_t)prefs->auto_scan < (uint32_t)AutoScanCount &&
           prefs->sensitivity <= SENSITIVITY_MAX && prefs->manual_dbm >= MANUAL_THRESHOLD_MIN && prefs->manual_dbm <= MANUAL_THRESHOLD_MAX;
}

static bool lang_prefs_default(const VpPrefs* prefs) {
    return prefs->language == VpLanguageEn && prefs->csv_log && prefs->nfc_report && !prefs->debug_trace && !prefs->gps && /* the log on, the trace and the GPS off */
           prefs->mode == ModeHybrid && prefs->threshold_mode == ThresholdAuto && prefs->sensitivity == SENSITIVITY_DEFAULT && /* every start in Hybrid, Auto, the defaults */
           prefs->manual_dbm == MANUAL_THRESHOLD_DEFAULT && !prefs->muted && !prefs->stealth && prefs->siren_level == SIREN_LEVEL_DEFAULT && prefs->auto_scan == AutoScanOff &&
           prefs->auto_calibration == AutoCalOff && prefs->keys_page && !prefs->custom_sound && (prefs->custom_file[0] == '\0');
}

/* The "key=value" lines of an image, comments and empty lines left out */
static int lang_key_lines(const char* text, size_t n) {
    int keys = 0;
    for(size_t k = 0; k < n;) {
        const char* end = memchr(&text[k], '\n', n - k);
        const size_t len = end ? (size_t)(end - &text[k]) : (n - k);
        if((len > 0U) && (text[k] != '#') && (memchr(&text[k], '=', len) != NULL)) keys++;
        k += len + 1U;
    }
    return keys;
}

static void test_lang_prefs(void) {
    VpPrefs prefs, back;
    char text[PREFS_TEXT_MAX];
    vp_prefs_default(&prefs);
    CHECK(lang_prefs_default(&prefs));   /* English, the log on, the rest off */
    /* every combination is written and read back the same; the file is the magic line and seventeen keys (every setting is kept) */
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) for(int mode = 0; mode < (int)ModeCount; mode++) for(int switches = 0; switches < 32; switches++) {
        prefs.language = (VpLanguage)lang;
        prefs.csv_log = (switches & 1) != 0;
        prefs.nfc_report = (switches & 20) == 4;
        prefs.debug_trace = (switches & 2) != 0;
        prefs.muted = (switches & 4) != 0;
        prefs.gps = (switches & 8) != 0;
        prefs.stealth = (switches & 16) != 0;
        prefs.mode = (AppMode)mode;
        prefs.threshold_mode = (switches & 3) == 1 ? ThresholdManual : ThresholdAuto;
        prefs.sensitivity = (uint8_t)((lang * 7 + switches) % (SENSITIVITY_MAX + 1));
        prefs.manual_dbm = (int8_t)(MANUAL_THRESHOLD_MIN + ((lang * 5 + switches) % (MANUAL_THRESHOLD_MAX - MANUAL_THRESHOLD_MIN + 1)));
        prefs.siren_level = (SirenLevel)((lang + switches) % (int)SirenLevelCount);
        prefs.auto_scan = (VpAutoScan)((mode + switches) % (int)AutoScanCount);
        prefs.auto_calibration = (VpAutoCal)((lang + switches) % (int)AutoCalCount);
        prefs.custom_sound = (switches & 8) != 0;
        prefs.keys_page = (switches & 6) == 2;
        static const char* const paths[] = {"", "a.csv", "sirene/ro/yelp 2.csv", "x/y/z/Sound_Of-Da.Police.CSV"};
        snprintf(prefs.custom_file, sizeof prefs.custom_file, "%s", paths[(lang + mode + switches) % 4]);
        const size_t n = vp_prefs_format(&prefs, text, sizeof text);
        CHECK(n > 0U && n < sizeof text && strlen(text) == n && text[n - 1U] == '\n' && !strncmp(text, "VPS1\n#", 6U));
        CHECK(lang_key_lines(text, n) == 17);   /* EVERY key, each under its comment */
        CHECK(strstr(text, prefs.custom_sound ? "sound_type=custom\n" : "sound_type=builtin\n") != NULL && strstr(text, "\nauto_calibration=") != NULL);
        CHECK(strstr(text, "wav_") == NULL && strstr(text, "siren_tone") == NULL && strstr(text, "sound_mode") == NULL && strstr(text, "remember") == NULL);
        const VpPrefsParse rp = vp_prefs_parse(text, n, &back);
        CHECK(rp.header_ok && rp.accepted == 17U && rp.skipped == 0U && back.language == prefs.language);
        CHECK(back.auto_calibration == prefs.auto_calibration && back.custom_sound == prefs.custom_sound && !strcmp(back.custom_file, prefs.custom_file));
        CHECK(back.mode == prefs.mode && back.gps == prefs.gps && back.threshold_mode == prefs.threshold_mode && back.sensitivity == prefs.sensitivity);
        CHECK(back.manual_dbm == prefs.manual_dbm && back.muted == prefs.muted && back.stealth == prefs.stealth && back.siren_level == prefs.siren_level && back.auto_scan == prefs.auto_scan);
        CHECK(back.csv_log == prefs.csv_log && back.nfc_report == prefs.nfc_report && back.debug_trace == prefs.debug_trace && back.keys_page == prefs.keys_page);
    }
    vp_prefs_default(&prefs);
    prefs.mode = ModePmr; prefs.gps = true; prefs.threshold_mode = ThresholdManual; prefs.sensitivity = 3U; prefs.manual_dbm = -72; prefs.muted = true; prefs.siren_level = SirenHigh; prefs.auto_scan = AutoScan60;
    {   const size_t need = vp_prefs_format(&prefs, text, sizeof text);
        CHECK(need > 0U && strstr(text, "\nlanguage=en\n") && strstr(text, "\ngps=on\n") && strstr(text, "\nmode=pmr\n") && strstr(text, "\nthreshold=manual\n"));
        CHECK(strstr(text, "\nsensitivity=3\n") && strstr(text, "\nmanual_dbm=-72\n") && strstr(text, "\nmute=on\n") && strstr(text, "\nsiren=high\n") && strstr(text, "\nauto_scan=60\n"));
        CHECK(strstr(text, "\nauto_calibration=off\n") && strstr(text, "\nsound_type=builtin\n") && strstr(text, "\ncustom_file=\n"));
        CHECK(strstr(text, "\n# auto_calibration: off | 5 | 20 | 40 | 60 | 120 | 180") != NULL && strstr(text, "\n# language: ") != NULL);
        for(size_t cap = 0; cap <= need; cap++) CHECK(vp_prefs_format(&prefs, text, cap) == 0U);   /* no room for the NUL: refused, never cut */
        CHECK(vp_prefs_format(&prefs, text, need + 1U) == need);
        /* the longest image (the longest language token, the longest path) still fits, with room to spare */
        prefs.custom_sound = true;
        memset(prefs.custom_file, 'a', sizeof prefs.custom_file);
        memcpy(prefs.custom_file, "abcdefghijklmnopqrstuvwxyz01234/abcdefghijklmnopqrstuvwxyz01234/abcdefghijklmnopqrstuvwxyz.csv", 94U);
        prefs.custom_file[94] = '\0';
        CHECK(vp_melody_path_ok(prefs.custom_file, 94U));
        const size_t longest = vp_prefs_format(&prefs, text, sizeof text);
        CHECK(longest > need && longest + 128U <= PREFS_TEXT_MAX && PREFS_FILE_MAX >= 2U * PREFS_TEXT_MAX && strstr(text, prefs.custom_file) != NULL);
        vp_prefs_default(&prefs); }
    /* the three modes by name, nothing else */
    {   static const struct { const char* token; AppMode mode; } modes[] = {{"hybrid", ModeHybrid}, {"tetra", ModeMonitorUl}, {"pmr", ModePmr}};
        for(size_t i = 0; i < sizeof modes / sizeof modes[0]; i++) {
            char line[24]; snprintf(line, sizeof line, "\nmode=%s\n", modes[i].token);
            CHECK(vp_prefs_parse(line, strlen(line), &back).accepted == 1U && back.mode == modes[i].mode);
            CHECK(vp_prefs_format(&back, text, sizeof text) > 0U && strstr(text, line) != NULL);
        }
        static const char* const bad[] = {"", "monitor_ul", "pmr446", "custom", "TETRAx", "tetr", "3", "0", "?"};
        for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            char file[48]; snprintf(file, sizeof file, "mode=pmr\nmode=%s\n", bad[i]);
            const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
            CHECK(r.accepted == 1U && r.skipped == 1U && back.mode == ModePmr); /* a wrong word changes nothing */
        }
        const char* file = "VPS1\nmode=pmr\nmode=tetra\n"; /* the last line of a key wins */
        CHECK(vp_prefs_parse(file, strlen(file), &back).accepted == 2U && back.mode == ModeMonitorUl && vp_prefs_start_mode(&back) == ModeMonitorUl);
        back.mode = (AppMode)9;
        CHECK(vp_prefs_start_mode(&back) == ModeHybrid); }
    /* Every other setting by name and by range: a value out of its range or a word that is not one is skipped, the old value stays */
    {   const char* file = "VPS1\nthreshold=manual\nsensitivity=17\nmanual_dbm=-90\nmute=on\nstealth=on\nsiren=off\nauto_scan=90\n";
        VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 7U && r.skipped == 0U && back.threshold_mode == ThresholdManual && back.sensitivity == 17U && back.manual_dbm == -90);
        CHECK(back.muted && back.stealth && back.siren_level == SirenOff && back.auto_scan == AutoScan90);
        file = "VPS1\nsensitivity=18\nsensitivity=-1\nsensitivity=\nsensitivity=1x\nsensitivity=00005\nmanual_dbm=-91\nmanual_dbm=-59\nmanual_dbm=--70\nmanual_dbm=-\n"
               "threshold=Mnual\nsiren=loud\nsiren=\nauto_scan=20\nauto_scan=30min\nauto_scan=\nmute=1\nstealth=yes\n";
        r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 0U && r.skipped == 17U && lang_prefs_default(&back));   /* the magic line: a settings file, nothing in it understood */
        file = "VPS1\nauto_calibration=5\nauto_calibration=7\nauto_calibration=180\nauto_calibration=0\nAUTO_CALIBRATION = 20 # every 20 min\n";
        r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 3U && r.skipped == 2U && back.auto_calibration == AutoCal20);
        file = "VPS1\nsensitivity=5\nmanual_dbm=-75\nauto_scan=30\nsiren=high\n";
        r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.accepted == 4U && back.sensitivity == 5U && back.manual_dbm == -75 && back.auto_scan == AutoScan30 && back.siren_level == SirenHigh);
        CHECK(vp_auto_scan_period_ms(AutoScanOff) == 0U && vp_auto_scan_period_ms(AutoScan30) == 1800000U && vp_auto_scan_period_ms(AutoScan60) == 3600000U &&
              vp_auto_scan_period_ms(AutoScan90) == 5400000U && vp_auto_scan_period_ms(AutoScanCount) == 0U && vp_auto_scan_period_ms((VpAutoScan)99) == 0U); }
    /* A file of 2.4 or older does not know keys_page: its settings are kept and the next start shows what the keys do; "off" is what the app
       writes from then on */
    {   const char* file = "VPS1\nlanguage=ro\nmode=tetra\nsensitivity=16\n";
        CHECK(vp_prefs_parse(file, strlen(file), &back).accepted == 3U && back.keys_page && back.language == VpLanguageRo && back.mode == ModeMonitorUl && back.sensitivity == 16U);
        back.keys_page = false;
        CHECK(vp_prefs_format(&back, text, sizeof text) > 0U && strstr(text, "\nkeys_page=off\n") && vp_prefs_parse(text, strlen(text), &back).accepted == 17U && !back.keys_page); }
    /* The switches take "on" and "off" only; a file of 1.2 (without them) gets their defaults; the "shake" line of a 2.0
       beta file (Shake to Mute, removed) is skipped like any unknown key */
    {   const char* file = "VPS1\ncsv_log=off\nshake=on\ndebug_trace=on\ncsv_log=yes\nshake=1\ndebug_trace=OFF\n";
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 3U && r.skipped == 3U && !back.csv_log && !back.debug_trace); }   /* OFF is off */
    /* A field that holds no value of its row (nothing in the app writes one) is written as the first of its values, never as something the
       parser would refuse, and never as a word from behind the list */
    {   vp_prefs_default(&prefs);
        prefs.mode = (AppMode)9; prefs.siren_level = (SirenLevel)99; prefs.auto_scan = (VpAutoScan)100; prefs.auto_calibration = (VpAutoCal)7; prefs.sensitivity = 18U; prefs.manual_dbm = 5;
        CHECK(vp_prefs_format(&prefs, text, sizeof text) > 0U && strstr(text, "\nmode=hybrid\n") && strstr(text, "\nsiren=off\n") && strstr(text, "\nauto_scan=off\n"));
        CHECK(strstr(text, "\nauto_calibration=off\n") && strstr(text, "\nsensitivity=0\n") && strstr(text, "\nmanual_dbm=-90\n") && vp_prefs_parse(text, strlen(text), &back).accepted == 17U);
        vp_prefs_default(&prefs); }
    /* A settings.cfg of 1.1 .. 2.0 that still holds the Custom band and the siren sound: the lines of keys that are gone are passed over,
       the choices that remain are kept, and the next save does not write any of them */
    {   const char* file = "VPS1\nlanguage=ro\nsiren_tone=orga\nsound_mode=custom\nwav_duration=7s\nwav_path=/ext/media/x.wav\ncustom=on\ncustom_source=csv\n"
                           "custom_start=446006250\ncustom_end=446193750\nremember_mode=on\nsaved_mode=custom\n";
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 1U && r.skipped == 10U && back.language == VpLanguageRo && back.mode == ModeHybrid && back.csv_log && !back.debug_trace);
        CHECK(vp_prefs_start_mode(&back) == ModeHybrid);
        const size_t n = vp_prefs_format(&back, text, sizeof text);
        CHECK(n > 0U && strstr(text, "custom_source") == NULL && strstr(text, "custom_start") == NULL && strstr(text, "wav_") == NULL && strstr(text, "siren_tone") == NULL);
        CHECK(strstr(text, "sound_mode") == NULL && strstr(text, "\nmode=hybrid\n") != NULL && strstr(text, "remember") == NULL && strstr(text, "\ncustom=") == NULL); }
    {   const char* file = "VPS1\nlanguage=ro\nsiren_tone=orga\n";   /* a file of 1.1 */
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 1U && r.skipped == 1U && back.language == VpLanguageRo && back.csv_log && !back.debug_trace); }
    {   const char* file = "VPS1\ncustom_start=99999999\ncustom_source=list\nwav_duration=3s\nsiren_tone=bagpipe\n";   /* nothing but keys that are gone: the magic line makes it a settings file, with the defaults */
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 0U && r.skipped == 4U && lang_prefs_default(&back)); }

    /* tolerant reading: blanks, CR LF, comments, unknown keys and values, the last line of a key wins */
    {   const char* file = "# written by hand\r\n  VPS1  \r\n\r\nlanguage = en \r\nvolume=11\nvolume=bagpipe\nlanguage=ro\nlanguage=en";
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 3U && r.skipped == 2U && back.language == VpLanguageEn); }
    {   const char* file = "VPS1\nlanguage\n=en\nlanguage=\nlanguage=EX\nvolume=1\n";
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 0U && r.skipped == 5U && lang_prefs_default(&back)); }
    /* A file edited on a phone or in Windows: a byte order mark, CR LF, any case, a comment after a value, blanks around "=" */
    {   const char* file = "\xEF\xBB\xBFVPS1\r\n# my notes\r\nLanguage = RO   # romana\r\n  GPS=On\r\nmode = TETRA\r\nThreshold=Manual\r\nSiren=HIGH\r\n"
                           "sound_type = Custom\r\ncustom_file = Sirene RO/Yelp Rapid.csv # the one\r\nauto_scan=90\r\n";
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 8U && r.skipped == 0U && back.language == VpLanguageRo && back.gps && back.mode == ModeMonitorUl && back.threshold_mode == ThresholdManual);
        CHECK(back.siren_level == SirenHigh && back.custom_sound && !strcmp(back.custom_file, "Sirene RO/Yelp Rapid.csv") && back.auto_scan == AutoScan90); }
    /* A file without its magic line (deleted by hand) is read all the same; its magic line may be anywhere */
    {   const char* file = "language=ro\nmute=on\n";
        VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 2U && back.language == VpLanguageRo && back.muted);
        file = "language=ro\nVPS1\ngps=on\n";
        r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.header_ok && r.accepted == 2U && back.language == VpLanguageRo && back.gps); }
    /* custom_file: a path relative to sounds/, at most three folders deep; an absolute path, "..", a wrong name is skipped */
    {   static const char* const good[] = {"a.csv", "sirene/yelp.csv", "a/b/c/d.csv", "Folder Cu Spatii/x y.CSV"};
        for(size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
            char file[160];
            snprintf(file, sizeof file, "VPS1\ncustom_file=%s\n", good[i]);
            const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
            CHECK(r.accepted == 1U && !strcmp(back.custom_file, good[i]));
        }
        static const char* const bad[] = {"/ext/x.csv", "../x.csv", "a/../x.csv", "a//x.csv", "a/b/c/d/e.csv", "a/", "a/x.wav", "x.csv/", "a /x.csv", ".a/x.csv"};
        for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            char file[160];
            snprintf(file, sizeof file, "VPS1\ncustom_file=keep.csv\ncustom_file=%s\n", bad[i]);
            const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
            CHECK(r.accepted == 1U && r.skipped == 1U && !strcmp(back.custom_file, "keep.csv"));
        }
        const char* file = "VPS1\ncustom_file=keep.csv\ncustom_file=\n";   /* empty: no file chosen */
        const VpPrefsParse r = vp_prefs_parse(file, strlen(file), &back);
        CHECK(r.accepted == 2U && back.custom_file[0] == '\0'); }
    /* not a settings file: the defaults, nothing accepted */
    {   static const char* const files[] = {"", "\n\n", "VPL3\n381012500\n", "VPS2\nlanguages=ro\n", "# only a comment\n", "\xEF\xBB\xBF\r\n"};
        for(size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
            back.language = VpLanguageRo; back.gps = true; back.muted = true;
            const VpPrefsParse r = vp_prefs_parse(files[i], strlen(files[i]), &back);
            CHECK(!r.header_ok && r.accepted == 0U && lang_prefs_default(&back));
        } }
    {   const VpPrefsParse r = vp_prefs_parse(NULL, 50U, &back); CHECK(!r.header_ok && lang_prefs_default(&back)); }
    /* the length is respected: a buffer that is not NUL terminated is never read past its end */
    {   char raw[] = {'V', 'P', 'S', '1', '\n', 'l', 'a', 'n', 'g', 'u', 'a', 'g', 'e', '=', 'r', 'o', 'X', 'X'};
        VpPrefsParse r = vp_prefs_parse(raw, 16U, &back);
        CHECK(r.header_ok && r.accepted == 1U && back.language == VpLanguageRo);
        r = vp_prefs_parse(raw, 15U, &back);                                     /* "language=r": not a language */
        CHECK(r.header_ok && r.accepted == 0U && r.skipped == 1U && back.language == VpLanguageEn); }
    /* garbage of every kind: never a crash, always valid preferences */
    for(int it = 0; it < 20000; it++) {
        char junk[160];
        const size_t n = (size_t)(rnd() % sizeof junk);
        static const char alphabet[] = "VPS1\n\r =#languagesirn_toclasicoe\t\x01\xFF" "custom_sourcestartendonoffcsvmanual0123456789";
        for(size_t k = 0; k < n; k++) junk[k] = (it % 3 == 0) ? (char)(rnd() & 0xFFU) : alphabet[rnd() % (sizeof alphabet - 1U)];
        if(it % 2 == 0 && n > 5U) memcpy(junk, "VPS1\n", 5U);
        const VpPrefsParse r = vp_prefs_parse(junk, n, &back);
        CHECK(lang_prefs_valid(&back) && r.accepted <= n);
    }
    CHECK(PREFS_FILE_MAX >= PREFS_TEXT_MAX);
}

/* The version that the screens, the logs and the report show is the release with the build stamp: "2.6.1.YYYYMMDDHHMM" */
static void test_lang_version(void) {
    const size_t release = strlen(APP_VERSION);
    CHECK(strlen(APP_VERSION_FULL) == release + 13U && !strncmp(APP_VERSION_FULL, APP_VERSION, release) && APP_VERSION_FULL[release] == '.');
    for(size_t i = release + 1U; i < strlen(APP_VERSION_FULL); i++) CHECK(APP_VERSION_FULL[i] >= '0' && APP_VERSION_FULL[i] <= '9');
    CHECK(!strcmp(APP_BUILD_STAMP, APP_VERSION_FULL + release + 1U) && strlen(APP_BUILD_STAMP) == 12U);
    /* the release is three numbers (SemVer) */
    int major = -1, minor = -1, patch = -1; char rest = 0;
    CHECK(sscanf(APP_VERSION, "%d.%d.%d%c", &major, &minor, &patch, &rest) == 3 && major >= 1 && minor >= 0 && patch >= 0);
}

static void test_lang(void) {
    test_lang_version();
    test_lang_screen_texts();
    test_lang_settings_rows();
    test_lang_prefs();
}
