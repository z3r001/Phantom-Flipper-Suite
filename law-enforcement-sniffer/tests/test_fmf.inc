/* ---- core/vp_melody_fmf.c: the Flipper Music Format (.fmf) read into the melody table (2.2) ---- */

#define FH "Filetype: Flipper Music Format\nVersion: 0\n"
#define FB "BPM: 120\nDuration: 4\nOctave: 5\n"

static VpMelodyParse fmf_parse_str(const char* text, VpMelody* out) {
    return vp_melody_parse_fmf(text, strlen(text), false, out);
}

static void fmf_expect_error(const char* text, VpMelodyError error) {
    VpMelody m;
    memset(&m, 0xA5, sizeof(m));
    const VpMelodyParse r = fmf_parse_str(text, &m);
    CHECK(r.error == error);
    CHECK(m.steps == 0U && m.total_ms == 0U); /* nothing of a file that failed can be played */
    if(r.error != error) printf("  fmf case: %s -> %d (wanted %d)\n", text, (int)r.error, (int)error);
}

static uint32_t fmf_first_hz(const char* notes) {
    char text[256];
    snprintf(text, sizeof text, FH FB "Notes: %s\n", notes);
    VpMelody m;
    const VpMelodyParse r = fmf_parse_str(text, &m);
    return (r.error == MelodyOk) ? m.step[0].freq_hz : 0U;
}

