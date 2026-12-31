/* ---------------------------------------------------------------------------------------------------------------- */
/* Checked without a Flipper:
     core/vp_telemetry.c      the radar's counters of the session and the LAST bar
     core/vp_custom.c         the Custom band: the range and its step, the CSV import, custom.cfg, the frequency editor
     core/vp_channels.c       the scheduler of the Custom mode
     core/vp_settings_rows.c  the settings screen: kinds, values, texts, visible rows, navigation, the effect of a key
     core/vp_keys.c           the keys of the settings screen and of the frequency editor
     core/vp_datetime.c       the build stamp in words: the calendar, the day of the week, the ISO week
     core/vp_about.c          the version and the build at the end of the About screen
   The pictures (pixels, fonts, the widths of every text) are checked by the simulator (tests/sim). */

/* The values the settings screen shows at the start: every choice at its default (no Custom band, no siren tone, no WAV). */
static SettingsValues custom_values(void) {
    SettingsValues v;
    memset(&v, 0, sizeof v);
    v.language = VpLanguageEn; v.language_pick = VpLanguageEn;
    v.mode = ModeHybrid; v.threshold_mode = ThresholdAuto; v.sensitivity = SENSITIVITY_MIN; v.manual_dbm = MANUAL_THRESHOLD_MIN;
    v.siren_level = SirenLow; v.csv_log = true; v.nfc_report = true;
    for(int k = 0; k < (int)KindCount; k++) v.floors[k] = -100;
    v.antenna = VpRadioInternal;
    return v;
}

/* ---- the radar's counters and the LAST bar ---- */
static void test_telemetry(void) {
    VpTelemetry t;
    memset(&t, 0xA5, sizeof t);
    vp_telemetry_reset(&t);
    CHECK(t.events_tetra_ul == 0U && t.events_tetra_dl == 0U && t.events_pmr == 0U);
    CHECK(t.last_hit_band == VpHitNone && t.last_hit_freq_hz == 0U && t.last_hit_rssi_dbm == 0 && t.last_hit_tick == 0U && !vp_telemetry_hot(&t, 0U, 100U));
    /* the band of an event (every TETRA uplink is TUL, there is no data band any more) */
    CHECK(vp_hit_band(KindUplink, 381012500UL) == VpHitTetraUl && vp_hit_band(KindUplink, 383987500UL) == VpHitTetraUl);
    CHECK(vp_hit_band(KindUplink, 384000000UL) == VpHitTetraUl && vp_hit_band(KindUplink, 384987500UL) == VpHitTetraUl && vp_hit_band(KindUplink, 385000001UL) == VpHitTetraUl);
    CHECK(vp_hit_band(KindDownlink, 390012500UL) == VpHitTetraDl && vp_hit_band(KindDownlink, 384500000UL) == VpHitTetraDl);
    CHECK(vp_hit_band(KindPmr, 446006250UL) == VpHitPmr);
    CHECK(vp_hit_band(KindCount, 381012500UL) == VpHitNone && vp_hit_band((ChannelKind)99, 381012500UL) == VpHitNone);
    /* one event: its counter, the last hit; the other counters stay */
    CHECK(vp_telemetry_record(&t, VpHitTetraUl, 381012500UL, -85, 1000U));
    CHECK(vp_telemetry_count(&t, VpHitTetraUl) == 1U && t.last_hit_band == VpHitTetraUl && t.last_hit_freq_hz == 381012500UL && t.last_hit_rssi_dbm == -85 && t.last_hit_tick == 1000U);
    for(int b = (int)VpHitTetraDl; b < (int)VpHitBandCount; b++) CHECK(vp_telemetry_count(&t, (VpHitBand)b) == 0U);
    CHECK(vp_telemetry_record(&t, VpHitPmr, 446006250UL, -60, 2000U) && t.events_pmr == 1U && t.events_tetra_ul == 1U);
    CHECK(t.last_hit_band == VpHitPmr && t.last_hit_freq_hz == 446006250UL && t.last_hit_rssi_dbm == -60 && t.last_hit_tick == 2000U);
    /* no band, a band out of range: nothing at all changes */
    CHECK(!vp_telemetry_record(&t, VpHitNone, 1U, -1, 3U) && !vp_telemetry_record(&t, VpHitBandCount, 1U, -1, 3U) && !vp_telemetry_record(&t, (VpHitBand)77, 1U, -1, 3U));
    CHECK(t.events_tetra_ul == 1U && t.events_pmr == 1U && t.last_hit_band == VpHitPmr && t.last_hit_freq_hz == 446006250UL && t.last_hit_tick == 2000U);
    CHECK(vp_telemetry_count(&t, VpHitNone) == 0U && vp_telemetry_count(&t, VpHitBandCount) == 0U && vp_telemetry_count(&t, (VpHitBand)200) == 0U);
    /* the RSSI is clamped to an int16_t; a counter saturates at 65535 and never wraps */
    CHECK(vp_telemetry_record(&t, VpHitPmr, 446006250UL, -100000, 5U) && t.last_hit_rssi_dbm == INT16_MIN);
    CHECK(vp_telemetry_record(&t, VpHitPmr, 446006250UL, 100000, 6U) && t.last_hit_rssi_dbm == INT16_MAX && t.events_pmr == 3U);
    t.events_tetra_dl = 65534U;
    CHECK(vp_telemetry_record(&t, VpHitTetraDl, 391012500UL, -70, 7U) && t.events_tetra_dl == 65535U);
    CHECK(vp_telemetry_record(&t, VpHitTetraDl, 391012500UL, -71, 8U) && t.events_tetra_dl == 65535U && t.last_hit_tick == 8U && t.last_hit_rssi_dbm == -71);
    /* A touch follows the transmission that is on (the LAST bar) and moves no counter; no band, nothing */
    vp_telemetry_touch(&t, VpHitPmr, 446093750UL, -66, 9U);
    CHECK(t.events_pmr == 3U && t.last_hit_band == VpHitPmr && t.last_hit_freq_hz == 446093750UL && t.last_hit_rssi_dbm == -66 && t.last_hit_tick == 9U);
    vp_telemetry_touch(&t, VpHitNone, 1U, -1, 10U);
    CHECK(t.last_hit_band == VpHitPmr && t.last_hit_tick == 9U);
    /* hot: younger than hot_ticks, across the wrap of the tick counter; never before the first hit */
    {   VpTelemetry h;
        vp_telemetry_reset(&h);
        CHECK(!vp_telemetry_hot(&h, 5U, 0xFFFFFFFFU));
        CHECK(vp_telemetry_record(&h, VpHitTetraDl, 390012500UL, -90, 0xFFFFFFF0U));
        CHECK(vp_telemetry_hot(&h, 0xFFFFFFF0U, 100U) && vp_telemetry_hot(&h, 0xFFFFFFF0U + 99U, 100U) && !vp_telemetry_hot(&h, 0xFFFFFFF0U + 100U, 100U));
        CHECK(!vp_telemetry_hot(&h, 0xFFFFFFF0U, 0U)); }
    /* the text of a pill: exact up to 999, then whole thousands rounded down; never more than three characters */
    {   static const struct { uint16_t n; const char* want; } texts[] = {
            {0U, "0"}, {7U, "7"}, {99U, "99"}, {100U, "100"}, {999U, "999"}, {1000U, "1k"}, {1999U, "1k"}, {9999U, "9k"}, {10000U, "10k"}, {65535U, "65k"}};
        char text[VP_COUNT_TEXT_CHARS];
        for(size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
            memset(text, 'x', sizeof text);
            vp_telemetry_count_text(texts[i].n, text, sizeof text);
            CHECK(!strcmp(text, texts[i].want));
        }
        for(uint32_t n = 0; n <= 65535U; n++) {
            vp_telemetry_count_text((uint16_t)n, text, sizeof text);
            const size_t length = strlen(text);
            CHECK(length >= 1U && length <= 3U);
        }
        char small[3] = {'x', 'x', 'x'};
        vp_telemetry_count_text(5U, small, 0U);
        CHECK(small[0] == 'x');                                      /* no room at all: nothing is written */
        vp_telemetry_count_text(5U, small, sizeof small);
        CHECK(small[0] == '\0' && small[1] == 'x'); }                /* too small for "65k": "", never a cut number */
    /* the names of the bands in the logs (no "TETRA DATA UL" any more) */
    CHECK(!strcmp(vp_hit_band_name(VpHitTetraUl), "TETRA UL") && !strcmp(vp_hit_band_name(VpHitTetraDl), "TETRA DL"));
    CHECK(!strcmp(vp_hit_band_name(VpHitPmr), "PMR") && !strcmp(vp_hit_band_name(VpHitNone), "NONE"));
    CHECK(!strcmp(vp_hit_band_name((VpHitBand)50), "NONE") && LAST_HIT_HOT_MS >= ALERT_BANNER_MS);
}

