/* ---- core/vp_melody.c: the custom melody (the .csv grammar, its limits, the frame of a moment) and its settings.cfg keys ---- */

static VpMelodyParse melody_parse_str(const char* text, VpMelody* out) {
    return vp_melody_parse(text, strlen(text), out);
}

#define MH MELODY_HEADER "\n"

static void melody_expect_error(const char* text, VpMelodyError error, uint32_t line) {
    VpMelody m;
    memset(&m, 0xA5, sizeof(m));
    const VpMelodyParse r = melody_parse_str(text, &m);
    CHECK(r.error == error);
    CHECK(r.line == line);
    CHECK(m.steps == 0U && m.total_ms == 0U); /* nothing of a file that failed can be played */
    SirenFrame f;
    CHECK(!vp_melody_frame(&m, 0U, SirenHigh, false, &f) && !f.sound);
    if(r.error != error || r.line != line) printf("  melody case: %s -> %d line %u\n", text, (int)r.error, (unsigned)r.line);
}

static void test_melody_parse(void) {
    VpMelody m;
    /* the smallest valid file: the header and one step; defaults: one cycle, no pause */
    VpMelodyParse r = melody_parse_str(MH "1200,1200,120,70\n", &m);
    CHECK(r.error == MelodyOk && m.steps == 1U && m.repeat == 1U && m.pause_ms == 0U && m.cycle_ms == 120U && m.total_ms == 120U);
    CHECK(m.step[0].freq_hz == 1200U && m.step[0].freq_end_hz == 1200U && m.step[0].duration_ms == 120U && m.step[0].end_ms == 120U &&
          m.step[0].volume_pct == 70U);
    /* no newline at the end, CRLF, comments, blank lines, directives */
    r = melody_parse_str("# a comment, not a directive: x y\r\n\r\n# repeat_count=3\r\n#pause_between_cycles_ms=200\r\n" MELODY_HEADER
                         "\r\n1500,1900,180,85\r\n   \r\n# between rows\r\n1900,1500,180,85\r\n0,0,100,0", &m);
    CHECK(r.error == MelodyOk && m.steps == 3U && m.repeat == 3U && m.pause_ms == 200U && m.cycle_ms == 460U);
    CHECK(m.total_ms == (3U * 460U) + (2U * 200U));
    CHECK(m.step[1].end_ms == 360U && m.step[2].freq_hz == 0U && m.step[2].end_ms == 460U);
    /* the limits themselves are accepted: frequencies, durations, volume, repeat, pause, steps */
    r = melody_parse_str("# repeat_count=10\n# pause_between_cycles_ms=0\n" MH "100,5000,10,0\n5000,100,990,100\n", &m);
    CHECK(r.error == MelodyOk && m.total_ms == 10000U);
    r = melody_parse_str(MH "5000,5000,5000,100\n4990,4990,5000,0\n", &m);
    CHECK(r.error == MelodyOk && m.total_ms == MELODY_TOTAL_MAX_MS);
    {
        char text[MELODY_FILE_MAX];
        size_t at = (size_t)snprintf(text, sizeof(text), MH);
        for(uint32_t i = 0; i < MELODY_STEPS_MAX; i++) at += (size_t)snprintf(&text[at], sizeof(text) - at, "%u,%u,100,50\n", 200U + i, 300U + i);
        r = vp_melody_parse(text, at, &m);
        CHECK(MELODY_STEPS_MAX == 96U && r.error == MelodyOk && m.steps == MELODY_STEPS_MAX && m.total_ms == MELODY_STEPS_MAX * 100U); /* 2.2: 96 steps */
        (void)snprintf(&text[at], sizeof(text) - at, "200,200,10,50\n");
        melody_expect_error(text, MelodyErrSteps, MELODY_STEPS_MAX + 2U);
        /* the file size: exactly the limit is read, one byte more is not */
        memset(text, '#', sizeof(text));
        text[0] = '#';
        r = vp_melody_parse(text, MELODY_FILE_MAX, &m);
        CHECK(r.error == MelodyErrHeader); /* read (one long comment), no header */
        r = vp_melody_parse(text, MELODY_FILE_MAX + 1U, &m);
        CHECK(r.error == MelodyErrTooBig && m.steps == 0U);
    }

    /* every refusal names its line */
    melody_expect_error("", MelodyErrEmpty, 0U);
    melody_expect_error("# only a comment\n", MelodyErrHeader, 0U);
    melody_expect_error(MH, MelodyErrNoSteps, 0U);
    melody_expect_error("1200,1200,120,70\n" MH, MelodyErrHeader, 1U); /* a row before the header */
    melody_expect_error("freq_hz,freq_end_hz,duration_ms\n1,1,1\n", MelodyErrHeader, 1U);
    melody_expect_error("freq_end_hz,freq_hz,duration_ms,volume_pct\n", MelodyErrHeader, 1U); /* columns in another order */
    melody_expect_error(MH "1200,1200,120,70\n" MH, MelodyErrDuplicate, 3U);
    melody_expect_error(" " MH "1200,1200,120,70\n", MelodyErrHeader, 1U);
    melody_expect_error(MH "1200,1200,120\n", MelodyErrRow, 2U); /* a column missing */
    melody_expect_error(MH "1200,1200,120,70,1\n", MelodyErrRow, 2U); /* one too many */
    melody_expect_error(MH "1200,,120,70\n", MelodyErrRow, 2U); /* an empty field */
    melody_expect_error(MH "1200,1200,120,\n", MelodyErrRow, 2U);
    melody_expect_error(MH "-1200,1200,120,70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "+1200,1200,120,70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "1200.5,1200,120,70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "1e3,1200,120,70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "1200, 1200,120,70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "1200,1200,120,70 \n", MelodyErrRow, 2U);
    melody_expect_error(MH "1200;1200;120;70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "\"1200\",1200,120,70\n", MelodyErrRow, 2U);
    melody_expect_error(MH "1200,1200,120,70x\n", MelodyErrRow, 2U);
    melody_expect_error(MH "4294967296,1200,120,70\n", MelodyErrRow, 2U); /* too many digits: refused before any overflow */
    melody_expect_error(MH "99999,1200,120,70\n", MelodyErrFrequency, 2U);
    melody_expect_error(MH "99,1200,120,70\n", MelodyErrFrequency, 2U);
    melody_expect_error(MH "1200,5001,120,70\n", MelodyErrFrequency, 2U);
    melody_expect_error(MH "0,1200,120,0\n", MelodyErrFrequency, 2U); /* a pause needs both 0 */
    melody_expect_error(MH "1200,0,120,0\n", MelodyErrFrequency, 2U);
    melody_expect_error(MH "1200,1200,0,70\n", MelodyErrDuration, 2U);
    melody_expect_error(MH "1200,1200,4,70\n", MelodyErrDuration, 2U); /* 2.2: rounded to 0 frames */
    melody_expect_error(MH "1200,1200,5005,70\n", MelodyErrDuration, 2U); /* rounded to 5010: over */
    melody_expect_error(MH "1200,1200,5010,70\n", MelodyErrDuration, 2U);
    melody_expect_error(MH "1200,1200,120,101\n", MelodyErrVolume, 2U);
    melody_expect_error(MH "5000,5000,5000,100\n5000,5000,5000,100\n5000,5000,10,1\n", MelodyErrTooLong, 4U); /* one cycle over */
    melody_expect_error("# repeat_count=2\n" MH "1200,1200,5010,70\n", MelodyErrDuration, 3U);

    melody_expect_error("# repeat_count=0\n" MH "1200,1200,120,70\n", MelodyErrDirective, 1U);
    melody_expect_error("# repeat_count=11\n" MH "1200,1200,120,70\n", MelodyErrDirective, 1U);
    melody_expect_error("# repeat_count=two\n" MH "1200,1200,120,70\n", MelodyErrDirective, 1U);
    melody_expect_error("# repeat_count=\n" MH "1200,1200,120,70\n", MelodyErrDirective, 1U);
    melody_expect_error("# pause_between_cycles_ms=5010\n" MH "1200,1200,120,70\n", MelodyErrDirective, 1U);
    melody_expect_error("# pause_between_cycles_ms=5005\n" MH "1200,1200,120,70\n", MelodyErrDirective, 1U); /* rounded over the limit */
    melody_expect_error("# repeat_count=2\n# repeat_count=2\n" MH "1200,1200,120,70\n", MelodyErrDuplicate, 2U);
    /* 2.2: the tolerance of real files: "# other=..." is a comment, times between two frames are rounded, too many repeats play fewer */
    {   VpMelody t;
        VpMelodyParse q = melody_parse_str("# tempo=120\n# category=Generic siren/alert effect\n" MH "# note=x\n1200,1200,120,70\n", &t);
        CHECK(q.error == MelodyOk && t.steps == 1U && t.total_ms == 120U);
        q = melody_parse_str(MH "1200,1200,125,70\n1300,1300,55,70\n1400,1400,54,70\n1500,1500,5,70\n", &t);
        CHECK(q.error == MelodyOk && t.step[0].duration_ms == 130U && t.step[1].duration_ms == 60U && t.step[2].duration_ms == 50U && t.step[3].duration_ms == 10U && t.cycle_ms == 250U);
        q = melody_parse_str("# repeat_count=2\n# pause_between_cycles_ms=15\n" MH "1200,1200,120,70\n", &t);
        CHECK(q.error == MelodyOk && t.pause_ms == 20U && t.total_ms == 260U);
        q = melody_parse_str("# repeat_count=2\n# pause_between_cycles_ms=10\n" MH "1200,1200,5000,70\n", &t);   /* 2 x 5000 + 10: one cycle fits */
        CHECK(q.error == MelodyOk && t.repeat == 1U && t.total_ms == 5000U);
        q = melody_parse_str("# repeat_count=3\n# pause_between_cycles_ms=500\n" MH "1200,1200,3000,70\n", &t);   /* 3 x 3000 + 2 x 500 = 10000: all fit */
        CHECK(q.error == MelodyOk && t.repeat == 3U && t.total_ms == 10000U);
        q = melody_parse_str("# repeat_count=10\n# pause_between_cycles_ms=500\n" MH "1200,1200,3000,70\n", &t);  /* as many as fit: 3 */
        CHECK(q.error == MelodyOk && t.repeat == 3U && t.total_ms == 10000U); }
    melody_expect_error(MH "# repeat_count=2\n1200,1200,120,70\n", MelodyErrDirective, 2U); /* after the header */
    melody_expect_error("\xEF\xBB\xBF" MH "1200,1200,120,70\n", MelodyErrNotAscii, 1U); /* a BOM */
    melody_expect_error(MH "# m\xC3\xA9lodie\n1200,1200,120,70\n", MelodyErrNotAscii, 2U);
    melody_expect_error(MH "1200,1200,120,70\r\r\n", MelodyErrNotAscii, 2U); /* a lone CR */
    melody_expect_error(MH "1200\t,1200,120,70\n", MelodyErrNotAscii, 2U);
    {
        static const char nul[] = MH "1200,1200,120,70\n\0\n";
        VpMelody n;
        r = vp_melody_parse(nul, sizeof(nul) - 1U, &n);
        CHECK(r.error == MelodyErrNotAscii && r.line == 3U && n.steps == 0U);
    }
    CHECK(strcmp(vp_melody_error_name(MelodyErrRow), "bad row") == 0 && strcmp(vp_melody_error_name(MelodyErrCount), "?") == 0);
}

static void test_melody_frame(void) {
    VpMelody m;
    CHECK(melody_parse_str("# repeat_count=2\n# pause_between_cycles_ms=100\n" MH "1000,2000,100,50\n0,0,50,0\n3000,1000,200,100\n", &m).error == MelodyOk);
    CHECK(m.cycle_ms == 350U && m.total_ms == 800U);
    SirenFrame f;
    const uint32_t mid = SIREN_VOLUME_MID_PERMILLE;
    /* a rising glide: the start frequency at 0, a new frequency every SIREN_STEP_MS, never past the end frequency */
    CHECK(vp_melody_frame(&m, 0U, SirenMid, false, &f) && f.sound && f.freq_hz == 1000U && f.volume_permille == (50U * mid) / 100U);
    CHECK(vp_melody_frame(&m, 19U, SirenMid, false, &f) && f.freq_hz == 1000U);
    CHECK(vp_melody_frame(&m, 20U, SirenMid, false, &f) && f.freq_hz == 1200U);
    CHECK(vp_melody_frame(&m, 50U, SirenMid, false, &f) && f.freq_hz == 1400U); /* held 40 ms: 1000 + 1000 x 40 / 100 */
    CHECK(vp_melody_frame(&m, 99U, SirenMid, false, &f) && f.freq_hz == 1800U && f.freq_hz <= 2000U);
    /* the pause step, the exact boundary to the next step, a falling glide without underflow */
    CHECK(vp_melody_frame(&m, 100U, SirenMid, false, &f) && !f.sound);
    CHECK(vp_melody_frame(&m, 149U, SirenMid, false, &f) && !f.sound);
    CHECK(vp_melody_frame(&m, 150U, SirenHigh, false, &f) && f.sound && f.freq_hz == 3000U && f.volume_permille == 1000U);
    CHECK(vp_melody_frame(&m, 250U, SirenHigh, false, &f) && f.freq_hz == 2000U);
    CHECK(vp_melody_frame(&m, 349U, SirenHigh, false, &f) && f.freq_hz == 1200U && f.freq_hz >= 1000U);
    /* the pause between the cycles, the second cycle, the end */
    CHECK(vp_melody_frame(&m, 350U, SirenHigh, false, &f) && !f.sound);
    CHECK(vp_melody_frame(&m, 449U, SirenHigh, false, &f) && !f.sound);
    CHECK(vp_melody_frame(&m, 450U, SirenMid, false, &f) && f.sound && f.freq_hz == 1000U);
    CHECK(vp_melody_frame(&m, 799U, SirenHigh, false, &f) && f.sound && f.freq_hz == 1200U);
    CHECK(!vp_melody_frame(&m, 800U, SirenHigh, false, &f) && !f.sound);
    CHECK(!vp_melody_frame(&m, 0xFFFFFFFFU, SirenHigh, false, &f) && !f.sound); /* a late timer near the wrap: silent, no index */
    /* the preview: one cycle */
    CHECK(vp_melody_frame(&m, 349U, SirenMid, true, &f) && f.sound);
    CHECK(!vp_melody_frame(&m, 350U, SirenMid, true, &f) && !f.sound);
    /* the volume: Off, Low, volume 0 of a step */
    CHECK(vp_melody_frame(&m, 0U, SirenOff, false, &f) && !f.sound && f.volume_permille == 0U);
    CHECK(vp_melody_frame(&m, 0U, SirenLow, false, &f) && f.volume_permille == (50U * SIREN_VOLUME_LOW_PERMILLE) / 100U);
    VpMelody z;
    CHECK(melody_parse_str(MH "1200,1200,100,0\n", &z).error == MelodyOk);
    CHECK(vp_melody_frame(&z, 50U, SirenHigh, false, &f) && !f.sound);
    /* a late timer jumps straight to the step of the moment: every ms of the sound gives a frame within the table and the limits */
    uint32_t sounds = 0U;
    for(uint32_t t = 0U; t < 900U; t++) {
        const bool more = vp_melody_frame(&m, t, SirenHigh, false, &f);
        CHECK(more == (t < 800U));
        if(f.sound) {
            sounds++;
            CHECK(f.freq_hz >= 1000U && f.freq_hz <= 3000U && f.volume_permille <= 1000U);
        }
    }
    CHECK(sounds == 2U * 300U);
    CHECK(!vp_melody_frame(NULL, 0U, SirenHigh, false, &f) && !f.sound);
}

static void test_melody_names_prefs(void) {
    /* names: base names of the folder only */
    CHECK(vp_melody_name_ok("custom_melody.csv", 17U));
    CHECK(vp_melody_name_ok("A-b_1.CSV", 9U));
    CHECK(vp_melody_name_ok("x.csv", 5U));
    CHECK(!vp_melody_name_ok(".csv", 4U));
    CHECK(!vp_melody_name_ok(".hidden.csv", 11U));
    CHECK(!vp_melody_name_ok("../x.csv", 8U));
    CHECK(!vp_melody_name_ok("a..b.csv", 8U));
    CHECK(!vp_melody_name_ok("sub/x.csv", 9U));
    CHECK(!vp_melody_name_ok("sub\\x.csv", 9U));
    CHECK(!vp_melody_name_ok("/ext/x.csv", 10U));
    CHECK(vp_melody_name_ok("my song.csv", 11U)); /* 2.2: an inner space is a name too */
    CHECK(!vp_melody_name_ok(" song.csv", 9U) && vp_melody_name_ok("song .csv", 9U) && !vp_melody_name_ok("a#b.csv", 7U));
    CHECK(!vp_melody_name_ok("melody.txt", 10U));
    CHECK(!vp_melody_name_ok("melody.csv.wav", 14U));
    CHECK(!vp_melody_name_ok("m\xC3\xA9l.csv", 9U));
    CHECK(vp_melody_name_ok("abcdefghijklmnopqrstuvwxyz0.csv", 31U)); /* 31 characters: the longest */
    CHECK(!vp_melody_name_ok("abcdefghijklmnopqrstuvwxyz01.csv", 32U));
    CHECK(!vp_melody_name_ok(NULL, 5U));
    char unterminated[MELODY_NAME_CHARS];
    memset(unterminated, 'a', sizeof(unterminated));
    CHECK(vp_melody_name_len(unterminated) == MELODY_NAME_CHARS && vp_melody_name_len("ab.csv") == 6U);
    /* 2.2: folders and paths relative to sounds/ */
    CHECK(vp_melody_dir_ok("a", 1U) && vp_melody_dir_ok("Sirene RO", 9U) && vp_melody_dir_ok("v1.2", 4U));
    CHECK(!vp_melody_dir_ok("", 0U) && !vp_melody_dir_ok(".git", 4U) && !vp_melody_dir_ok("..", 2U) && !vp_melody_dir_ok("a/b", 3U) && !vp_melody_dir_ok(" a", 2U) && !vp_melody_dir_ok("a ", 2U));
    CHECK(vp_melody_path_ok("x.csv", 5U) && vp_melody_path_ok("a/x.csv", 7U) && vp_melody_path_ok("a/b/c/x.csv", 11U));
    CHECK(!vp_melody_path_ok("a/b/c/d/x.csv", 13U) && !vp_melody_path_ok("/x.csv", 6U) && !vp_melody_path_ok("a//x.csv", 8U) && !vp_melody_path_ok("a/", 2U));
    CHECK(!vp_melody_path_ok("../x.csv", 8U) && !vp_melody_path_ok("a/../x.csv", 10U) && !vp_melody_path_ok("a/x.txt", 7U) && !vp_melody_path_ok(NULL, 5U) && !vp_melody_path_ok("x.csv", 0U));
    {   char longest[MELODY_PATH_CHARS + 8U];
        memset(longest, 'a', sizeof longest);
        memcpy(&longest[MELODY_PATH_CHARS - 1U - 4U], ".csv", 4U);
        longest[31] = '/'; longest[63] = '/';
        CHECK(vp_melody_path_ok(longest, MELODY_PATH_CHARS - 1U) && !vp_melody_path_ok(longest, MELODY_PATH_CHARS)); }
    CHECK(vp_melody_dir_depth("") == 0U && vp_melody_dir_depth("a") == 1U && vp_melody_dir_depth("a/b") == 2U && vp_melody_dir_depth("a/b/c") == 3U);
    CHECK(vp_melody_path_dir_len("a/b/x.csv", 9U) == 3U && vp_melody_path_dir_len("x.csv", 5U) == 0U);
    {   char j[MELODY_PATH_CHARS];
        CHECK(vp_melody_join("a/b", "x.csv", j, sizeof j) && !strcmp(j, "a/b/x.csv"));
        CHECK(vp_melody_join("", "x.csv", j, sizeof j) && !strcmp(j, "x.csv"));
        CHECK(!vp_melody_join("abc", "x.csv", j, 9U) && j[0] == '\0' && vp_melody_join("abc", "x.csv", j, 10U));
        char p[MELODY_PATH_CHARS];
        memset(p, 'a', sizeof p);
        CHECK(vp_melody_path_len(p) == MELODY_PATH_CHARS && vp_melody_path_len("a/b.csv") == 7U); }

    /* settings.cfg: defaults, the two keys, the round trip, the refusals that keep everything else */
    VpPrefs p;
    vp_prefs_default(&p);
    CHECK(!p.custom_sound && p.custom_file[0] == '\0');
    char buf[PREFS_TEXT_MAX];
    size_t n = vp_prefs_format(&p, buf, sizeof(buf));
    CHECK(n > 0U && strstr(buf, "\nsound_type=builtin\n") != NULL && strstr(buf, "\ncustom_file=\n") != NULL); /* 2.2: every key, empty here */
    p.custom_sound = true;
    memcpy(p.custom_file, "abcdefghijklmnopqrstuvwxyz0.csv", 32U);
    p.language = VpLanguageNl;
    p.manual_dbm = -90;
    n = vp_prefs_format(&p, buf, sizeof(buf));
    CHECK(n > 0U && n < PREFS_TEXT_MAX && strstr(buf, "\nsound_type=custom\n") != NULL && strstr(buf, "\ncustom_file=abcdefghijklmnopqrstuvwxyz0.csv\n") != NULL);
    VpPrefs q;
    VpPrefsParse pr = vp_prefs_parse(buf, n, &q);
    CHECK(pr.header_ok && pr.skipped == 0U && q.custom_sound && strcmp(q.custom_file, p.custom_file) == 0 && q.manual_dbm == -90);
    /* an older file without the keys: builtin, no file; a bad value or a path: that line skipped, the rest kept */
    static const char old[] = "VPS1\nlanguage=ro\nsiren=high\n";
    pr = vp_prefs_parse(old, sizeof(old) - 1U, &q);
    CHECK(pr.header_ok && pr.skipped == 0U && !q.custom_sound && q.custom_file[0] == '\0' && q.siren_level == SirenHigh);
    static const char bad[] = "VPS1\nsound_type=wav\ncustom_file=../../x.csv\ncustom_file=/a/b.csv\ncustom_file=x.txt\nsiren=low\n";
    pr = vp_prefs_parse(bad, sizeof(bad) - 1U, &q);
    CHECK(pr.header_ok && pr.skipped == 4U && !q.custom_sound && q.custom_file[0] == '\0' && q.siren_level == SirenLow);
    static const char retired[] = "VPS1\ncustom=on\nsound_mode=wav\nwav_path=/ext/a.wav\nsound_type=custom\ncustom_file=x.csv\n";
    pr = vp_prefs_parse(retired, sizeof(retired) - 1U, &q);
    CHECK(pr.skipped == 0U && q.custom_sound && strcmp(q.custom_file, "x.csv") == 0); /* the old keys stay dropped */
    /* an unterminated path is never written: the key stays, empty */
    memset(p.custom_file, 'a', sizeof(p.custom_file));
    n = vp_prefs_format(&p, buf, sizeof(buf));
    CHECK(n > 0U && strstr(buf, "\ncustom_file=\n") != NULL && strstr(buf, "aaaaaaaa") == NULL);
}

static void test_melody_rows(void) {
    SettingsValues v;
    memset(&v, 0, sizeof(v));
    v.language = VpLanguageEn;
    v.language_pick = VpLanguageEn;
    char text[SETTINGS_TEXT_CHARS];
    char note[72];
    /* the order: Siren Volume, Custom, Custom File */
    CHECK(SettingsItemCustom == SettingsItemSiren + 1 && SettingsItemCustomFile == SettingsItemSiren + 2);
    CHECK(vp_settings_kind(SettingsItemCustom) == SettingsKindSwitch && vp_settings_kind(SettingsItemCustomFile) == SettingsKindChoice);
    CHECK(strcmp(vp_settings_label(SettingsItemCustom, VpLanguageEn), "Custom") == 0);
    CHECK(strcmp(vp_settings_label(SettingsItemCustomFile, VpLanguageEn), "Custom File") == 0);
    /* the switch */
    CHECK(vp_settings_value_index(&v, SettingsItemCustom) == 0U);
    SettingsEffect e = vp_settings_effect(&v, SettingsItemCustom, SettingsActionOk);
    CHECK(e.kind == SettingsEffectSet && e.index == 1U);
    v.custom.on = true;
    CHECK(vp_settings_value_index(&v, SettingsItemCustom) == 1U);
    /* an empty folder: "--", no move, the note says so */
    CHECK(strcmp(vp_settings_value_text(&v, SettingsItemCustomFile, text, sizeof(text)), "--") == 0);
    CHECK(vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionLeft).kind == SettingsEffectNone);
    CHECK(vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionRight).kind == SettingsEffectNone);
    CHECK(vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionOk).kind == SettingsEffectNone); /* nothing to apply */
    vp_settings_custom_note(&v, note, sizeof(note));
    CHECK(strcmp(note, "No valid melody in sounds/") == 0);
    /* three files, the middle one chosen and valid */
    v.custom.count = 3U;
    v.custom.rank = 1U;
    v.custom.has_prev = true;
    v.custom.has_next = true;
    v.custom.valid = true;
    v.custom.kind = MelodyEntryFile;
    memcpy(v.custom.name, "abcdefghijklmnopqrstuvwxyz0.csv", 32U);
    v.custom.browsing = false; /* the file in use is the one shown: not browsing */
    CHECK(!vp_settings_custom_browsing(&v));
    CHECK(strcmp(vp_settings_value_text(&v, SettingsItemCustomFile, text, sizeof(text)), "2/3") == 0);
    CHECK(vp_settings_value_count(&v, SettingsItemCustomFile) == 3U && vp_settings_value_index(&v, SettingsItemCustomFile) == 1U);
    e = vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionLeft);
    CHECK(e.kind == SettingsEffectCustomFile && e.index == 0U);
    e = vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionRight);
    CHECK(e.kind == SettingsEffectCustomFile && e.index == 1U);
    vp_settings_custom_note(&v, note, sizeof(note));
    CHECK(strcmp(note, "abcdefghijklmnopqrstuvwxyz0.csv") == 0); /* the whole name, never cut */
    e = vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionOk);
    CHECK(e.kind == SettingsEffectCustomApply); /* OK: the shown file is used (or played again) */
    /* browsing: another file shown, valid: the note says OK uses it */
    v.custom.browsing = true; /* another file in use */
    CHECK(vp_settings_custom_browsing(&v));
    vp_settings_custom_note(&v, note, sizeof(note));
    CHECK(strcmp(note, "abcdefghijklmnopqrstuvwxyz0.csv - OK = use it") == 0);
    v.language = VpLanguageRo;
    vp_settings_custom_note(&v, note, sizeof(note));
    CHECK(strcmp(note, "abcdefghijklmnopqrstuvwxyz0.csv - OK = o alegi") == 0);
    v.language = VpLanguageEn;
    /* the last file: no RIGHT (no wrap); not valid: the note says the built-in siren plays */
    v.custom.has_next = false;
    v.custom.valid = false;
    CHECK(vp_settings_effect(&v, SettingsItemCustomFile, SettingsActionRight).kind == SettingsEffectNone);
    vp_settings_custom_note(&v, note, sizeof(note));
    CHECK(strcmp(note, "abcdefghijklmnopqrstuvwxyz0.csv - invalid, built-in siren") == 0);
    v.language = VpLanguageRo;
    vp_settings_custom_note(&v, note, sizeof(note));
    CHECK(strcmp(note, "abcdefghijklmnopqrstuvwxyz0.csv - invalid, sirena standard") == 0);
    char small[8];
    vp_settings_custom_note(&v, small, sizeof(small));
    CHECK(strlen(small) == 7U); /* cut to the room, always terminated */
    /* more files than the row counts */
    v.custom.count = MELODY_FILES_MAX;
    v.custom.rank = MELODY_FILES_MAX - 1U;
    v.custom.more = true;
    CHECK(strcmp(vp_settings_value_text(&v, SettingsItemCustomFile, text, sizeof(text)), "99/99+") == 0);
}