static void test_fmf_notes(void) {
    /* the scale of the firmware: C4 = 261.63 Hz, A4 = 440 Hz, an octave doubles; whole Hz */
    CHECK(fmf_first_hz("4A4") == 440U && fmf_first_hz("4A5") == 880U && fmf_first_hz("4A3") == 220U && fmf_first_hz("4A") == 880U);
    CHECK(fmf_first_hz("4C4") == 262U && fmf_first_hz("4C6") == 1047U && fmf_first_hz("4C#4") == 277U && fmf_first_hz("4c_4") == 277U);
    CHECK(fmf_first_hz("4B#4") == 523U && fmf_first_hz("4G7") == 3136U && fmf_first_hz("4E3") == 165U);
    CHECK(fmf_first_hz("4C1") == 0U && fmf_first_hz("4G2") == 0U && fmf_first_hz("4A2") == 110U && fmf_first_hz("4C9") == 0U && fmf_first_hz("4C8") == 4186U); /* under 100 Hz and over 5 kHz are refused; octave 0 of a note is "the default octave" */
    VpMelody m;
    char text[512];
    /* length, default length, dots, pause: 120 BPM = 500 ms a quarter */
    VpMelodyParse r = fmf_parse_str(FH FB "Notes: 4A, B, 8C, 2D, 4E., 4F.., 4P, 16P\n", &m);
    CHECK(r.error == MelodyOk && m.steps == 8U);
    CHECK(m.step[0].duration_ms == 500U && m.step[1].duration_ms == 500U && m.step[2].duration_ms == 250U && m.step[3].duration_ms == 1000U);
    CHECK(m.step[4].duration_ms == 750U && m.step[5].duration_ms == 1130U); /* as the firmware: +50 % of what there is, per dot: 500 x 1.5 x 1.5 = 1125 -> the nearest 10 ms */
    CHECK(m.step[6].freq_hz == 0U && m.step[6].freq_end_hz == 0U && m.step[6].volume_pct == 0U && m.step[6].duration_ms == 500U);
    CHECK(m.step[7].duration_ms == 130U && m.step[0].volume_pct == 100U && m.step[0].freq_end_hz == m.step[0].freq_hz);
    CHECK(m.repeat == 1U && m.pause_ms == 0U && m.cycle_ms == m.total_ms && m.step[7].end_ms == m.cycle_ms);
    /* two equal notes in a row: one frame of silence out of the first, the cycle does not grow */
    r = fmf_parse_str(FH FB "Notes: 4A, 4A\n", &m);
    CHECK(r.error == MelodyOk && m.steps == 3U && m.cycle_ms == 1000U);
    CHECK(m.step[0].duration_ms == 490U && m.step[0].end_ms == 490U && m.step[1].freq_hz == 0U && m.step[1].duration_ms == 10U && m.step[1].end_ms == 500U &&
          m.step[2].duration_ms == 500U && m.step[2].end_ms == 1000U);
    /* a very fast note lasts at least one frame; the sound is played by the same frame function as a .csv */
    r = fmf_parse_str("Filetype: Flipper Music Format\nVersion: 0\nBPM: 999\nDuration: 128\nOctave: 5\nNotes: A\n", &m);
    CHECK(r.error == MelodyOk && m.step[0].duration_ms == MELODY_STEP_MIN_MS);
    r = fmf_parse_str(FH FB "Notes: 4A\n", &m);
    SirenFrame f;
    CHECK(r.error == MelodyOk && vp_melody_frame(&m, 0U, SirenHigh, false, &f) && f.sound && f.freq_hz == 880U && f.volume_permille == vp_siren_level_permille(SirenHigh));
    CHECK(!vp_melody_frame(&m, 500U, SirenHigh, false, &f));
    /* repeat_count and pause_between_cycles_ms; more repeats than fit in 10 s play as many whole cycles as fit */
    r = fmf_parse_str(FH FB "repeat_count: 2\npause_between_cycles_ms: 205\nNotes: 4A, 4B\n", &m);
    CHECK(r.error == MelodyOk && m.repeat == 2U && m.pause_ms == 210U && m.cycle_ms == 1000U && m.total_ms == 2210U);
    snprintf(text, sizeof text, FH FB "repeat_count: 10\nNotes: 4A, 4B, 4C6, 4D6, 4E6, 4F6\n");
    r = fmf_parse_str(text, &m);
    CHECK(r.error == MelodyOk && m.cycle_ms == 3000U && m.repeat == 3U && m.total_ms == 9000U);
    /* a long song is cut, not refused (R1): 30 quarters at 120 BPM are 15 s: 20 notes (10 s) are kept, once, however many repeats */
    {
        char big[MELODY_FILE_MAX];
        size_t n = (size_t)snprintf(big, sizeof big, FH FB "repeat_count: 5\nNotes: ");
        for(int i = 0; i < 30; i++) n += (size_t)snprintf(&big[n], sizeof big - n, "4%c, ", (i % 2) ? 'B' : 'A');
        r = vp_melody_parse_fmf(big, n, false, &m);
        CHECK(r.error == MelodyOk && r.cut_at == 20U && m.steps == 20U && m.cycle_ms == 10000U && m.total_ms == 10000U && m.repeat == 1U);
        CHECK(m.step[19].end_ms == 10000U && m.step[0].freq_hz == 880U && m.step[1].freq_hz == 988U);
        /* a note that does not fit is dropped whole: the 21st would end at 10500 ms; the notes after it are not read (a bad one included) */
        n = (size_t)snprintf(big, sizeof big, FH FB "Notes: ");
        for(int i = 0; i < 20; i++) n += (size_t)snprintf(&big[n], sizeof big - n, "4%c, ", (i % 2) ? 'B' : 'A');
        n += (size_t)snprintf(&big[n], sizeof big - n, "4A, 4H, 99999X\n");
        r = vp_melody_parse_fmf(big, n, false, &m);
        CHECK(r.error == MelodyOk && r.cut_at == 20U && m.steps == 20U && m.total_ms == 10000U);
        /* the table: 97 short alternating notes (60 ms each): 96 steps kept */
        n = (size_t)snprintf(big, sizeof big, "Filetype: Flipper Music Format\nVersion: 0\nBPM: 240\nDuration: 16\nOctave: 5\nNotes: ");
        for(unsigned i = 0; i < 97U; i++) n += (size_t)snprintf(&big[n], sizeof big - n, "%s,", (i % 2U) ? "A" : "B");
        r = vp_melody_parse_fmf(big, n, false, &m);
        CHECK(r.error == MelodyOk && m.steps == 96U && r.cut_at == 96U && m.total_ms == 96U * 60U);
        n = (size_t)snprintf(big, sizeof big, "Filetype: Flipper Music Format\nVersion: 0\nBPM: 240\nDuration: 16\nOctave: 5\nNotes: ");
        for(unsigned i = 0; i < 96U; i++) n += (size_t)snprintf(&big[n], sizeof big - n, "%s,", (i % 2U) ? "A" : "B");
        r = vp_melody_parse_fmf(big, n, false, &m);
        CHECK(r.error == MelodyOk && m.steps == 96U && r.cut_at == 0U); /* the limit itself: nothing is cut */
        /* equal notes need two steps: with room for one only the pair is not started (the first note stays whole) */
        n = (size_t)snprintf(big, sizeof big, "Filetype: Flipper Music Format\nVersion: 0\nBPM: 240\nDuration: 16\nOctave: 5\nNotes: ");
        for(unsigned i = 0; i < 95U; i++) n += (size_t)snprintf(&big[n], sizeof big - n, "%s,", (i % 2U) ? "A" : "B");
        n += (size_t)snprintf(&big[n], sizeof big - n, "B,B\n"); /* the 95th note is B (i = 94): the 96th, B, needs a gap step: no room */
        r = vp_melody_parse_fmf(big, n, false, &m);
        CHECK(r.error == MelodyOk && m.steps == 95U && r.cut_at == 95U && m.step[94].duration_ms == 60U);
    }
    /* a file read in part (the first MELODY_FILE_MAX bytes of a bigger one): the note cut in two is dropped, the song is played once */
    {
        const char* part = FH FB "repeat_count: 3\nNotes: 4A, 4B, 4C6, 4D";
        r = vp_melody_parse_fmf(part, strlen(part), true, &m);
        CHECK(r.error == MelodyOk && m.steps == 3U && r.cut_at == 3U && m.repeat == 1U && m.step[2].freq_hz == 1047U);
        const char* cut_header = FH "BPM: 120\nDuration: 4\nOctave: 5\nNotes: 4A, 4B\nXYZ: 1\nBPM: 1";
        r = vp_melody_parse_fmf(cut_header, strlen(cut_header), true, &m);
        CHECK(r.error == MelodyOk && m.steps == 2U && r.cut_at == 0U); /* a cut last line that is not Notes is not read; the notes were whole */
        const char* cut_bpm = FH "Duration: 4\nOctave: 5\nNotes: 4A, 4B\nBPM: 1";
        r = vp_melody_parse_fmf(cut_bpm, strlen(cut_bpm), true, &m);
        CHECK(r.error == MelodyErrHeader); /* the header was cut: nothing to go on */
        const char* whole = FH FB "Notes: 4A, 4B\n";
        r = vp_melody_parse_fmf(whole, strlen(whole), true, &m);
        CHECK(r.error == MelodyOk && m.steps == 2U && r.cut_at == 0U); /* the Notes line ended inside the part: nothing was cut */
        const char* one = FH FB "Notes: 4";
        r = vp_melody_parse_fmf(one, strlen(one), true, &m);
        CHECK(r.error == MelodyErrNoSteps);
    }
}