/* ---- the rows of the settings screen: kind, order, values, texts ---- */
static void test_custom_settings_rows(void) {
    static const SettingsItem switches[] = {SettingsItemNfcReport, SettingsItemMute, SettingsItemStealth, SettingsItemCsvLog, SettingsItemGps, SettingsItemDebug, SettingsItemSafeMode};
    static const SettingsItem actions[] = {SettingsItemCalibrateQuick, SettingsItemCalibrateFull, SettingsItemClearList, SettingsItemClearReports, SettingsItemResetSettings};
    int kinds[SettingsKindCount + 1] = {0};
    for(int a = 0; a < (int)SettingsItemCount; a++) kinds[vp_settings_kind((SettingsItem)a)]++;
    CHECK(kinds[SettingsKindSwitch] == 8 && kinds[SettingsKindAction] == 5 && kinds[SettingsKindChoice] == 8 && kinds[SettingsKindLevel] == 3);
    CHECK(kinds[SettingsKindAntenna] == 1 && kinds[SettingsKindLanguage] == 1 && kinds[SettingsKindAbout] == 2);
    CHECK(kinds[SettingsKindSwitch] + kinds[SettingsKindAction] + kinds[SettingsKindChoice] + kinds[SettingsKindLevel] + kinds[SettingsKindAntenna] + kinds[SettingsKindLanguage] + kinds[SettingsKindAbout] == (int)SettingsItemCount);
    for(size_t i = 0; i < sizeof switches / sizeof switches[0]; i++) CHECK(vp_settings_kind(switches[i]) == SettingsKindSwitch);
    for(size_t i = 0; i < sizeof actions / sizeof actions[0]; i++) CHECK(vp_settings_kind(actions[i]) == SettingsKindAction);
    CHECK(vp_settings_kind(SettingsItemNoiseDl) == SettingsKindLevel && vp_settings_kind(SettingsItemNoiseUl) == SettingsKindLevel && vp_settings_kind(SettingsItemNoisePmr) == SettingsKindLevel);
    CHECK(vp_settings_kind(SettingsItemCount) == SettingsKindCount && vp_settings_kind((SettingsItem)-3) == SettingsKindCount);

    /* Every row is always on the screen, in the order of the enum: 28 rows, Read Reports and its NFC switch first, then five groups, About last */
    SettingsItem rows[SettingsItemCount];
    SettingsValues v = custom_values();
    CHECK(vp_settings_visible_rows(&v, rows) == 28U && SettingsItemCount == 28);
    for(uint32_t i = 0; i < 28U; i++) CHECK(rows[i] == (SettingsItem)i && vp_settings_row_visible(&v, (SettingsItem)i));
    /* group 1, the radar */
    CHECK(rows[0] == SettingsItemReadReports && rows[1] == SettingsItemNfcReport && rows[2] == SettingsItemMode && rows[3] == SettingsItemThreshold && rows[4] == SettingsItemSensitivity && rows[5] == SettingsItemManual);
    CHECK(rows[6] == SettingsItemAntenna && rows[7] == SettingsItemAutoScan && rows[8] == SettingsItemAutoCal);
    /* group 2, the alerts and the sound */
    CHECK(rows[9] == SettingsItemMute && rows[10] == SettingsItemStealth && rows[11] == SettingsItemSiren && rows[12] == SettingsItemCustom && rows[13] == SettingsItemCustomFile);
    /* group 3, the actions */
    CHECK(rows[14] == SettingsItemCalibrateQuick && rows[15] == SettingsItemCalibrateFull && rows[16] == SettingsItemClearList && rows[17] == SettingsItemClearReports);
    /* group 4, the log, the system, the language */
    CHECK(rows[18] == SettingsItemCsvLog && rows[19] == SettingsItemGps && rows[20] == SettingsItemDebug && rows[21] == SettingsItemSafeMode);
    CHECK(rows[22] == SettingsItemLanguage && rows[23] == SettingsItemResetSettings);
    /* group 5, read-only */
    CHECK(rows[24] == SettingsItemNoiseDl && rows[25] == SettingsItemNoiseUl && rows[26] == SettingsItemNoisePmr && rows[27] == SettingsItemAbout);
    CHECK(!vp_settings_row_visible(&v, SettingsItemCount) && !vp_settings_row_visible(&v, (SettingsItem)-1));
    /* Reset Settings: an action (it restarts the app), no words on its button; Clear Reports shows its count for a moment */
    {   SettingsValues rv = custom_values();
        char sb[SETTINGS_TEXT_CHARS];
        CHECK(vp_settings_kind(SettingsItemResetSettings) == SettingsKindAction && vp_settings_row_visible(&rv, SettingsItemResetSettings) && vp_settings_value_count(&rv, SettingsItemResetSettings) == 1U);
        CHECK(vp_settings_effect(&rv, SettingsItemResetSettings, SettingsActionOk).kind == SettingsEffectRun && vp_settings_effect(&rv, SettingsItemResetSettings, SettingsActionLeft).kind == SettingsEffectNone);
        CHECK(!strcmp(vp_settings_label(SettingsItemResetSettings, VpLanguageEn), "Reset Settings") && !strcmp(vp_settings_label(SettingsItemResetSettings, VpLanguageRo), "Reseteaza setarile"));
        CHECK(!strcmp(vp_settings_value_text(&rv, SettingsItemResetSettings, sb, sizeof sb), ""));
        CHECK(vp_settings_kind(SettingsItemClearReports) == SettingsKindAction && vp_settings_effect(&rv, SettingsItemClearReports, SettingsActionOk).kind == SettingsEffectRun);
        CHECK(!strcmp(vp_settings_label(SettingsItemClearReports, VpLanguageEn), "Clear Reports") && !strcmp(vp_settings_label(SettingsItemClearReports, VpLanguageRo), "Sterge rapoartele"));
        rv.reports_cleared = -1;
        CHECK(!strcmp(vp_settings_value_text(&rv, SettingsItemClearReports, sb, sizeof sb), ""));
        rv.reports_cleared = 0;
        CHECK(!strcmp(vp_settings_value_text(&rv, SettingsItemClearReports, sb, sizeof sb), "0"));
        rv.reports_cleared = 12;
        CHECK(!strcmp(vp_settings_value_text(&rv, SettingsItemClearReports, sb, sizeof sb), "12"));
        /* Auto Calibration: Off, then 5 .. 180 minutes */
        static const char* const cal[] = {"Off", "5 m", "20 m", "40 m", "60 m", "120 m", "180 m"};
        CHECK(vp_settings_value_count(&rv, SettingsItemAutoCal) == 7U && vp_settings_kind(SettingsItemAutoCal) == SettingsKindChoice);
        for(uint8_t i = 0; i < 7U; i++) CHECK(!strcmp(vp_settings_value_text_at(&rv, SettingsItemAutoCal, i, sb, sizeof sb), cal[i]));
        rv.auto_calibration = AutoCal40;
        CHECK(vp_settings_value_index(&rv, SettingsItemAutoCal) == 3U && !strcmp(vp_settings_value_text(&rv, SettingsItemAutoCal, sb, sizeof sb), "40 m"));
        CHECK(vp_settings_effect(&rv, SettingsItemAutoCal, SettingsActionRight).kind == SettingsEffectSet && vp_settings_effect(&rv, SettingsItemAutoCal, SettingsActionRight).index == 4U);
        rv.auto_calibration = AutoCal180;
        CHECK(vp_settings_effect(&rv, SettingsItemAutoCal, SettingsActionRight).kind == SettingsEffectNone);
        CHECK(vp_auto_cal_period_ms(AutoCalOff) == 0U && vp_auto_cal_period_ms(AutoCal5) == 300000U && vp_auto_cal_period_ms(AutoCal180) == 10800000U && vp_auto_cal_period_ms(AutoCalCount) == 0U);
    }
    /* how many values a row has: Mode has three (Hybrid, TETRA, PMR) */
    CHECK(vp_settings_value_count(&v, SettingsItemMode) == 3U);
    CHECK(vp_settings_value_count(&v, SettingsItemSensitivity) == (uint8_t)(SENSITIVITY_MAX - SENSITIVITY_MIN + 1) && vp_settings_value_count(&v, SettingsItemManual) == (uint8_t)(MANUAL_THRESHOLD_MAX - MANUAL_THRESHOLD_MIN + 1));
    CHECK(vp_settings_value_count(&v, SettingsItemSiren) == SirenLevelCount && vp_settings_value_count(&v, SettingsItemLanguage) == 14U && vp_settings_value_count(&v, SettingsItemAbout) == 1U);
    char scratch[SETTINGS_TEXT_CHARS], other[SETTINGS_TEXT_CHARS];
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        SettingsValues w = custom_values();
        w.language = (VpLanguage)lang;
        for(int a = 0; a < (int)SettingsItemCount; a++) {
            const SettingsItem item = (SettingsItem)a;
            const uint8_t count = vp_settings_value_count(&w, item);
            if(vp_settings_kind(item) != SettingsKindChoice && item != SettingsItemLanguage) continue;
            for(uint8_t i = 0; i < count; i++) {
                const char* text = vp_settings_value_text_at(&w, item, i, scratch, sizeof scratch);
                CHECK(lang_printable_ascii(text) && strlen(text) < SETTINGS_TEXT_CHARS);
                for(uint8_t k = (uint8_t)(i + 1U); k < count; k++) CHECK(strcmp(text, vp_settings_value_text_at(&w, item, k, other, sizeof other)) != 0);
            }
            CHECK(!strcmp(vp_settings_value_text_at(&w, item, count, scratch, sizeof scratch), ""));   /* past the last value: "" */
        }
    }
    CHECK(!strcmp(vp_settings_value_text_at(&v, SettingsItemMode, 2U, scratch, sizeof scratch), "PMR") && !strcmp(vp_settings_value_text_at(&v, SettingsItemMode, 3U, scratch, sizeof scratch), ""));
    CHECK(!strcmp(vp_settings_value_text_at(&v, SettingsItemSensitivity, 0U, scratch, sizeof scratch), "+20 dB") && !strcmp(vp_settings_value_text_at(&v, SettingsItemManual, 0U, scratch, sizeof scratch), "-90"));
    v.floors[KindPmr] = -104;
    CHECK(!strcmp(vp_settings_value_text(&v, SettingsItemNoisePmr, scratch, sizeof scratch), "-104"));
    /* the level of a noise floor: 0 .. 4 bars */
    static const struct { int32_t dbm; uint8_t bars; } levels[] = {{INT32_MIN, 0U}, {-130, 0U}, {-121, 0U}, {-120, 0U}, {-111, 0U}, {-110, 1U}, {-101, 1U}, {-100, 2U}, {-90, 3U}, {-81, 3U}, {-80, 4U}, {-40, 4U}, {0, 4U}, {INT32_MAX, 4U}};
    for(size_t i = 0; i < sizeof levels / sizeof levels[0]; i++) CHECK(vp_settings_level_bars(levels[i].dbm) == levels[i].bars);
    for(int32_t d = -140; d <= 10; d++) CHECK(vp_settings_level_bars(d) <= vp_settings_level_bars(d + 1));
}

