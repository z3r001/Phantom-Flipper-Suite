/* How long the scan listens on a TETRA uplink. A handset sends 231 symbols (12.83 ms) in one slot of a frame of 56.67 ms. The level needs a
   while to follow (lag) after the window begins and after the burst begins, and one sample is taken per kernel tick, wherever the tick falls.
   Everything in microseconds. */
#define TDMA_FRAME_US 56667U
#define TDMA_BURST_US 12833U

/* the fewest samples of a burst in a window of `window_ms`, over every phase of the frame and every place of the tick */
static uint32_t tdma_fewest_hits(uint32_t window_ms, uint32_t lag_us) {
    uint32_t fewest = 1000U;
    for(uint32_t phase = 0U; phase < TDMA_FRAME_US; phase += 50U) {
        for(uint32_t tick = 0U; tick < 1000U; tick += 250U) {
            uint32_t hits = 0U;
            for(uint32_t t = tick; t < window_ms * 1000U; t += SAMPLE_DELAY_MS * 1000U) {
                const uint32_t in_frame = (phase + t) % TDMA_FRAME_US;
                if((in_frame < TDMA_BURST_US) && (in_frame >= lag_us) && (t >= lag_us)) hits++;
            }
            if(hits < fewest) fewest = hits;
        }
    }
    return fewest;
}

static void test_tdma(void) {
    CHECK(TETRA_SILENCE_MS * 1000U >= TDMA_FRAME_US - TDMA_BURST_US && (TETRA_SILENCE_MS - 1U) * 1000U < TDMA_FRAME_US - TDMA_BURST_US);
    /* the level follows within 1.3 to 2.1 ms (TI DN505): no phase hides the burst, with half a millisecond to spare */
    CHECK(tdma_fewest_hits(MONITOR_WINDOW_MS, 2100U) >= MIN_HITS + 1U);
    CHECK(tdma_fewest_hits(MONITOR_WINDOW_MS, 2500U) >= MIN_HITS);
    /* a window that only just outlasts the silence does miss some, so the calculation above can say no */
    CHECK(tdma_fewest_hits(TETRA_SILENCE_MS + 2U, 2100U) < MIN_HITS);
    CHECK(tdma_fewest_hits(SCAN_WINDOW_MS, 0U) == 0U);
    /* the whole frame used by the centring holds most of the burst, wherever it starts */
    CHECK(tdma_fewest_hits(TETRA_FRAME_MS, 2100U) >= 8U);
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
