/* ---- core/vp_detect.c: the channel's own resting level ----
 * The numbers of the first block are the ones the owner's Flipper measured on 2026-11-12 (report VinePolitia_2026-11-12_124410.md):
 * band floor about -105 dBm, AUTO threshold about -97 dBm, and a hump that is always there: 381.4375 MHz at -89 .. -87 dBm,
 * 381.6125 MHz at -100 .. -92 dBm. With the band threshold alone both alerted (9 and 7 "confirmed events" in 98 s). */
static unsigned baseline_run(DetectState* st, const int8_t* peaks, size_t count, int32_t band_high, uint32_t step_ticks, uint32_t* now) {
    unsigned alerts = 0U;
    for(size_t i = 0; i < count; i++) {
        const int32_t high = vp_channel_threshold_dbm(st, ThresholdAuto, band_high, BASELINE_MARGIN_DB);
        const int32_t low = vp_threshold_low_dbm(high);
        const bool above = vp_window_above(peaks[i], MIN_HITS, high);
        vp_baseline_update(st, peaks[i], band_high, BASELINE_MARGIN_DB, *now, 20000U);
        if(vp_detect_update(st, above, peaks[i] < low, DETECT_CONFIRM, *now, 5000U) == DetectAlert) alerts++;
        *now += step_ticks;
    }
    return alerts;
}