static void test_fmf_header(void) {
    VpMelody m;
    /* the firmware's file: keys in any order and any case, comments, unknown keys, CRLF, a byte order mark, blanks around a value */
    VpMelodyParse r = fmf_parse_str("\xEF\xBB\xBF" "# a song\r\nfiletype:  flipper music format \r\nVERSION: 0\r\nTitle: not read\r\nnotes: 4a5,\t4B5\r\nBpm:120\r\nDURATION : 4\r\noctave: 5\r\n", &m);
    CHECK(r.error == MelodyOk && m.steps == 2U && m.step[0].freq_hz == 880U && m.step[1].freq_hz == 988U);
    /* the first occurrence of a key counts, as in the firmware */
    r = fmf_parse_str(FH FB "BPM: 60\nNotes: 4A\nNotes: 4B, 4B\n", &m);
    CHECK(r.error == MelodyOk && m.steps == 1U && m.step[0].duration_ms == 500U);
    /* a note's own octave and length over the header's */
    r = fmf_parse_str("Filetype: Flipper Music Format\nVersion: 0\nBPM: 120\nDuration: 8\nOctave: 4\nNotes: A, 4A5, C#6.\n", &m);
    CHECK(r.error == MelodyOk && m.step[0].freq_hz == 440U && m.step[0].duration_ms == 250U && m.step[1].freq_hz == 880U && m.step[1].duration_ms == 500U &&
          m.step[2].freq_hz == 1109U && m.step[2].duration_ms == 380U);
    fmf_expect_error("", MelodyErrEmpty);
    fmf_expect_error("Version: 0\n" FB "Notes: 4A\n", MelodyErrHeader);
    fmf_expect_error("Filetype: Flipper SubGhz RAW File\nVersion: 0\n" FB "Notes: 4A\n", MelodyErrHeader);
    fmf_expect_error("Filetype: Flipper Music Format\n" FB "Notes: 4A\n", MelodyErrHeader);
    fmf_expect_error("Filetype: Flipper Music Format\nVersion: 1\n" FB "Notes: 4A\n", MelodyErrHeader);
    fmf_expect_error(FH "Duration: 4\nOctave: 5\nNotes: 4A\n", MelodyErrHeader); /* BPM missing */
    fmf_expect_error(FH "BPM: 120\nOctave: 5\nNotes: 4A\n", MelodyErrHeader);
    fmf_expect_error(FH "BPM: 120\nDuration: 4\nNotes: 4A\n", MelodyErrHeader);
    fmf_expect_error(FH "BPM: 0\nDuration: 4\nOctave: 5\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH "BPM: 1000\nDuration: 4\nOctave: 5\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH "BPM: 12x\nDuration: 4\nOctave: 5\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH "BPM: 120\nDuration: 0\nOctave: 5\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH "BPM: 120\nDuration: 129\nOctave: 5\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH "BPM: 120\nDuration: 4\nOctave: 17\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH FB "repeat_count: 11\nNotes: 4A\n", MelodyErrDirective);
    fmf_expect_error(FH FB "pause_between_cycles_ms: 5005\nNotes: 4A\n", MelodyErrDirective);
    r = fmf_parse_str(FH FB "pause_between_cycles_ms: 5004\nrepeat_count: 2\nNotes: 4A\n", &m);
    CHECK(r.error == MelodyOk && m.pause_ms == 5000U); /* as a .csv: half a frame over the limit rounds down to it */
    fmf_expect_error(FH FB, MelodyErrNoSteps);
    fmf_expect_error(FH FB "Notes: ,,\n", MelodyErrNoSteps);
    /* the notes: a letter outside A-G and P, a length or an octave or dots out of range, a number without its letter */
    fmf_expect_error(FH FB "Notes: 4H\n", MelodyErrRow);
    fmf_expect_error(FH FB "Notes: 4A, 4\n", MelodyErrRow);
    fmf_expect_error(FH FB "Notes: 129A\n", MelodyErrRow);
    fmf_expect_error(FH FB "Notes: 4A17\n", MelodyErrRow);
    fmf_expect_error(FH FB "Notes: 4A.................\n", MelodyErrRow);
    fmf_expect_error(FH FB "Notes: 4C1\n", MelodyErrFrequency);
    fmf_expect_error(FH FB "Notes: 4A, 4C9\n", MelodyErrFrequency);
    fmf_expect_error("Filetype: Flipper Music Format\nVersion: 0\nBPM: 1\nDuration: 1\nOctave: 5\nNotes: A\n", MelodyErrDuration); /* a 4 s whole note x4 */
    /* the error names the line of Notes */
    r = fmf_parse_str(FH FB "# c\nNotes: 4H\n", &m);
    CHECK(r.error == MelodyErrRow && r.line == 7U);
    /* a file over MELODY_FILE_MAX is refused */
    {
        static char big[MELODY_FILE_MAX + 8U];
        memset(big, ' ', sizeof big);
        r = vp_melody_parse_fmf(big, MELODY_FILE_MAX + 1U, false, &m);
        CHECK(r.error == MelodyErrTooBig);
        r = vp_melody_parse_fmf(NULL, 4U, false, &m);
        CHECK(r.error == MelodyErrEmpty);
    }
}

static void test_fmf_names(void) {
    CHECK(vp_melody_name_ok("song.fmf", 8U) && vp_melody_name_ok("SONG.FMF", 8U) && vp_melody_name_ok("my song.Fmf", 11U) && vp_melody_name_ok("a.fmf", 5U));
    CHECK(!vp_melody_name_ok(".fmf", 4U) && !vp_melody_name_ok("song.fmx", 8U) && !vp_melody_name_ok("song.fm", 7U) && !vp_melody_name_ok("song.fmf.txt", 12U));
    CHECK(vp_melody_name_is_fmf("song.fmf", 8U) && vp_melody_name_is_fmf("SONG.FMF", 8U) && !vp_melody_name_is_fmf("song.csv", 8U) && !vp_melody_name_is_fmf("fmf", 3U) &&
          !vp_melody_name_is_fmf(NULL, 0U));
    CHECK(vp_melody_path_ok("Pack/ro/siren.fmf", 17U) && vp_melody_path_ok("Pack/siren.csv", 14U) && !vp_melody_path_ok("Pack/../siren.fmf", 17U));
}

static void test_fmf(void) {
    test_fmf_notes();
    test_fmf_header();
    test_fmf_names();
}