/* the owner's own file (docs_2_1/melodii_politie/sound_of_da_police.csv), byte for byte: valid, 29 steps, 2 x 2580 ms + 260 ms */
static const char melody_owner_file[] =
    "# repeat_count=2\n"
    "# pause_between_cycles_ms=260\n"
    "freq_hz,freq_end_hz,duration_ms,volume_pct\n"
    "1150,1950,90,95\n"
    "1950,2180,40,100\n"
    "2180,1050,110,90\n"
    "0,0,60,0\n"
    "1150,1950,90,95\n"
    "1950,2240,40,100\n"
    "2240,980,120,90\n"
    "0,0,160,0\n"
    "1175,1175,30,100\n"
    "1175,1175,180,82\n"
    "0,0,40,0\n"
    "1175,1175,110,92\n"
    "0,0,30,0\n"
    "1397,1397,30,100\n"
    "1397,1397,140,85\n"
    "0,0,30,0\n"
    "1568,1568,30,100\n"
    "1568,1568,190,88\n"
    "0,0,40,0\n"
    "1397,1397,120,85\n"
    "0,0,30,0\n"
    "1175,1175,30,100\n"
    "1175,1175,210,82\n"
    "0,0,80,0\n"
    "1047,1047,140,85\n"
    "0,0,30,0\n"
    "1175,1175,30,100\n"
    "1175,1175,250,86\n"
    "0,0,100,0\n"
