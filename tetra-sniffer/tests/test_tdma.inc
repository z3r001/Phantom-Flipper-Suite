/* Two looks take turns for one frame (core/vp_config.h). A handset sends 231 symbols (12.83 ms) in one slot of a frame of 56.67 ms. The level
   needs a while to follow the start of a burst, and nobody knows where in the frame the turns begin. Everything in microseconds. */
#define TDMA_FRAME_US 56667U
#define TDMA_BURST_US 12833U

/* the fewest levels of a burst that look `place` gets in its turns, over every phase of the frame; `late`: ticks the turns lose to another thread */
static uint32_t turns_fewest_hits(uint32_t place, uint32_t lag_us, uint32_t late) {
    uint32_t fewest = 1000U;
    for(uint32_t phase = 0U; phase < TDMA_FRAME_US; phase += 50U) {
        uint32_t hits = 0U;
        for(uint32_t turn = 0U; turn < TURNS; turn++) for(uint32_t i = 0U; i < TURN_SAMPLES; i++) {
            const uint32_t tick = (((2U * turn) + place) * TURN_TICKS) + RSSI_SETTLE_TICKS + i + ((turn >= 2U) ? late : 0U);
            const uint32_t in_frame = (phase + (tick * 1000U)) % TDMA_FRAME_US;
            if((in_frame < TDMA_BURST_US) && (in_frame >= lag_us)) hits++;
        }
        if(hits < fewest) fewest = hits;
    }
    return fewest;
}

static void test_tdma(void) {
    CHECK(TETRA_BURST_US == TDMA_BURST_US && TETRA_FRAME_MS * 1000U >= TDMA_FRAME_US && (TETRA_FRAME_MS - 1U) * 1000U < TDMA_FRAME_US);
    CHECK(TURN_TICKS == 7U && TURN_GAP_MS == 10U && 2U * TURNS * TURN_TICKS == 56U);
    for(uint32_t place = 0U; place < 2U; place++) {
        /* no phase hides the burst from either of the two looks, with the lag of a weak signal (0.4 ms) and even with the worst one (1.4 ms: four
           changes of the gain, TI DN505; the level is on its way up by then), nor with a millisecond lost to another thread */
        CHECK(turns_fewest_hits(place, 0U, 0U) == MIN_HITS + 1U && turns_fewest_hits(place, 400U, 0U) == MIN_HITS);
        CHECK(turns_fewest_hits(place, 1400U, 0U) == 1U && turns_fewest_hits(place, 400U, 1U) >= MIN_HITS);
        /* a handful of ticks lost in one place do open a gap, so the calculation above can say no */
        CHECK(turns_fewest_hits(place, 400U, 4U) < MIN_HITS && turns_fewest_hits(place, 400U, 6U) == 0U);
    }
    /* a run of BURST_RUN levels fits into what is left of a burst, wherever the tick falls */
    for(uint32_t tick = 0U; tick < 1000U; tick += 50U) {
        uint32_t whole = 0U;
        for(uint32_t t = tick; t < TDMA_BURST_US; t += 1000U) if(t >= 1400U) whole++;
        CHECK(whole >= BURST_RUN);
    }
}

/* The full calibration looks at each uplink for a quarter of a window and takes four neighbours together. */
static void test_peaks_group(void) {
    int8_t p[10] = {-101, -99, -103, -100, VP_PEAK_UNTUNED, -98, VP_PEAK_UNTUNED, -97, VP_PEAK_UNTUNED, VP_PEAK_UNTUNED};
    CHECK(vp_peaks_group(p, 10U, 4U) == 3U && p[0] == -99 && p[1] == -97 && p[2] == VP_PEAK_UNTUNED);
    int8_t q[3] = {-90, -80, -70};
    CHECK(vp_peaks_group(q, 3U, 1U) == 3U && q[0] == -90 && q[2] == -70 && vp_peaks_group(q, 3U, 0U) == 3U && vp_peaks_group(q, 0U, 4U) == 0U);
    CHECK(vp_peaks_group(q, 3U, 200U) == 1U && q[0] == -70);
    for(uint32_t n = 0U; n <= CHANNEL_COUNT; n++) { /* any length: as many groups as it takes, never past the end */
        int8_t v[CHANNEL_COUNT + 1U]; memset(v, -100, sizeof v); v[n] = 55;
        CHECK(vp_peaks_group(v, n, CAL_FULL_UL_GROUP) == (n + CAL_FULL_UL_GROUP - 1U) / CAL_FULL_UL_GROUP && v[n] == 55);
    }
    /* a station and its two shadows (the filter hears 25 kHz to either side, 2 dB weaker): one own channel; two stations of the same level side by
       side are both; the ends of the band; a channel that was not measured is nobody's shadow */
    { const int8_t station[9] = {-101, -72, -70, -73, -100, -88, -88, -101, -60};
      const bool own[9] = {false, false, true, false, false, true, true, false, true};
      for(uint32_t i = 0U; i < 9U; i++) CHECK(vp_peak_is_own(station, 9U, i) == own[i]);
      const int8_t first[3] = {-60, -62, VP_PEAK_UNTUNED};
      CHECK(vp_peak_is_own(first, 3U, 0U) && !vp_peak_is_own(first, 3U, 1U) && !vp_peak_is_own(first, 3U, 2U) && vp_peak_is_own(first, 1U, 0U)); }
    /* the floor means the same as in the scan: the same noise, measured both ways, within 1 dB; quarter windows on their own read too low */
    uint32_t seed = 20261224U;
    for(int run = 0; run < 40; run++) {
        int8_t whole[CHANNEL_COUNT], quarter[CHANNEL_COUNT];
        for(uint32_t c = 0U; c < CHANNEL_COUNT; c++) {
            int32_t best_whole = RSSI_MIN_DBM, best_quarter = RSSI_MIN_DBM;
            for(uint32_t s = 0U; s < MONITOR_WINDOW_MS; s++) { /* a sum of dice: close to a bell curve around -106 dBm, 1.7 dB wide */
                int32_t a = -106 * 6, b = -106 * 6;
                for(int d = 0; d < 6; d++) {
                    seed = seed * 1664525U + 1013904223U; a += (int32_t)((seed >> 16) % 15U) - 7;
                    seed = seed * 1664525U + 1013904223U; b += (int32_t)((seed >> 16) % 15U) - 7;
                }
                if(a / 6 > best_whole) best_whole = a / 6;
                if((s < MONITOR_WINDOW_MS / CAL_FULL_UL_GROUP) && (b / 6 > best_quarter)) best_quarter = b / 6;
            }
            whole[c] = (int8_t)best_whole; quarter[c] = (int8_t)best_quarter;
        }
        const int32_t alone = vp_noise_floor_from_peaks(quarter, CHANNEL_COUNT);
        const int32_t scan = vp_noise_floor_from_peaks(whole, CHANNEL_COUNT);
        const int32_t full = vp_noise_floor_from_peaks(quarter, vp_peaks_group(quarter, CHANNEL_COUNT, CAL_FULL_UL_GROUP));
        CHECK(full - scan <= 1 && scan - full <= 1 && alone < full);
    }
}