static void test_baseline(void) {
    const int32_t band_high = -97;
    uint32_t now = 1000U;
    DetectState st;

    /* the centre of the hump: steady, 8 dB over the band threshold, from the first window on -> never an alert */
    {
        static const int8_t hump[] = {-89, -88, -88, -87, -89, -88, -88, -89, -87, -88, -88, -89, -88, -87, -88, -89, -88, -88, -87, -88, -89};
        memset(&st, 0, sizeof st);
        CHECK(baseline_run(&st, hump, sizeof hump, band_high, 4500U, &now) == 0U);
        CHECK(st.baseline_set && st.baseline_dbm >= -90 && st.baseline_dbm <= -87);
        /* ... and a handset that comes up on that same channel, 15 dB over the hump, IS an alert */
        static const int8_t burst[] = {-72, -71, -72, -73};
        CHECK(baseline_run(&st, burst, sizeof burst, band_high, 100U, &now) == 1U);
    }
    /* the edge of the hump: it swings between -100 and -92 around the band threshold -> no alert either */
    {
        static const int8_t edge[] = {-98, -96, -100, -94, -97, -92, -99, -95, -93, -98, -96, -94, -100, -97, -92, -95, -96, -99, -93, -96, -94};
        memset(&st, 0, sizeof st);
        CHECK(baseline_run(&st, edge, sizeof edge, band_high, 4500U, &now) == 0U);
    }
    /* a quiet channel: the band threshold decides exactly as before (the resting level is below it) */
    {
        static const int8_t quiet[] = {-106, -105, -107, -106, -104, -106};
        memset(&st, 0, sizeof st);
        CHECK(baseline_run(&st, quiet, sizeof quiet, band_high, 4500U, &now) == 0U);
        CHECK(vp_channel_threshold_dbm(&st, ThresholdAuto, band_high, BASELINE_MARGIN_DB) == band_high);
        static const int8_t weak[] = {-95, -94, -95}; /* 2 dB over the band threshold: an alert */
        CHECK(baseline_run(&st, weak, sizeof weak, band_high, 100U, &now) == 1U);
    }
    /* a carrier that appears later and never changes: it alerts, and after the adoption time it is background */
    {
        memset(&st, 0, sizeof st);
        static const int8_t quiet[] = {-106, -106, -105};
        (void)baseline_run(&st, quiet, sizeof quiet, band_high, 4500U, &now);
        int8_t spur[12];
        memset(spur, -85, sizeof spur);
        const unsigned alerts = baseline_run(&st, spur, sizeof spur, band_high, 4500U, &now); /* 54 s */
        CHECK(alerts >= 1U && alerts <= 5U);
        CHECK(st.baseline_dbm == -85 && !st.active); /* adopted, and the latch was released */
        CHECK(baseline_run(&st, spur, sizeof spur, band_high, 4500U, &now) == 0U);
        /* a handset that is not steady (it moves by more than the band between windows) is NOT adopted in the same time */
        memset(&st, 0, sizeof st);
        (void)baseline_run(&st, quiet, sizeof quiet, band_high, 4500U, &now);
        static const int8_t moving[] = {-85, -79, -86, -78, -84, -90, -80, -86, -79, -85, -78, -84};
        CHECK(baseline_run(&st, moving, sizeof moving, band_high, 4500U, &now) >= 5U);
        CHECK(st.baseline_dbm < -100);
    }
    /* a strong signal is never background: steady at -60 dBm for minutes, the level stops at BASELINE_MAX_DBM and it keeps alerting */
    {
        memset(&st, 0, sizeof st);
        int8_t strong[40];
        memset(strong, -60, sizeof strong);
        const unsigned alerts = baseline_run(&st, strong, sizeof strong, band_high, 4500U, &now); /* 3 minutes */
        CHECK(st.baseline_dbm == BASELINE_MAX_DBM);
        CHECK(alerts >= 15U);
        CHECK(vp_signal_is_extreme(-60) && vp_channel_threshold_dbm(&st, ThresholdAuto, band_high, BASELINE_MARGIN_DB) < RSSI_EXTREME_THRESHOLD_DBM);
    }
    /* MANUAL threshold and a channel without a level: the band threshold itself */
    {
        memset(&st, 0, sizeof st);
        CHECK(vp_channel_threshold_dbm(&st, ThresholdAuto, -90, BASELINE_MARGIN_DB) == -90);
        vp_baseline_update(&st, -80, -90, BASELINE_MARGIN_DB, now, 20000U);
        CHECK(vp_channel_threshold_dbm(&st, ThresholdAuto, -90, BASELINE_MARGIN_DB) == -80 + BASELINE_MARGIN_DB);
        /* far over the band threshold at first sight: not taken as background, the band threshold judges it */
        memset(&st, 0, sizeof st);
        vp_baseline_update(&st, -72, -97, BASELINE_MARGIN_DB, now, 20000U);
        CHECK(vp_channel_threshold_dbm(&st, ThresholdAuto, -97, BASELINE_MARGIN_DB) == -97);
        CHECK(vp_channel_threshold_dbm(&st, ThresholdManual, -90, BASELINE_MARGIN_DB) == -90);
    }
    /* sensitivity 15 to 17 asks for less than the usual margin: it gets it over the resting level too (until 2.4 those three changed nothing) */
    {
        CHECK(vp_baseline_margin_db(0U) == 6 && vp_baseline_margin_db(14U) == 6 && vp_baseline_margin_db(15U) == 5 && vp_baseline_margin_db(16U) == 4 && vp_baseline_margin_db(17U) == 4);
        for(uint32_t s = 0U; s < 256U; s++) CHECK(vp_baseline_margin_db((uint8_t)s) >= BASELINE_MARGIN_MIN_DB && vp_baseline_margin_db((uint8_t)s) <= BASELINE_MARGIN_DB);
        for(uint32_t s = 13U; s <= 17U; s++) { /* a walkie-talkie that stands 5 dB over the resting level, for as long as it talks */
            const int32_t margin = vp_baseline_margin_db((uint8_t)s), band = vp_threshold_high_dbm(ThresholdAuto, -105, (uint8_t)s, 0);
            memset(&st, 0, sizeof st);
            for(int i = 0; i < 9; i++) vp_baseline_update(&st, -105, band, margin, now, 20000U);
            unsigned above = 0U;
            for(int i = 0; i < 9; i++) { if(-100 > vp_channel_threshold_dbm(&st, ThresholdAuto, band, margin)) above++; vp_baseline_update(&st, -100, band, margin, now, 20000U); }
            CHECK(above == ((s >= 16U) ? 9U : 0U));
        }
    }
    /* the level never leaves the valid range and the tick wrap does not adopt early */
    {
        memset(&st, 0, sizeof st);
        uint32_t t = 0xFFFFF000U;
        for(unsigned i = 0; i < 5000U; i++) {
            vp_baseline_update(&st, (int32_t)(rnd() % 400U) - 250, (int32_t)(rnd() % 200U) - 150, 4 + (int32_t)(rnd() % 3U), t, 20000U);
            t += (uint32_t)(rnd() % 3000U);
            CHECK(st.baseline_dbm >= RSSI_MIN_DBM && st.baseline_dbm <= BASELINE_MAX_DBM);
        }
    }
}