;

static void test_melody_owner_file(void) {
    VpMelody m;
    const VpMelodyParse r = vp_melody_parse(melody_owner_file, sizeof(melody_owner_file) - 1U, &m);
    CHECK(r.error == MelodyOk && m.steps == 29U && m.cycle_ms == 2580U && m.pause_ms == 260U && m.repeat == 2U && m.total_ms == 5420U);
    SirenFrame f;
    CHECK(vp_melody_frame(&m, 0U, SirenHigh, false, &f) && f.sound && f.freq_hz == 1150U && f.volume_permille == 950U);
    CHECK(vp_melody_frame(&m, 2580U, SirenHigh, false, &f) && !f.sound); /* the pause between the two cycles */
    CHECK(vp_melody_frame(&m, 2840U, SirenHigh, false, &f) && f.sound && f.freq_hz == 1150U); /* the second cycle */
    CHECK(!vp_melody_frame(&m, 2580U, SirenHigh, true, &f)); /* the audition / preview: one cycle */
    CHECK(vp_melody_name_ok("sound_of_da_police.csv", 22U));
}

static void test_melody_error_beep(void) {
    SirenFrame f;
    CHECK(vp_error_beep_frame(0U, &f) && f.sound && f.freq_hz == ERROR_BEEP_HZ && f.volume_permille == ERROR_BEEP_PERMILLE);
    CHECK(vp_error_beep_frame(ERROR_BEEP_ON_MS - 1U, &f) && f.sound);
    CHECK(vp_error_beep_frame(ERROR_BEEP_ON_MS, &f) && !f.sound); /* the gap */
    CHECK(vp_error_beep_frame(ERROR_BEEP_ON_MS + ERROR_BEEP_GAP_MS, &f) && f.sound);
    CHECK(vp_error_beep_frame(ERROR_BEEP_MS - 1U, &f) && f.sound);
    CHECK(!vp_error_beep_frame(ERROR_BEEP_MS, &f) && !f.sound);
    CHECK(ERROR_BEEP_HZ < SIREN_FREQ_LOW_HZ && ERROR_BEEP_HZ < (uint32_t)CONFIRM_BEEP_HZ); /* low: never mistaken for the siren or the confirmation */
}