/* ---- what a key does to a row ---- */
static void test_custom_settings_effects(void) {
    SettingsValues v = custom_values();
    SettingsEffect e;
    /* Mode: three values, no wrap; OK does nothing on a row of more than two values */
    v.mode = ModePmr;
    e = vp_settings_effect(&v, SettingsItemMode, SettingsActionRight); CHECK(e.kind == SettingsEffectNone);
    e = vp_settings_effect(&v, SettingsItemMode, SettingsActionLeft); CHECK(e.kind == SettingsEffectSet && e.index == (uint8_t)ModeMonitorUl);
    e = vp_settings_effect(&v, SettingsItemMode, SettingsActionOk); CHECK(e.kind == SettingsEffectNone);
    v.mode = ModeHybrid;
    e = vp_settings_effect(&v, SettingsItemMode, SettingsActionLeft); CHECK(e.kind == SettingsEffectNone);
    e = vp_settings_effect(&v, SettingsItemMode, SettingsActionRight); CHECK(e.kind == SettingsEffectSet && e.index == (uint8_t)ModeMonitorUl);
    /* a switch: OK toggles, LEFT = off, RIGHT = on (nothing when it already is) */
    e = vp_settings_effect(&v, SettingsItemStealth, SettingsActionOk); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    e = vp_settings_effect(&v, SettingsItemStealth, SettingsActionRight); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    e = vp_settings_effect(&v, SettingsItemStealth, SettingsActionLeft); CHECK(e.kind == SettingsEffectNone);
    v.stealth = true;
    e = vp_settings_effect(&v, SettingsItemStealth, SettingsActionOk); CHECK(e.kind == SettingsEffectSet && e.index == 0U);
    v.muted = true;
    e = vp_settings_effect(&v, SettingsItemMute, SettingsActionOk); CHECK(e.kind == SettingsEffectSet && e.index == 0U);
    v.muted = false; v.stealth = false;
    /* The Language row: LEFT / RIGHT move the language it shows (no wrap), OK applies it, nothing happens while nothing moved */
    v.language = VpLanguageEn; v.language_pick = VpLanguageEn;
    e = vp_settings_effect(&v, SettingsItemLanguage, SettingsActionOk); CHECK(e.kind == SettingsEffectNone);
    e = vp_settings_effect(&v, SettingsItemLanguage, SettingsActionLeft); CHECK(e.kind == SettingsEffectNone);   /* English is the first */
    e = vp_settings_effect(&v, SettingsItemLanguage, SettingsActionRight); CHECK(e.kind == SettingsEffectLanguagePick && vp_language_at(e.index) == VpLanguageDa);
    v.language_pick = VpLanguageDe;
    CHECK(vp_settings_value_index(&v, SettingsItemLanguage) == 2U && !strcmp(vp_settings_value_text(&v, SettingsItemLanguage, NULL, 0U), "Deutsch"));
    e = vp_settings_effect(&v, SettingsItemLanguage, SettingsActionOk); CHECK(e.kind == SettingsEffectLanguageApply && vp_language_at(e.index) == VpLanguageDe);
    v.language_pick = VpLanguageSv;
    e = vp_settings_effect(&v, SettingsItemLanguage, SettingsActionRight); CHECK(e.kind == SettingsEffectNone);   /* Svenska is the last */
    e = vp_settings_effect(&v, SettingsItemLanguage, SettingsActionLeft); CHECK(e.kind == SettingsEffectLanguagePick && vp_language_at(e.index) == VpLanguageFi);
    v.language = VpLanguageEn; v.language_pick = VpLanguageEn;
    e = vp_settings_effect(&v, SettingsItemThreshold, SettingsActionOk); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    /* Auto Scan: a row of four values (Off, 30, 60, 90 min): LEFT / RIGHT step through them without a wrap, OK does nothing */
    v.auto_scan = AutoScanOff;
    e = vp_settings_effect(&v, SettingsItemAutoScan, SettingsActionRight); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    e = vp_settings_effect(&v, SettingsItemAutoScan, SettingsActionLeft); CHECK(e.kind == SettingsEffectNone);
    e = vp_settings_effect(&v, SettingsItemAutoScan, SettingsActionOk); CHECK(e.kind == SettingsEffectNone);
    v.auto_scan = AutoScan60;
    e = vp_settings_effect(&v, SettingsItemAutoScan, SettingsActionLeft); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    e = vp_settings_effect(&v, SettingsItemAutoScan, SettingsActionRight); CHECK(e.kind == SettingsEffectSet && e.index == 3U);
    v.auto_scan = AutoScan90;
    e = vp_settings_effect(&v, SettingsItemAutoScan, SettingsActionRight); CHECK(e.kind == SettingsEffectNone);
    CHECK(vp_settings_value_count(&v, SettingsItemAutoScan) == 4U && vp_settings_value_index(&v, SettingsItemAutoScan) == 3U);
    {   char scratch[16];
        static const char* const en[] = {"Off", "30 m", "60 m", "90 m"};
        static const char* const ro[] = {"Oprit", "30 m", "60 m", "90 m"};
        for(uint8_t k = 0; k < 4U; k++) {
            v.language = VpLanguageEn; CHECK(!strcmp(vp_settings_value_text_at(&v, SettingsItemAutoScan, k, scratch, sizeof scratch), en[k]));
            v.language = VpLanguageRo; CHECK(!strcmp(vp_settings_value_text_at(&v, SettingsItemAutoScan, k, scratch, sizeof scratch), ro[k]));
        }
        v.language = VpLanguageEn;
        CHECK(!strcmp(vp_settings_value_text_at(&v, SettingsItemAutoScan, 4U, scratch, sizeof scratch), "")); }
    v.auto_scan = AutoScanOff;
    /* actions run; read-only rows do nothing with any key */
    static const SettingsItem runs[] = {SettingsItemCalibrateQuick, SettingsItemCalibrateFull, SettingsItemClearList, SettingsItemResetSettings};
    for(size_t i = 0; i < sizeof runs / sizeof runs[0]; i++) {
        CHECK(vp_settings_effect(&v, runs[i], SettingsActionOk).kind == SettingsEffectRun);
        CHECK(vp_settings_effect(&v, runs[i], SettingsActionLeft).kind == SettingsEffectNone && vp_settings_effect(&v, runs[i], SettingsActionRight).kind == SettingsEffectNone);
    }
    /* The About accordion: a short OK is a tap (three open or close it), OK long opens or closes it at once, nothing else */
    for(int a = 0; a <= (int)SettingsActionBack; a++) {
        const SettingsEffectKind kind = vp_settings_effect(&v, SettingsItemAbout, (SettingsAction)a).kind;
        CHECK(kind == ((a == (int)SettingsActionOk) ? SettingsEffectAboutTap : ((a == (int)SettingsActionOkLong) ? SettingsEffectAboutToggle : SettingsEffectNone)));
    }
    /* OK long and Back mean nothing on any other row */
    for(int a = 0; a < (int)SettingsItemCount; a++) {
        if((SettingsItem)a == SettingsItemAbout) continue;
        CHECK(vp_settings_effect(&v, (SettingsItem)a, SettingsActionOkLong).kind == SettingsEffectNone && vp_settings_effect(&v, (SettingsItem)a, SettingsActionBack).kind == SettingsEffectNone);
    }
    static const SettingsItem read_only[] = {SettingsItemNoiseDl, SettingsItemNoiseUl, SettingsItemNoisePmr, SettingsItemAntenna};
    for(size_t i = 0; i < sizeof read_only / sizeof read_only[0]; i++) for(int a = 0; a <= (int)SettingsActionBack; a++) CHECK(vp_settings_effect(&v, read_only[i], (SettingsAction)a).kind == SettingsEffectNone);
    /* Safe Mode: one way only, OK or LEFT clear it, nothing switches it on */
    v.safe_mode = true;
    CHECK(vp_settings_effect(&v, SettingsItemSafeMode, SettingsActionOk).kind == SettingsEffectClearSafeMode && vp_settings_effect(&v, SettingsItemSafeMode, SettingsActionLeft).kind == SettingsEffectClearSafeMode);
    CHECK(vp_settings_effect(&v, SettingsItemSafeMode, SettingsActionRight).kind == SettingsEffectNone);
    v.safe_mode = false;
    for(int a = 0; a <= (int)SettingsActionBack; a++) CHECK(vp_settings_effect(&v, SettingsItemSafeMode, (SettingsAction)a).kind == SettingsEffectNone);
    /* UP / DOWN and a row out of range never change a value */
    for(int a = 0; a < (int)SettingsItemCount; a++) {
        CHECK(vp_settings_effect(&v, (SettingsItem)a, SettingsActionUp).kind == SettingsEffectNone && vp_settings_effect(&v, (SettingsItem)a, SettingsActionDown).kind == SettingsEffectNone);
        CHECK(vp_settings_effect(&v, (SettingsItem)a, SettingsActionNone).kind == SettingsEffectNone);
    }
    CHECK(vp_settings_effect(&v, SettingsItemCount, SettingsActionOk).kind == SettingsEffectNone);
    /* every value a key sets is a value of the row */
    for(int it = 0; it < 20000; it++) {
        SettingsValues r = custom_values();
        r.mode = (AppMode)(rnd() % (uint32_t)ModeCount); r.sensitivity = (uint8_t)(rnd() % 40U); r.manual_dbm = (int8_t)(-(int32_t)(rnd() % 120U));
        r.siren_level = (SirenLevel)(rnd() % SirenLevelCount); r.language = (VpLanguage)(rnd() % 2U); r.safe_mode = (rnd() & 1U) != 0U;
        r.auto_scan = (VpAutoScan)(rnd() % (uint32_t)AutoScanCount);
        const SettingsItem item = (SettingsItem)(rnd() % SettingsItemCount);
        const SettingsEffect x = vp_settings_effect(&r, item, (SettingsAction)(rnd() % ((uint32_t)SettingsActionBack + 1U)));
        if(x.kind == SettingsEffectSet) CHECK(x.index < vp_settings_value_count(&r, item) && x.index != vp_settings_value_index(&r, item));
        CHECK(vp_settings_value_index(&r, item) < vp_settings_value_count(&r, item));
    }
}

