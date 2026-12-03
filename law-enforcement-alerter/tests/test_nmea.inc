/* ---------------------------------------------------------------------------------------------------------------- */
/* 2.0: the NMEA sentences of a GPS receiver (core/vp_nmea.c): GGA and RMC from any talker, the checksum, the position in integers */

/* "$" + body + "*hh" with the right checksum. */
static const char* nmea_make(char* out, size_t cap, const char* body) {
    uint8_t sum = 0;
    for(const char* p = body; *p; p++) sum ^= (uint8_t)*p;
    snprintf(out, cap, "$%s*%02X", body, sum);
    return out;
}
static VpNmeaResult nmea_parse_str(const char* sentence, VpGpsFix* fix) { return vp_nmea_parse(sentence, strlen(sentence), fix); }
static VpNmeaResult nmea_feed_str(VpNmeaReader* r, const char* text, VpGpsFix* fix) {
    VpNmeaResult last = VpNmeaNone;
    for(const char* p = text; *p; p++) { const VpNmeaResult x = vp_nmea_feed(r, *p, fix); if(x != VpNmeaNone) last = x; }
    return last;
}

static void test_nmea_sentences(void) {
    VpGpsFix fix;
    char s[128];
    /* the classic GGA of the NMEA references: 48 deg 07.038' N, 11 deg 31.000' E, a GPS fix, 8 satellites */
    memset(&fix, 0, sizeof fix);
    CHECK(nmea_parse_str("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47", &fix) == VpNmeaGga);
    CHECK(fix.valid && fix.lat_e7 == 481173000 && fix.lon_e7 == 115166667 && fix.satellites == 8U && fix.quality == 1U);
    CHECK(fix.has_time && fix.hour == 12U && fix.minute == 35U && fix.second == 19U && !fix.has_date);
    /* RMC: status A, the date (21st century), several systems (GN), Bucharest */
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GNRMC,190512.00,A,4426.12345,N,02606.54321,E,0.123,,241126,,,A"), &fix) == VpNmeaRmc);
    CHECK(fix.valid && fix.lat_e7 == 444353908 && fix.lon_e7 == 261090535 && fix.has_date && fix.year == 2026U && fix.month == 11U && fix.day == 24U);
    CHECK(fix.hour == 19U && fix.minute == 5U && fix.second == 12U && fix.satellites == 8U);   /* RMC keeps the satellites of the last GGA */
    /* RMC V and GGA quality 0: no fix (the position fields may be empty) */
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPRMC,190513.00,V,,,,,,,241126,,,N"), &fix) == VpNmeaRmc && !fix.valid);
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPGGA,190514.00,,,,,0,03,99.99,,,,,,"), &fix) == VpNmeaGga && !fix.valid && fix.satellites == 3U && fix.quality == 0U);
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPGGA,190515.00,,,,,0,,,,,,,,"), &fix) == VpNmeaGga && fix.satellites == 0U);
    /* the south and the west are negative; GLONASS, Galileo and BeiDou talkers; a DGPS fix */
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GLGGA,000000,3345.600,S,07038.400,W,2,12,0.7,520.0,M,30.0,M,,"), &fix) == VpNmeaGga);
    CHECK(fix.valid && fix.lat_e7 == -337600000 && fix.lon_e7 == -706400000 && fix.quality == 2U && fix.satellites == 12U);
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GAGGA,235959,0000.000,N,00000.000,E,1,04,1.0,0,M,0,M,,"), &fix) == VpNmeaGga && fix.lat_e7 == 0 && fix.lon_e7 == 0);
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "BDRMC,120000,A,0130.000,N,10351.000,E,,,010127,,"), &fix) == VpNmeaRmc && fix.year == 2027U && fix.lat_e7 == 15000000);
    /* the extremes: 90 N and 180 E exactly are taken, a hair past them and 60 minutes are not */
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPGGA,000000,9000.000,N,18000.000,W,1,05,1,0,M,0,M,,"), &fix) == VpNmeaGga && fix.lat_e7 == 900000000 && fix.lon_e7 == -1800000000);
    static const char* const bad_positions[] = {"GPGGA,000000,9000.001,N,00000.000,E,1,05,1,0,M,0,M,,", "GPGGA,000000,9100.000,N,00000.000,E,1,05,1,0,M,0,M,,",
                                                "GPGGA,000000,4560.000,N,00000.000,E,1,05,1,0,M,0,M,,", "GPGGA,000000,4500.000,N,18000.001,E,1,05,1,0,M,0,M,,",
                                                "GPGGA,000000,4500.000,X,00000.000,E,1,05,1,0,M,0,M,,", "GPGGA,000000,450.000,N,00000.000,E,1,05,1,0,M,0,M,,",
                                                "GPGGA,000000,4500.0a0,N,00000.000,E,1,05,1,0,M,0,M,,", "GPGGA,000000,,N,00000.000,E,1,05,1,0,M,0,M,,",
                                                "GPGGA,000000,4500.000,N,00000.000,E,,05,1,0,M,0,M,,", "GPGGA,000000,4500.000,N,00000.000,E,1,100,1,0,M,0,M,,",
                                                "GPRMC,000000,X,4500.000,N,00000.000,E,,,010127,,", "GPRMC,000000,A,4500.000,N,00000.000,E", "GPGGA,1,2,3"};
    for(size_t i = 0; i < sizeof bad_positions / sizeof bad_positions[0]; i++) {
        const VpGpsFix before = fix;
        CHECK(nmea_parse_str(nmea_make(s, sizeof s, bad_positions[i]), &fix) == VpNmeaBad && !memcmp(&before, &fix, sizeof fix));   /* never changed */
    }
    /* the minutes: up to six decimals count, a seventh is read and dropped; none at all is fine */
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPGGA,000000,4807.0381239,N,01131,E,1,05,1,0,M,0,M,,"), &fix) == VpNmeaGga && fix.lat_e7 == 481173021 && fix.lon_e7 == 115166667);
    /* the checksum: wrong, missing, cut, lowercase hex (taken), a body with a control character */
    const VpGpsFix kept = fix;
    CHECK(nmea_parse_str("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*48", &fix) == VpNmeaBad && !memcmp(&kept, &fix, sizeof fix));
    CHECK(nmea_parse_str("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,", &fix) == VpNmeaBad);
    CHECK(nmea_parse_str("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*4", &fix) == VpNmeaBad);
    CHECK(nmea_parse_str("GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47", &fix) == VpNmeaBad);
    CHECK(nmea_parse_str("$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6a", &fix) == VpNmeaRmc && fix.year == 2094U); /* lowercase hex */
    {   char ctl[64]; nmea_make(ctl, sizeof ctl, "GPGGA,1\x01,2"); CHECK(nmea_parse_str(ctl, &fix) == VpNmeaBad); }
    CHECK(nmea_parse_str("$*00", &fix) == VpNmeaBad && nmea_parse_str("", &fix) == VpNmeaBad && vp_nmea_parse("$GPGGA*47", 0U, &fix) == VpNmeaBad);
    /* other sentences and a maker's own: recognised, ignored */
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPGSV,3,1,11,03,03,111,00,04,15,270,00,06,01,010,00,13,06,292,00"), &fix) == VpNmeaOther);
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "PUBX,00,081350.00,4717.113210,N,00833.915187,E"), &fix) == VpNmeaOther);
    CHECK(nmea_parse_str(nmea_make(s, sizeof s, "GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,2.1"), &fix) == VpNmeaOther);
    /* the age of a fix, across the wrap of the tick counter */
    fix.valid = true;
    CHECK(vp_gps_fix_fresh(&fix, 1000U, 5999U, 5000U) && vp_gps_fix_fresh(&fix, 1000U, 6000U, 5000U) && !vp_gps_fix_fresh(&fix, 1000U, 6001U, 5000U));
    CHECK(vp_gps_fix_fresh(&fix, UINT32_MAX - 100U, 3000U, 5000U) && !vp_gps_fix_fresh(&fix, UINT32_MAX - 100U, 6000U, 5000U));
    fix.valid = false;
    CHECK(!vp_gps_fix_fresh(&fix, 1000U, 1000U, 5000U));
}