/* 2.3: the roger beep of a strong PMR446 transmission: 1000 Hz 55 ms, 25 ms of silence, 1500 Hz 85 ms, in the volume of the level */
static void test_roger_beep(void) {
    SirenFrame f;
    CHECK(vp_roger_beep_frame(0U, SirenHigh, &f) && f.sound && f.freq_hz == 1000U && f.volume_permille == SIREN_VOLUME_HIGH_PERMILLE);
    CHECK(vp_roger_beep_frame(54U, SirenHigh, &f) && f.sound && f.freq_hz == 1000U);
    CHECK(vp_roger_beep_frame(55U, SirenHigh, &f) && !f.sound); /* the gap */
    CHECK(vp_roger_beep_frame(79U, SirenHigh, &f) && !f.sound);
    CHECK(vp_roger_beep_frame(80U, SirenMid, &f) && f.sound && f.freq_hz == 1500U && f.volume_permille == SIREN_VOLUME_MID_PERMILLE);
    CHECK(vp_roger_beep_frame(164U, SirenLow, &f) && f.sound && f.freq_hz == 1500U && f.volume_permille == SIREN_VOLUME_LOW_PERMILLE);
    CHECK(!vp_roger_beep_frame(165U, SirenHigh, &f) && !f.sound);
    CHECK(ROGER_MS == 165U);
    CHECK(vp_roger_beep_frame(0U, SirenOff, &f) && f.volume_permille == 0U); /* Off: silent volume (the sound is not even started) */
}