/* ---- the taps of the About row: three short OK within ABOUT_TAP_WINDOW_MS ---- */
static void test_custom_about_taps(void) {
    SettingsTaps t = {.count = 0U, .first_ms = 0U};
    CHECK(!vp_settings_about_tap(&t, 1000U) && !vp_settings_about_tap(&t, 1200U) && vp_settings_about_tap(&t, 1000U + ABOUT_TAP_WINDOW_MS));
    CHECK(t.count == 0U);                                                                     /* the count starts over */
    CHECK(!vp_settings_about_tap(&t, 5000U) && !vp_settings_about_tap(&t, 5100U) && !vp_settings_about_tap(&t, 5000U + ABOUT_TAP_WINDOW_MS + 1U));
    CHECK(t.count == 1U && t.first_ms == 5000U + ABOUT_TAP_WINDOW_MS + 1U);                    /* too late: that tap is a new first one */
    CHECK(!vp_settings_about_tap(&t, t.first_ms + 10U) && vp_settings_about_tap(&t, t.first_ms + 20U));
    /* across the wrap of the tick counter */
    t = (SettingsTaps){.count = 0U, .first_ms = 0U};
    CHECK(!vp_settings_about_tap(&t, UINT32_MAX - 100U) && !vp_settings_about_tap(&t, UINT32_MAX) && vp_settings_about_tap(&t, 200U));
    /* four taps in a row: the third opens, the fourth is the first of a new count */
    t = (SettingsTaps){.count = 0U, .first_ms = 0U};
    int opened = 0;
    for(uint32_t k = 0; k < 4U; k++) opened += vp_settings_about_tap(&t, 10000U + k * 50U) ? 1 : 0;
    CHECK(opened == 1 && t.count == 1U);
}

/* The window in pixels, as the invariants of core/vp_settings_nav.h say: the selected row whole in the window, or (a long block
   being read) the window on one of the block's stops; the window inside the list. */
static bool custom_nav_sane(const SettingsNav* nav, const SettingsValues* v, const SettingsBlocks* b) {
    SettingsItem rows[SettingsItemCount];
    uint16_t y[SettingsItemCount];
    uint32_t total = 0;
    const uint32_t count = vp_settings_layout(v, b, rows, y, &total);
    const uint32_t max_top = (total > SETTINGS_WINDOW_H) ? total - SETTINGS_WINDOW_H : 0U;
    uint32_t visible = 0;
    const uint32_t pos = vp_settings_nav_position(nav, v, &visible);
    if(visible != count || pos >= count || rows[pos] != nav->selected || !vp_settings_row_visible(v, nav->selected)) return false;
    if(nav->top > max_top) return false;
    const uint32_t lines = vp_settings_block_lines(b, nav->selected);
    /* The first row's own stop is the head stop: the row whole, a whole line of the head at the top, as much head as fits */
    const uint32_t under = vp_settings_block_lines(b, rows[0]);
    const uint32_t bottom = (uint32_t)y[0] + SETTINGS_ROW_H + ((under <= SETTINGS_SHORT_BLOCK_LINES) ? under * SETTINGS_LINE_H : 0U);
    const uint32_t need = (bottom > SETTINGS_WINDOW_H) ? bottom - SETTINGS_WINDOW_H : 0U;
    uint32_t head_top = ((need + SETTINGS_LINE_H - 1U) / SETTINGS_LINE_H) * SETTINGS_LINE_H;
    if(head_top > y[0]) head_top = y[0];
    if(y[0] != (uint32_t)b->head * SETTINGS_LINE_H) return false;
    if((pos == 0U) && !((lines > SETTINGS_SHORT_BLOCK_LINES) && (nav->top > head_top))) return nav->top == head_top;
    if((lines > SETTINGS_SHORT_BLOCK_LINES) && (pos == 0U) && (nav->top == y[0])) return true; /* the row at the top, the head scrolled away */
    if((lines > SETTINGS_SHORT_BLOCK_LINES) && (nav->top > y[pos])) {
        const uint32_t start = (uint32_t)y[pos] + SETTINGS_ROW_H;
        const uint32_t last = start + ((lines > SETTINGS_BLOCK_SCREEN_LINES) ? (lines - SETTINGS_BLOCK_SCREEN_LINES) : 0U) * SETTINGS_LINE_H;
        if(nav->top == max_top) return true; /* the About block ends the list: its last stop is the end of the list */
        return (nav->top >= start) && (nav->top <= last) && (((nav->top - start) % SETTINGS_LINE_H) == 0U);
    }
    return (y[pos] >= nav->top) && ((uint32_t)y[pos] + SETTINGS_ROW_H <= (uint32_t)nav->top + SETTINGS_WINDOW_H);
}