static void test_nmea_reader(void) {
    VpNmeaReader r;
    VpGpsFix fix;
    char s[128], text[512];
    memset(&fix, 0, sizeof fix);
    vp_nmea_reader_init(&r);
    /* byte by byte, CR LF, a sentence after another; empty lines are nothing */
    snprintf(text, sizeof text, "\r\n\n%s\r\n", nmea_make(s, sizeof s, "GPGGA,101010,4426.000,N,02606.000,E,1,07,1.1,80,M,35,M,,"));
    CHECK(nmea_feed_str(&r, text, &fix) == VpNmeaGga && fix.valid && fix.satellites == 7U);
    snprintf(text, sizeof text, "%s\n", nmea_make(s, sizeof s, "GPRMC,101011,V,,,,,,,241126,,"));
    CHECK(nmea_feed_str(&r, text, &fix) == VpNmeaRmc && !fix.valid);
    /* a sentence whose LF was lost: the next "$" starts over, the cut line is dropped */
    snprintf(text, sizeof text, "$GPGGA,10101%s\r\n", nmea_make(s, sizeof s, "GPGGA,101012,4426.000,N,02606.000,E,1,09,1.1,80,M,35,M,,"));
    CHECK(nmea_feed_str(&r, text, &fix) == VpNmeaGga && fix.valid && fix.satellites == 9U);
    /* a line longer than NMEA_LINE_MAX is skipped whole, and the reader is fine after it */
    char longline[300]; memset(longline, 'A', sizeof longline); longline[0] = '$'; longline[sizeof longline - 2] = '\n'; longline[sizeof longline - 1] = 0;
    CHECK(nmea_feed_str(&r, longline, &fix) == VpNmeaBad && fix.satellites == 9U);
    snprintf(text, sizeof text, "%s\r\n", nmea_make(s, sizeof s, "GPGGA,101013,4426.000,N,02606.000,E,1,10,1.1,80,M,35,M,,"));
    CHECK(nmea_feed_str(&r, text, &fix) == VpNmeaGga && fix.satellites == 10U);
    /* exactly NMEA_LINE_MAX bytes fit, one more does not */
    {   char body[NMEA_LINE_MAX + 8];
        memset(body, '0', sizeof body);
        memcpy(body, "GPGSV,", 6U);
        body[NMEA_LINE_MAX - 4U] = 0;                                     /* "$" + body + "*hh" = NMEA_LINE_MAX bytes */
        char line[NMEA_LINE_MAX + 16]; nmea_make(line, sizeof line, body);
        CHECK(strlen(line) == NMEA_LINE_MAX);
        strcat(line, "\n"); CHECK(nmea_feed_str(&r, line, &fix) == VpNmeaOther);
        body[NMEA_LINE_MAX - 4U] = '0'; body[NMEA_LINE_MAX - 3U] = 0;
        nmea_make(line, sizeof line, body); strcat(line, "\n"); CHECK(nmea_feed_str(&r, line, &fix) == VpNmeaBad); }
    /* 2.0: the talker of the sentence just read: $GP (GPS) and $GN (multi-GNSS) are a GPS that talks; $GL, $GA, $BD and the
       maker's own $P... are not (the row keeps "nothing heard" and the start gives up after GPS_NMEA_WAIT_MS) */
    {   static const struct { const char* body; bool gnss; } talkers[] = {
            {"GPGSV,1,1,00", true}, {"GNGSA,A,1,,,,,,,,,,,,,,,", true}, {"GLGSV,1,1,00", false}, {"GAGSV,1,1,00", false},
            {"BDGSV,1,1,00", false}, {"PUBX,00", false}, {"GQGSV,1,1,00", false}};
        for(size_t i = 0; i < sizeof talkers / sizeof talkers[0]; i++) {
            snprintf(text, sizeof text, "%s\r\n", nmea_make(s, sizeof s, talkers[i].body));
            CHECK(nmea_feed_str(&r, text, &fix) != VpNmeaNone && vp_nmea_gnss_talker(&r) == talkers[i].gnss);
        }
        VpNmeaReader fresh; vp_nmea_reader_init(&fresh); CHECK(!vp_nmea_gnss_talker(&fresh)); }
    /* noise of every kind: never a crash, a position read is always a possible one */
    for(int it = 0; it < 200000; it++) {
        const char c = (it % 5 == 0) ? (char)(rnd() & 0xFFU) : "$GPGANRMC,*0123456789.NSEWAV\r\n"[rnd() % 30U];
        (void)vp_nmea_feed(&r, c, &fix);
        CHECK(fix.lat_e7 >= -900000000 && fix.lat_e7 <= 900000000 && fix.lon_e7 >= -1800000000 && fix.lon_e7 <= 1800000000 && fix.satellites <= 99U);
        CHECK(r.length <= NMEA_LINE_MAX);
    }
}

static void test_nmea(void) {
    test_nmea_sentences();
    test_nmea_reader();
}