static void test_exit_beep(void) {
    SirenFrame f;
    CHECK(vp_exit_beep_frame(0U, SirenHigh, &f) && f.sound && f.freq_hz == EXIT_BEEP_HZ && f.volume_permille == SIREN_VOLUME_HIGH_PERMILLE);
    CHECK(vp_exit_beep_frame(39U, SirenHigh, &f) && f.sound);
    CHECK(vp_exit_beep_frame(40U, SirenHigh, &f) && !f.sound && f.volume_permille == 0U); /* the gap */
    CHECK(vp_exit_beep_frame(79U, SirenHigh, &f) && !f.sound);
    CHECK(vp_exit_beep_frame(80U, SirenLow, &f) && f.sound && f.freq_hz == EXIT_BEEP_HZ && f.volume_permille == SIREN_VOLUME_LOW_PERMILLE);
    CHECK(vp_exit_beep_frame(119U, SirenMid, &f) && f.sound);
    CHECK(!vp_exit_beep_frame(120U, SirenHigh, &f) && !f.sound);
    CHECK(EXIT_BEEP_MS == 120U);
    CHECK(vp_exit_beep_frame(0U, SirenOff, &f) && f.volume_permille == 0U);
}

/* the beeps of the settings: one tone of 40 ms, higher when they open than when they close, quieter than anything the siren level plays */
static void test_settings_beep(void) {
    SirenFrame f;
    CHECK(vp_settings_beep_frame(0U, true, SirenHigh, &f) && f.sound && f.freq_hz == SETTINGS_BEEP_OPEN_HZ && f.volume_permille == 700U);
    CHECK(vp_settings_beep_frame(0U, false, SirenHigh, &f) && f.sound && f.freq_hz == SETTINGS_BEEP_CLOSE_HZ && f.volume_permille == 700U);
    CHECK(vp_settings_beep_frame(39U, true, SirenMid, &f) && f.sound && f.freq_hz == SETTINGS_BEEP_OPEN_HZ && f.volume_permille == 490U);
    CHECK(vp_settings_beep_frame(39U, false, SirenLow, &f) && f.sound && f.freq_hz == SETTINGS_BEEP_CLOSE_HZ && f.volume_permille == 315U);
    CHECK(!vp_settings_beep_frame(40U, true, SirenHigh, &f) && !f.sound && f.volume_permille == 0U);
    CHECK(!vp_settings_beep_frame(0xFFFFFFFFu, false, SirenHigh, &f) && !f.sound);
    CHECK(SETTINGS_BEEP_OPEN_HZ != EXIT_BEEP_HZ && SETTINGS_BEEP_CLOSE_HZ != EXIT_BEEP_HZ); /* leaving the settings is not leaving the app */
}