/* ---- the selection and the window (pixels, and the text of the About accordion under its row; About is the LAST row) ---- */
static void test_custom_settings_nav(void) {
    SettingsValues off = custom_values();
    SettingsBlocks closed = {.about = 0U};
    SettingsNav nav = {.selected = SettingsItemReadReports, .top = 0U};
    uint32_t visible = 0;
    CHECK(vp_settings_nav_position(&nav, &off, &visible) == 0U && visible == 28U);
    CHECK(SETTINGS_WINDOW_H == 51U && SETTINGS_ROW_H == 17U && SETTINGS_LINE_H == 9U);
    /* DOWN: the window follows once the selection leaves it, a row at a time (17 px) */
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 1, true) && nav.selected == SettingsItemNfcReport && nav.top == 0U);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 1, true) && nav.selected == SettingsItemMode && nav.top == 0U);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 1, true) && nav.selected == SettingsItemThreshold && nav.top == 17U);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 1, true) && nav.selected == SettingsItemSensitivity && nav.top == 34U);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 1, true) && nav.selected == SettingsItemManual && nav.top == 51U);
    /* UP on the first row: a short press wraps to the last row (About), a held key stays */
    nav = (SettingsNav){.selected = SettingsItemReadReports, .top = 0U};
    CHECK(!vp_settings_nav_move(&nav, &off, &closed, -1, false) && nav.selected == SettingsItemReadReports && nav.top == 0U);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, -1, true) && nav.selected == SettingsItemAbout && nav.top == 27U * 17U + 17U - 51U);
    CHECK(!vp_settings_nav_move(&nav, &off, &closed, 1, false) && nav.selected == SettingsItemAbout);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 1, true) && nav.selected == SettingsItemReadReports && nav.top == 0U);
    /* an item out of range is drawn on the last row, and a top past the end is pulled back */
    nav = (SettingsNav){.selected = SettingsItemCount, .top = 3000U};
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 0, false) && nav.selected == SettingsItemAbout && nav.top == 27U * 17U + 17U - 51U);

    /* the open accordion, 40 lines, at the END of the list: its row at the top of the window, DOWN scrolls the row away (17 px),
       then one line (9 px) at a time to the last stop, the end of the list, where the last five lines are on the screen. */
    SettingsBlocks open = {.about = 40U};
    uint32_t total = 0;
    (void)vp_settings_layout(&off, &open, NULL, NULL, &total);
    CHECK(total == 28U * 17U + 40U * 9U);
    const uint32_t about_y = 27U * 17U, block_y = about_y + 17U, end_top = total - 51U;
    nav = (SettingsNav){.selected = SettingsItemAbout, .top = (uint16_t)about_y};                       /* as the accordion opens */
    CHECK(vp_settings_nav_move(&nav, &off, &open, 1, true) && nav.selected == SettingsItemAbout && nav.top == block_y);
    uint32_t presses = 0;
    while(nav.top < end_top && presses < 100U) {
        const uint16_t before = nav.top;
        CHECK(vp_settings_nav_move(&nav, &off, &open, 1, false) && nav.selected == SettingsItemAbout && nav.top > before && nav.top <= before + 9U);
        presses++;
    }
    CHECK(nav.top == end_top && presses == 35U);
    CHECK(!vp_settings_nav_move(&nav, &off, &open, 1, false) && nav.selected == SettingsItemAbout && nav.top == end_top);   /* held: the end */
    CHECK(vp_settings_nav_move(&nav, &off, &open, 1, true) && nav.selected == SettingsItemReadReports && nav.top == 0U);           /* short: wraps to the first row */
    CHECK(vp_settings_nav_move(&nav, &off, &open, -1, true) && nav.selected == SettingsItemAbout && nav.top == about_y + 17U - 51U); /* and back: the row, the block under it */
    nav.top = (uint16_t)end_top;
    CHECK(vp_settings_nav_move(&nav, &off, &open, -1, false) && nav.selected == SettingsItemAbout && nav.top == 782U);
    CHECK(vp_settings_nav_move(&nav, &off, &open, -1, false) && nav.selected == SettingsItemAbout && nav.top == 773U);
    nav.top = (uint16_t)block_y;
    CHECK(vp_settings_nav_move(&nav, &off, &open, -1, false) && nav.selected == SettingsItemAbout && nav.top == about_y);
    CHECK(vp_settings_nav_move(&nav, &off, &open, -1, false) && nav.selected == SettingsItemNoisePmr && nav.top == 26U * 17U);   /* UP from the row: the row above */
    /* a window between two stops (a language with other line breaks) goes to the stop above it; closed, back to the row */
    nav = (SettingsNav){.selected = SettingsItemAbout, .top = 480U};
    CHECK(vp_settings_nav_move(&nav, &off, &open, 0, false) && nav.top == 476U);
    nav.top = 3000U;
    CHECK(vp_settings_nav_move(&nav, &off, &open, 0, false) && nav.top == end_top);
    CHECK(vp_settings_nav_move(&nav, &off, &closed, 0, false) && nav.selected == SettingsItemAbout && nav.top == 27U * 17U + 17U - 51U);
    /* a short block (at most three lines: whole under its row) is passed like a gap: DOWN wraps to the first row at once */
    CHECK(SETTINGS_SHORT_BLOCK_LINES == 3U && SETTINGS_BLOCK_SCREEN_LINES == 5U && SETTINGS_LINE_LAST_Y == 43U);
    for(uint8_t lines = 1U; lines <= SETTINGS_SHORT_BLOCK_LINES; lines++) {
        const SettingsBlocks small = {.about = lines};
        nav = (SettingsNav){.selected = SettingsItemAbout, .top = 27U * 17U + 17U - 51U};
        CHECK(vp_settings_nav_move(&nav, &off, &small, 1, true) && nav.selected == SettingsItemReadReports && nav.top == 0U);
        CHECK(vp_settings_nav_move(&nav, &off, &small, -1, true) && nav.selected == SettingsItemAbout && custom_nav_sane(&nav, &off, &small));
    }
    /* four and five lines: one stop (the end of the list, all the lines on the screen), then the first row; six: two stops */
    for(uint8_t lines = 4U; lines <= 6U; lines++) {
        const SettingsBlocks b = {.about = lines};
        const uint32_t end = 27U * 17U + 17U + (uint32_t)lines * 9U - 51U;
        nav = (SettingsNav){.selected = SettingsItemAbout, .top = (uint16_t)about_y};
        CHECK(vp_settings_nav_move(&nav, &off, &b, 1, true) && nav.selected == SettingsItemAbout);
        if(lines == 6U) { CHECK(nav.top == block_y); CHECK(vp_settings_nav_move(&nav, &off, &b, 1, true) && nav.selected == SettingsItemAbout); }
        CHECK(nav.top == end);
        CHECK(vp_settings_nav_move(&nav, &off, &b, 1, true) && nav.selected == SettingsItemReadReports);
        CHECK(vp_settings_nav_move(&nav, &off, &b, -1, true) && nav.selected == SettingsItemAbout && custom_nav_sane(&nav, &off, &b));
    }
    /* random walks over random visibility and blocks: every state keeps the invariants */
    nav = (SettingsNav){.selected = SettingsItemReadReports, .top = 0U};
    for(int it = 0; it < 60000; it++) {
        SettingsValues v = custom_values();
        const SettingsBlocks b = {.head = (uint8_t)(rnd() % 6U), .about = (uint8_t)(((rnd() % 4U) == 0U) ? (rnd() % (SETTINGS_BLOCK_LINES_MAX + 8U)) : 0U),
                                  .report = (uint8_t)(((rnd() % 4U) == 0U) ? (rnd() % (SETTINGS_BLOCK_LINES_MAX + 8U)) : 0U),
                                  .gps_note = (uint8_t)(rnd() % (SETTINGS_SHORT_BLOCK_LINES + 1U))};
        const int32_t step = (int32_t)(rnd() % 3U) - 1;
        (void)vp_settings_nav_move(&nav, &v, &b, 0, false); /* the model is repaired when the values or the blocks change */
        (void)vp_settings_nav_move(&nav, &v, &b, step, (rnd() & 1U) != 0U);
        CHECK(custom_nav_sane(&nav, &v, &b));
        if((rnd() % 64U) == 0U) nav.top = (uint16_t)(rnd() % 2000U);
    }
}