/* every built-in beep, every millisecond, every level (and one that is not a level): a frame sounds exactly when it has a volume, and
 * at volume Off nothing that follows the level ever starts the speaker */
static void test_beep_frames(void) {
    for(int lv = 0; lv <= (int)SirenLevelCount; lv++) {
        const SirenLevel level = (SirenLevel)lv;
        const uint32_t cap = vp_siren_level_permille(level);
        for(uint32_t t = 0U; t <= 400U; t++) {
            SirenFrame f[5];
            memset(f, 0x5A, sizeof(f)); /* a frame is always written whole */
            const bool more[5] = {vp_roger_beep_frame(t, level, &f[0]), vp_exit_beep_frame(t, level, &f[1]), vp_settings_beep_frame(t, true, level, &f[2]),
                                  vp_settings_beep_frame(t, false, level, &f[3]), vp_error_beep_frame(t, &f[4])};
            const uint32_t length[5] = {ROGER_MS, EXIT_BEEP_MS, SETTINGS_BEEP_MS, SETTINGS_BEEP_MS, ERROR_BEEP_MS};
            for(size_t i = 0; i < 5U; i++) {
                CHECK(more[i] == (t < length[i]));
                CHECK(f[i].sound == (f[i].volume_permille > 0U) && f[i].sound == (f[i].freq_hz > 0U));
                if(!more[i]) CHECK(!f[i].sound);
                if(i < 4U) CHECK(f[i].volume_permille <= cap);
            }
        }
    }
}

/* 2.3: the example written into an empty sounds/ is the asset assets/sounds/custom_melody.csv: a valid melody of 7 steps, repeated twice */
static void test_melody_example_asset(void) {
    static char buf[MELODY_FILE_MAX + 1U];
    const size_t n = read_asset("sounds/custom_melody.csv", buf, MELODY_FILE_MAX);
    buf[n] = 0;
    VpMelody m;
    CHECK(n > 0U && n <= MELODY_FILE_MAX && buf[n - 1U] == '\n' && melody_parse_str(buf, &m).error == MelodyOk && m.steps == 7U && m.repeat == 2U && m.pause_ms == 200U);
}

static void test_melody(void) {
    test_melody_example_asset();
    test_roger_beep();
    test_exit_beep();
    test_settings_beep();
    test_beep_frames();
    test_melody_error_beep();
    test_melody_owner_file();
    test_melody_parse();
    test_melody_frame();
    test_melody_names_prefs();
    test_melody_rows();
}