/* ---- the disclaimer at the head of the list, above the first row ---- */
static void test_custom_settings_head(void) {
    const SettingsValues v = custom_values();
    SettingsItem rows[SettingsItemCount];
    uint16_t y[SettingsItemCount];
    uint32_t total = 0;
    /* three lines: the head and the first row (Read Reports) whole at the top of the window (27 + 17 = 44 <= 51) */
    const SettingsBlocks three = {.head = 3U};
    CHECK(vp_settings_layout(&v, &three, rows, y, &total) == 28U && rows[0] == SettingsItemReadReports && y[0] == 27U && y[1] == 44U && total == 27U + 28U * 17U);
    SettingsNav nav = {.selected = SettingsItemReadReports, .top = 0U};
    CHECK(!vp_settings_nav_move(&nav, &v, &three, 0, false) && nav.top == 0U);                              /* the screen opens on it */
    CHECK(vp_settings_nav_move(&nav, &v, &three, 1, true) && nav.selected == SettingsItemNfcReport && nav.top == 44U + 17U - 51U);
    CHECK(vp_settings_nav_move(&nav, &v, &three, -1, true) && nav.selected == SettingsItemReadReports && nav.top == 0U); /* back: the head again */
    CHECK(vp_settings_nav_move(&nav, &v, &three, -1, true) && nav.selected == SettingsItemAbout && nav.top == total - 51U);
    CHECK(vp_settings_nav_move(&nav, &v, &three, 1, true) && nav.selected == SettingsItemReadReports && nav.top == 0U);  /* the wrap shows it */
    CHECK(!vp_settings_nav_move(&nav, &v, &three, -1, false) && nav.top == 0U);                             /* held: stays */
    /* the accordion open at the end of the list: its row at the top, the block's first line ... and UP the row above */
    const SettingsBlocks open = {.head = 3U, .about = 40U};
    const uint32_t about_y = 27U + 27U * 17U;
    nav = (SettingsNav){.selected = SettingsItemAbout, .top = (uint16_t)about_y};
    CHECK(vp_settings_nav_move(&nav, &v, &open, 1, false) && nav.selected == SettingsItemAbout && nav.top == about_y + 17U);
    CHECK(vp_settings_nav_move(&nav, &v, &open, 1, false) && nav.selected == SettingsItemAbout && nav.top == about_y + 26U);
    CHECK(vp_settings_nav_move(&nav, &v, &open, -1, false) && nav.top == about_y + 17U);
    CHECK(vp_settings_nav_move(&nav, &v, &open, -1, false) && nav.selected == SettingsItemAbout && nav.top == about_y);
    CHECK(vp_settings_nav_move(&nav, &v, &open, -1, false) && nav.selected == SettingsItemNoisePmr && nav.top == about_y - 17U);
    nav = (SettingsNav){.selected = SettingsItemReadReports, .top = 0U};
    CHECK(vp_settings_nav_move(&nav, &v, &open, -1, true) && nav.selected == SettingsItemAbout);          /* short: wraps to the last row */
    /* four lines (a language that wraps longer): the first row stays whole, the head's first line goes (the stop is a whole line) */
    const SettingsBlocks four = {.head = 4U};
    nav = (SettingsNav){.selected = SettingsItemReadReports, .top = 0U};
    CHECK(vp_settings_nav_move(&nav, &v, &four, 0, false) && nav.top == 9U);
    CHECK(vp_settings_nav_move(&nav, &v, &four, 1, true) && nav.selected == SettingsItemNfcReport && nav.top == 53U + 17U - 51U);
    CHECK(vp_settings_nav_move(&nav, &v, &four, -1, true) && nav.selected == SettingsItemReadReports && nav.top == 9U);
    /* the text under Read Reports: a short one is whole on the screen with its row, a long one opens with its first line at the top
       and is read line by line; a report is counted late (one screen first, then its real length) */
    for(uint8_t head = 0; head < 6U; head++) for(uint8_t lines = 1U; lines <= SETTINGS_BLOCK_LINES_MAX; lines++) {
        const SettingsBlocks waiting = {.head = head, .report = SETTINGS_BLOCK_SCREEN_LINES}, counted = {.head = head, .report = lines};
        const uint32_t row_y = (uint32_t)head * SETTINGS_LINE_H;
        nav = (SettingsNav){.selected = SettingsItemReadReports, .top = (uint16_t)(row_y + SETTINGS_ROW_H)};
        CHECK(!vp_settings_nav_move(&nav, &v, &waiting, 0, false) && nav.top == row_y + SETTINGS_ROW_H);
        (void)vp_settings_nav_move(&nav, &v, &counted, 0, false);
        CHECK(custom_nav_sane(&nav, &v, &counted));
        if(lines > SETTINGS_SHORT_BLOCK_LINES) CHECK(nav.top == row_y + SETTINGS_ROW_H);
        else CHECK(row_y + SETTINGS_ROW_H + (lines - 1U) * SETTINGS_LINE_H - nav.top <= SETTINGS_LINE_LAST_Y);
        uint32_t downs = 0;
        while(nav.selected == SettingsItemReadReports && downs < 200U) { CHECK(vp_settings_nav_move(&nav, &v, &counted, 1, true)); downs++; }
        CHECK(nav.selected == SettingsItemNfcReport && downs == ((lines > SETTINGS_SHORT_BLOCK_LINES) ? 1U + ((lines > SETTINGS_BLOCK_SCREEN_LINES) ? lines - SETTINGS_BLOCK_SCREEN_LINES : 0U) : 1U));
    }
    /* no head yet (the first frame has not laid it out): the list as before */
    const SettingsBlocks none = {.head = 0U};
    nav = (SettingsNav){.selected = SettingsItemReadReports, .top = 0U};
    CHECK(!vp_settings_nav_move(&nav, &v, &none, 0, false) && nav.top == 0U);
    CHECK(vp_settings_nav_move(&nav, &v, &none, 1, true) && nav.selected == SettingsItemNfcReport && nav.top == 0U);
}

/* ---- the GPS row: its switch, the readout by it, the note under it ---- */
static void test_custom_settings_gps(void) {
    SettingsValues v = custom_values();
    char scratch[SETTINGS_TEXT_CHARS];
    SettingsEffect e;
    /* a switch, Off by default */
    CHECK(vp_settings_kind(SettingsItemGps) == SettingsKindSwitch && vp_settings_value_index(&v, SettingsItemGps) == 0U && vp_settings_value_count(&v, SettingsItemGps) == 2U);
    e = vp_settings_effect(&v, SettingsItemGps, SettingsActionOk); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    e = vp_settings_effect(&v, SettingsItemGps, SettingsActionRight); CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    e = vp_settings_effect(&v, SettingsItemGps, SettingsActionLeft); CHECK(e.kind == SettingsEffectNone);
    /* the readout: nothing while it is off, whatever the status says (the thread may still be winding down) */
    for(int s = 0; s < (int)VpGpsStatusCount; s++) {
        v.gps_status = (VpGpsStatus)s;
        CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), "") && !strcmp(vp_settings_value_text(&v, SettingsItemGps, scratch, sizeof scratch), ""));
    }
    v.gps = true;
    CHECK(vp_settings_value_index(&v, SettingsItemGps) == 1U);
    e = vp_settings_effect(&v, SettingsItemGps, SettingsActionOk); CHECK(e.kind == SettingsEffectSet && e.index == 0U);
    e = vp_settings_effect(&v, SettingsItemGps, SettingsActionLeft); CHECK(e.kind == SettingsEffectSet && e.index == 0U);
    e = vp_settings_effect(&v, SettingsItemGps, SettingsActionRight); CHECK(e.kind == SettingsEffectNone);
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        v.language = (VpLanguage)lang;
        v.gps_status = VpGpsOff; CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), "--"));        /* on, the thread not started yet */
        v.gps_status = VpGpsSilent; CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), "--"));
        v.gps_status = VpGpsSearching; CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), "..."));
        v.gps_status = VpGpsBusy; CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), vp_str(v.language, VpStrGpsBusy)));
        v.gps_status = VpGpsFixed;
        static const uint8_t sats[] = {0U, 4U, 7U, 12U, 99U, 255U};
        static const char* const words[] = {"0", "4", "7", "12", "99", "255"};
        for(size_t k = 0; k < sizeof sats; k++) {
            v.gps_satellites = sats[k];
            CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), words[k]) && !strcmp(vp_settings_value_text(&v, SettingsItemGps, scratch, sizeof scratch), words[k]));
        }
        v.gps_status = (VpGpsStatus)77; CHECK(!strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), "--"));   /* a status that is none */
        CHECK(!strcmp(vp_settings_label(SettingsItemGps, v.language), "GPS"));
    }
    CHECK(!strcmp(vp_str(VpLanguageEn, VpStrGpsNote), "Needs an external dev board with a GPS module.") && !strcmp(vp_str(VpLanguageEn, VpStrGpsBusy), "Busy"));
    /* the note under the row (2 lines in English): a short block, passed like a gap between two rows */
    v = custom_values();
    const SettingsBlocks note = {.about = 0U, .gps_note = 2U};
    SettingsItem rows[SettingsItemCount];
    uint16_t y[SettingsItemCount];
    uint32_t total = 0;
    CHECK(vp_settings_layout(&v, &note, rows, y, &total) == 28U && rows[19] == SettingsItemGps && y[19] == 19U * 17U && y[20] == 20U * 17U + 18U && total == 28U * 17U + 18U);
    CHECK(vp_settings_block_lines(&note, SettingsItemGps) == 2U && vp_settings_block_lines(&note, SettingsItemCsvLog) == 0U && vp_settings_block_lines(NULL, SettingsItemGps) == 0U);
    SettingsNav nav = {.selected = SettingsItemCsvLog, .top = 18U * 17U + 17U - 51U};
    CHECK(vp_settings_nav_move(&nav, &v, &note, 1, true) && nav.selected == SettingsItemGps && nav.top == 19U * 17U + 17U - 51U);
    CHECK(vp_settings_nav_move(&nav, &v, &note, 1, true) && nav.selected == SettingsItemDebug && nav.top == 20U * 17U + 18U + 17U - 51U);
    CHECK(vp_settings_nav_move(&nav, &v, &note, -1, true) && nav.selected == SettingsItemGps && nav.top == 19U * 17U);  /* the row and its note on the screen */
    CHECK(vp_settings_nav_move(&nav, &v, &note, -1, true) && nav.selected == SettingsItemCsvLog && nav.top == 18U * 17U);
    /* the last row with the note above it: the window ends with the list */
    nav = (SettingsNav){.selected = SettingsItemReadReports, .top = 0U};
    CHECK(vp_settings_nav_move(&nav, &v, &note, -1, true) && nav.selected == SettingsItemAbout && nav.top == total - 51U);
    /* Locked (no dev board at the start, or safe mode): Off whatever settings.cfg says, no readout, LEFT / RIGHT / OK do nothing */
    for(int on = 0; on < 2; on++) {
        v = custom_values();
        v.gps = (on != 0); v.gps_locked = true; v.gps_status = VpGpsFixed; v.gps_satellites = 7U;
        CHECK(vp_settings_value_index(&v, SettingsItemGps) == 0U && !strcmp(vp_settings_gps_text(&v, scratch, sizeof scratch), ""));
        CHECK(!strcmp(vp_settings_value_text(&v, SettingsItemGps, scratch, sizeof scratch), ""));
        static const SettingsAction keys[] = {SettingsActionLeft, SettingsActionRight, SettingsActionOk, SettingsActionOkLong};
        for(size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) CHECK(vp_settings_effect(&v, SettingsItemGps, keys[k]).kind == SettingsEffectNone);
        /* the other rows are not locked with it */
        CHECK(vp_settings_effect(&v, SettingsItemCsvLog, SettingsActionOk).kind == SettingsEffectSet);
    }
}

/* ---- the build in words: the calendar of the stamp, the day of the week and the ISO week ---- */
static int64_t custom_days_from_civil(int64_t y, int64_t m, int64_t d) {   /* days since 1970-01-01 (H. Hinnant's algorithm) */
    y -= (m <= 2);
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static void test_custom_build_text(void) {
    /* every day of 2000 .. 2099 against an independent calendar: the weekday (1970-01-01 was a Thursday) and the ISO week (the
       week of its Thursday, counted from the Thursday's year) */
    static const uint8_t month_days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint32_t days = 0;
    for(uint32_t y = 2000; y <= 2099; y++) for(uint32_t m = 1; m <= 12; m++) {
        const bool leap = (y % 4U == 0U) && ((y % 100U != 0U) || (y % 400U == 0U));
        const uint32_t last = month_days[m - 1U] + ((m == 2U && leap) ? 1U : 0U);
        for(uint32_t d = 1; d <= last; d++) {
            const int64_t n = custom_days_from_civil(y, m, d);
            const uint32_t weekday = (uint32_t)((n + 3) % 7);                /* 0 = Monday */
            CHECK(vp_weekday((uint16_t)y, (uint8_t)m, (uint8_t)d) == weekday);
            const int64_t thursday = n - (int64_t)weekday + 3;
            int64_t ty = (int64_t)y + 1;
            while(custom_days_from_civil(ty, 1, 1) > thursday) ty--;
            const uint32_t week = (uint32_t)((thursday - custom_days_from_civil(ty, 1, 1)) / 7 + 1);
            CHECK(vp_iso_week((uint16_t)y, (uint8_t)m, (uint8_t)d) == week);
            days++;
        }
    }
    CHECK(days == 36525U);
    /* known days */
    CHECK(vp_weekday(2026, 11, 18) == 2U && vp_iso_week(2026, 11, 18) == 47U);              /* Wednesday, week 47 */
    CHECK(vp_iso_week(2021, 1, 3) == 53U && vp_iso_week(2026, 12, 31) == 53U && vp_iso_week(2027, 1, 1) == 53U && vp_iso_week(2027, 1, 4) == 1U);
    CHECK(vp_iso_week(2024, 12, 30) == 1U && vp_weekday(2024, 2, 29) == 3U);
    /* the stamp */
    VpDateTime when;
    CHECK(vp_build_datetime("202611180557", &when) && when.year == 2026 && when.month == 11 && when.day == 18 && when.hour == 5 && when.minute == 57 && when.second == 0);
    static const char* const bad[] = {"000000000000", "202613010000", "202602300000", "202611182400", "202611180560", "20261118055", "2026111805570", "20261118a557", "", "202311180557"};
    for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) { VpDateTime w = {7, 7, 7, 7, 7, 7}; CHECK(!vp_build_datetime(bad[i], &w) && w.year == 7); }
    CHECK(vp_build_datetime("202402291200", &when) && when.day == 29 && !vp_build_datetime("202502291200", &when));
    /* the words, in both languages */
    char text[80];
    CHECK(!strcmp(vp_lang_build_text(VpLanguageEn, "202611180557", text, sizeof text), "Build: Wednesday, 18 November 2026, at 05:57, week 47"));
    CHECK(!strcmp(vp_lang_build_text(VpLanguageRo, "202611180557", text, sizeof text), "Build: miercuri, 18 noiembrie 2026, ora 05:57, saptamana 47"));
    CHECK(!strcmp(vp_lang_build_text(VpLanguageEn, "202701010000", text, sizeof text), "Build: Friday, 1 January 2027, at 00:00, week 53"));
    CHECK(!strcmp(vp_lang_build_text(VpLanguageRo, "202609272359", text, sizeof text), "Build: duminica, 27 septembrie 2026, ora 23:59, saptamana 39"));
    CHECK(!strcmp(vp_lang_build_text(VpLanguageEn, "000000000000", text, sizeof text), "Build: -") && !strcmp(vp_lang_build_text(VpLanguageRo, "x", text, sizeof text), "Build: -"));
    CHECK(!strcmp(vp_lang_build_text((VpLanguage)9, "202611180557", text, sizeof text), "Build: Wednesday, 18 November 2026, at 05:57, week 47"));   /* the default: English */
    {   char small[20]; memset(small, 'x', sizeof small);
        CHECK(!strcmp(vp_lang_build_text(VpLanguageEn, "202611180557", small, sizeof small), ""));   /* too small: nothing cut, nothing at all */
        CHECK(!strcmp(vp_lang_build_text(VpLanguageEn, "202611180557", small, 0U), "")); }
    /* the longest text of any build there can be fits the line buffer of the About accordion (core/vp_about.c: 128 bytes) */
    for(uint32_t m = 1; m <= 12; m++) for(uint32_t d = 1; d <= 28; d += 9) for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        char stamp[13];
        char build[128];
        snprintf(stamp, sizeof stamp, "2099%02lu%02lu2359", (unsigned long)m, (unsigned long)d);
        CHECK(strlen(vp_lang_build_text((VpLanguage)lang, stamp, build, sizeof build)) >= 40U && lang_printable_ascii(build));
    }
}

/* The text of block `b` of the accordion. */
static const char* custom_about_text(const AboutAccordionText* a, size_t b) {
    return &a->text[a->start[b]];
}

/* ---- the About accordion: the disclaimer first, the facts of the build and of the Flipper, the author ---- */
static void test_custom_about_accordion(void) {
    static AboutAccordionText a; /* 1.6 KB: not on the stack */
    VpSysInfo info;
    memset(&info, 0, sizeof info);
    info.heap_free = 42189U; info.heap_min_free = 38912U; info.heap_total = 190848U; info.fap_size = 145496U;
    info.api_major = 87U; info.api_minor = 1U; memcpy(info.firmware, "mntm-012", 9U); info.radio = VpRadioInternal;
    static const AboutBlockKind kinds[19] = {AboutBlockContact, AboutBlockBody, AboutBlockContact, AboutBlockContact,
        AboutBlockContact, AboutBlockContact, AboutBlockContact, AboutBlockRule, AboutBlockContact, AboutBlockContact, AboutBlockContact, AboutBlockRule,
        AboutBlockHeading, AboutBlockBody, AboutBlockHeading, AboutBlockBody, AboutBlockRule, AboutBlockQuote, AboutBlockSource};
    static const struct { const char* lines[19]; } want[VP_LANGUAGE_BUILTIN] = {
        [VpLanguageRo] = {{"Versiune: 2.6.1.202612021639", "Build: miercuri, 2 decembrie 2026, ora 16:39, saptamana 49", "Fisierul aplicatiei: 142,1 KB",
            "Memorie: 41,2 KB libera din 186,4 KB", "Minimul de memorie libera: 38,0 KB", "Firmware: mntm-012, API 87.1", "Radio: CC1101 intern", "",
            "Calin Catalin Alexandru", "E-mail: c4talin+flipper\n@googlemail.com", "Web: tulceni.ro", "", "DESPRE MINE", NULL, "STATUS", NULL, "",
            "\"Toate razboaiele se bazeaza pe inselaciune.\"", "Sun Tzu, Arta razboiului, cap. I (adaptare)"}},
        [VpLanguageEn] = {{"Version: 2.6.1.202612021639", "Build: Wednesday, 2 December 2026, at 16:39, week 49", "App file: 142.1 KB",
            "Heap: 41.2 KB free of 186.4 KB", "Lowest free heap: 38.0 KB", "Firmware: mntm-012, API 87.1", "Radio: internal CC1101", "",
            "Calin Catalin Alexandru", "E-mail: c4talin+flipper\n@googlemail.com", "Web: tulceni.ro", "", "DESPRE MINE", NULL, "STATUS", NULL, "",
            "\"Toate razboaiele se bazeaza pe inselaciune.\"", "Sun Tzu, Arta razboiului, cap. I (adaptare)"}},
    };
    char folded[400];
    for(int lang = 0; lang < (int)VP_LANGUAGE_BUILTIN; lang++) {
        const size_t n = vp_about_accordion_text((VpLanguage)lang, &info, "2.6.1.202612021639", "202612021639", &a);
        CHECK(n == 19U && a.count == 19U);
        for(size_t b = 0; b < n && b < 19U; b++) {
            CHECK(a.kind[b] == (uint8_t)kinds[b]);
            const char* text = custom_about_text(&a, b);
            for(size_t k = 0; text[k]; k++) CHECK((((unsigned char)text[k]) >= 0x20U && ((unsigned char)text[k]) < 0x7FU) || (b == 9U && text[k] == '\n'));   /* ASCII for the fonts; the e-mail holds its line break */
            if(want[lang].lines[b] != NULL) CHECK(!strcmp(text, want[lang].lines[b]));
        }
        /* the biography and the status line: the owner's Romanian words, folded, in every language */
        vp_ascii_fold(ABOUT_BIO, folded, sizeof folded);
        CHECK(!strcmp(custom_about_text(&a, 13), folded));
        vp_ascii_fold(ABOUT_STATUS, folded, sizeof folded);
        CHECK(!strcmp(custom_about_text(&a, 15), folded));
        /* No disclaimer in the accordion (it heads the settings list) and nothing of the English page */
        for(size_t b = 0; b < n; b++) {
            CHECK(strstr(custom_about_text(&a, b), "Disclaimer") == NULL && strstr(custom_about_text(&a, b), "Avertisment") == NULL);
            CHECK(strstr(custom_about_text(&a, b), "ABOUT ME") == NULL && strstr(custom_about_text(&a, b), "Giles") == NULL);
        }
        /* the texts follow one another, each with its NUL, with room to spare for the longer languages */
        const size_t used = a.start[n - 1U] + strlen(custom_about_text(&a, n - 1U)) + 1U;
        CHECK(used <= ABOUT_ACCORDION_TEXT_MAX - 256U);
        for(size_t b = 1; b < n; b++) CHECK(a.start[b] == a.start[b - 1U] + strlen(custom_about_text(&a, b - 1U)) + 1U);
    }
    /* the external radio says its VERSION; the internal one never does */
    info.radio = VpRadioExternal; info.ext_chip_version = 0x14U;
    (void)vp_about_accordion_text(VpLanguageEn, &info, APP_VERSION_FULL, APP_BUILD_STAMP, &a);
    CHECK(!strcmp(custom_about_text(&a, 6), "Radio: external CC1101 (0x14)"));
    info.ext_chip_version = 0U;
    (void)vp_about_accordion_text(VpLanguageRo, &info, APP_VERSION_FULL, APP_BUILD_STAMP, &a);
    CHECK(!strcmp(custom_about_text(&a, 6), "Radio: CC1101 extern"));
    /* a fact the Flipper did not give is said to be unknown, never invented; without the heap, no lowest heap either */
    VpSysInfo none;
    memset(&none, 0, sizeof none);
    CHECK(vp_about_accordion_text(VpLanguageEn, &none, "2.6.1.202612021639", "000000000000", &a) == 18U);
    CHECK(!strcmp(custom_about_text(&a, 1), "Build: -") && !strcmp(custom_about_text(&a, 2), "App file: unknown") && !strcmp(custom_about_text(&a, 3), "Heap: unknown"));
    CHECK(!strcmp(custom_about_text(&a, 4), "Firmware: unknown") && !strcmp(custom_about_text(&a, 5), "Radio: internal CC1101"));
    /* a language out of range shows the English texts */
    CHECK(vp_about_accordion_text((VpLanguage)99, &info, APP_VERSION_FULL, APP_BUILD_STAMP, &a) == 19U && !strncmp(custom_about_text(&a, 0), "Version:", 8U));
    /* the version of this build is the one written */
    (void)vp_about_accordion_text(VpLanguageEn, &info, APP_VERSION_FULL, APP_BUILD_STAMP, &a);
    CHECK(!strncmp(custom_about_text(&a, 0), "Version: 2.6.1.", 15U) && strlen(custom_about_text(&a, 0)) == strlen("Version: 2.6.1.202612021639"));
    /* kilobytes: one decimal, rounded, the decimal mark of the language; a buffer too small gives "" */
    static const struct { uint32_t bytes; const char* en; const char* ro; } kb[] = {
        {0U, "0.0 KB", "0,0 KB"}, {51U, "0.0 KB", "0,0 KB"}, {52U, "0.1 KB", "0,1 KB"}, {1023U, "1.0 KB", "1,0 KB"}, {1024U, "1.0 KB", "1,0 KB"},
        {145496U, "142.1 KB", "142,1 KB"}, {UINT32_MAX, "4194304.0 KB", "4194304,0 KB"}};
    char out[24];
    for(size_t i = 0; i < sizeof kb / sizeof kb[0]; i++) {
        CHECK(!strcmp(vp_about_kilobytes(VpLanguageEn, kb[i].bytes, out, sizeof out), kb[i].en));
        CHECK(!strcmp(vp_about_kilobytes(VpLanguageRo, kb[i].bytes, out, sizeof out), kb[i].ro));
    }
    CHECK(!strcmp(vp_about_kilobytes(VpLanguageEn, 145496U, out, 8U), "") && !strcmp(vp_about_kilobytes(VpLanguageEn, 145496U, out, 0U), ""));
}

static void test_custom(void) {
    test_telemetry();
    test_custom_settings_rows();
    test_custom_settings_effects();
    test_custom_settings_nav();
    test_custom_settings_gps();
    test_custom_settings_head();
    test_custom_about_taps();
    test_custom_build_text();
    test_custom_about_accordion();
}
