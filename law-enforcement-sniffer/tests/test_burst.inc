/* Is there a handset in what the radio heard (core/vp_burst.h)? The levels come from a model of the chip, not from the app: one reading of the
   CC1101 with a 58 kHz filter and FILTER_LENGTH 1 is the mean power of 138 us (TI DN505, table 2), eight independent complex samples. So noise
   alone swings by 1.6 dB from one reading to the next, and a handset adds its power to it for 12.83 ms of every 56.667. */
#define NOISE_FLOOR (-108.0) /* dBm, the mean of the noise */

static double uniform(void) { return ((double)(rnd() & 0xFFFFFFU) + 0.5) / 16777216.0; }
static double bell(void) { return sqrt(-2.0 * log(uniform())) * cos(6.283185307179586 * uniform()); }
/* one reading, in steps of the chip, with a signal `snr_db` over the mean noise (-999: none) */
static int8_t reading(double snr_db) {
    const double a = (snr_db <= -900.0) ? 0.0 : sqrt(2.0 * pow(10.0, snr_db / 10.0));
    double power = 0.0;
    for(int k = 0; k < 8; k++) { const double i = bell() + a, q = bell(); power += (i * i) + (q * q); }
    const double steps = round((NOISE_FLOOR + (10.0 * log10(power / 16.0)) + 74.0) * 2.0);
    return (int8_t)fmax(-128.0, fmin(127.0, steps));
}
/* is the slot of a handset on the air `ms` after the start of its frame? the level follows 0.4 ms late */
static bool on_air(double ms, double phase) { return fmod(ms + 5666.7 - phase - 0.4, 170.0 / 3.0) < 12.833; }
/* what vp_radio_watch() delivers: a whole frame, or one of two looks in turns (place 0 or 1) */
static void hear_frame(int8_t* level, double start, double phase, double snr_db) {
    for(uint32_t i = 0U; i < FRAME_SAMPLES; i++) level[i] = reading(on_air(start + i, phase) ? snr_db : -999.0);
}
static void hear_turns(int8_t* level, uint32_t place, double phase, double snr_db) {
    for(uint32_t turn = 0U; turn < TURNS; turn++) for(uint32_t i = 0U; i < TURN_SAMPLES; i++) {
        const double ms = (((2U * turn) + place) * TURN_TICKS) + RSSI_SETTLE_TICKS + i;
        level[(turn * TURN_SAMPLES) + i] = reading(on_air(ms, phase) ? snr_db : -999.0);
    }
}

static void test_levels(void) {
    /* the register (datasheet 17.3: half a dB per step, -74 dBm at 0) and its rounding, against the formula */
    for(int steps = -128; steps <= 127; steps++) {
        const double dbm = (steps / 2.0) - 74.0;
        const int32_t want = (int32_t)fmax(-127.0, (dbm < 0.0) ? -floor(-dbm + 0.5) : floor(dbm + 0.5)); /* half away from zero */
        CHECK(vp_level_dbm((int8_t)steps) == want);
        for(int32_t high = -90; high <= -60; high++) { const int8_t one = (int8_t)steps; CHECK(vp_level_hits(&one, 1U, high) == (want > high ? 1U : 0U)); }
    }
    const int8_t some[5] = {-60, -20, -21, -128, -44};
    CHECK(vp_level_peak(some, 5U) == -84 && vp_level_peak(some, 1U) == -104 && vp_level_peak(some, 0U) == RSSI_MIN_DBM);
    CHECK(vp_level_hits(some, 5U, -86) == 2U && vp_level_hits(some, 0U, -127) == 0U);
    /* the margin of a faint one follows the sensitivity down to 3 dB; MANUAL has none */
    CHECK(vp_burst_margin(false, SENSITIVITY_DEFAULT) == 12 && vp_burst_margin(false, 0U) == 40 && vp_burst_margin(false, 16U) == 8 && vp_burst_margin(false, 17U) == 6);
    for(uint32_t s = 0U; s < 256U; s++) CHECK(vp_burst_margin(true, (uint8_t)s) == 0 && vp_burst_margin(false, (uint8_t)s) >= 2 * FAINT_MARGIN_MIN_DB);
    /* the loudest two in a row, round the end too */
    const int8_t ring[6] = {-40, -100, -90, -80, -100, -50};
    CHECK(vp_burst_loudness(ring, 6U) == -90 && vp_burst_loudness(ring, 5U) == -140 && vp_burst_loudness(ring, 0U) == -256);
}

static void test_same_slot(void) {
    /* whole frames of 56.667 ms, 4 ms of play; a DMR frame of 60 ms, a mains hum of 20 ms and half a frame are none of it */
    for(uint32_t frames = 0U; frames <= 400U; frames++) {
        const uint32_t exact = (uint32_t)lround(frames * 170.0 / 3.0);
        for(int32_t off = -3; off <= 3; off++) if((int32_t)exact + off >= 0) CHECK(vp_burst_same_slot(1000U, 1000U + exact + (uint32_t)off));
        for(uint32_t off = 6U; off <= 50U; off++) CHECK(!vp_burst_same_slot(1000U, 1000U + exact + off));
    }
    CHECK(vp_burst_same_slot(0xFFFFFFF0U, 0xFFFFFFF0U + 57U) && !vp_burst_same_slot(0xFFFFFFF0U, 0xFFFFFFF0U + 30U)); /* across the wrap of the tick */
}

static void test_burst(void) {
    test_levels();
    test_same_slot();
    int8_t level[FRAME_SAMPLES];
    uint32_t at = 0U;
    const int32_t high = -99; /* AUTO, sensitivity 14: the peak of a window of noise (-105) + 6 */
    const int32_t margin = vp_burst_margin(false, 14U), finest = vp_burst_margin(false, 17U);

    /* noise alone: a whole frame of it is never a handset, not even at the finest setting; at first sight about one look in fifty is suspected */
    { uint32_t suspected = 0U, wrong = 0U, wrong_fine = 0U;
      for(uint32_t i = 0U; i < 40000U; i++) {
          hear_turns(level, i % 2U, 0.0, -999.0);
          const VpBurst sight = vp_burst_in_turns(level, high, margin);
          if(sight == VpBurstFaint) suspected++;
          CHECK(sight != VpBurstClear && vp_burst_in_turns(level, high, 0) == VpBurstNone);
          hear_frame(level, 0.0, 0.0, -999.0);
          if(vp_burst_in_frame(level, high, margin, &at) != VpBurstNone) wrong++;
          if(vp_burst_in_frame(level, high, finest, &at) != VpBurstNone) wrong_fine++;
      }
      CHECK(suspected > 200U && suspected < 1600U); /* 0.5 .. 4 % */
      CHECK(wrong == 0U && wrong_fine <= 1U); }

    /* a handset at 6.5 dB over the noise, 9 dB under what version 2.4 needed: seen in any phase of its frame, 95 times in 100, by both looks; its
       place in the frame is right to 3 ms */
    { uint32_t sighted = 0U, judged = 0U, n = 0U;
      for(double phase = 0.0; phase < 56.6; phase += 0.7) for(uint32_t place = 0U; place < 2U; place++) for(int k = 0; k < 12; k++, n++) {
          hear_turns(level, place, phase, 6.5);
          if(vp_burst_in_turns(level, high, margin) != VpBurstNone) sighted++;
          hear_frame(level, 0.0, phase, 6.5);
          if(vp_burst_in_frame(level, high, margin, &at) == VpBurstNone) continue;
          judged++;
          const double run = fmod(at - phase - 0.4 + 170.0, 170.0 / 3.0); /* where the run began inside its burst */
          CHECK(at < FRAME_SAMPLES && (run <= 5.5 || run >= 53.6));
      }
      CHECK(sighted * 100U >= n * 95U && judged * 100U >= n * 90U); }
    /* at the finest setting one that is only 2 dB over the noise: most of the frames */
    { uint32_t judged = 0U, n = 0U;
      for(double phase = 0.0; phase < 56.6; phase += 0.7) for(int k = 0; k < 12; k++, n++) { hear_frame(level, 0.0, phase, 2.0); if(vp_burst_in_frame(level, high, finest, &at) == VpBurstFaint) judged++; }
      CHECK(judged * 100U >= n * 75U); }
    /* a strong one: over the threshold in every phase, at first sight and in the frame; a turn never misses it */
    for(double phase = 0.0; phase < 56.6; phase += 0.1) for(uint32_t place = 0U; place < 2U; place++) {
        hear_turns(level, place, phase, 30.0);
        CHECK(vp_burst_in_turns(level, high, 0) == VpBurstClear && vp_level_hits(level, TURNS * TURN_SAMPLES, high) >= MIN_HITS);
        CHECK(vp_burst_loudness(level, TURNS * TURN_SAMPLES) >= 4.0 * (NOISE_FLOOR + 74.0 + 28.0)); /* two of its levels in a row, always */
        hear_frame(level, 0.0, phase, 30.0);
        CHECK(vp_burst_in_frame(level, high, 0, &at) == VpBurstClear && at < FRAME_SAMPLES);
    }

    /* a carrier that is always on has no silence: under the threshold it is nothing, over it it is steady, whatever its level */
    for(double snr = 0.0; snr <= 40.0; snr += 4.0) for(int k = 0; k < 40; k++) {
        for(uint32_t i = 0U; i < FRAME_SAMPLES; i++) level[i] = reading(snr);
        const VpBurst verdict = vp_burst_in_frame(level, high, margin, &at);
        CHECK(verdict != VpBurstFaint && (snr < 13.0 || verdict == VpBurstClear) && (snr > 5.0 || verdict == VpBurstNone) && at == BURST_STEADY);
        for(uint32_t i = 0U; i < TURNS * TURN_SAMPLES; i++) level[i] = reading(snr);
        if(snr > 12.0) CHECK(vp_burst_in_turns(level, high, margin) == VpBurstClear);
    }
    /* noise that rises everywhere at once (an engine starts, a lamp is switched on) stands out from nothing */
    { uint32_t wrong = 0U;
      for(int k = 0; k < 4000; k++) { const int8_t up = (int8_t)(rnd() % 13U); for(uint32_t i = 0U; i < FRAME_SAMPLES; i++) level[i] = (int8_t)(reading(-999.0) + up); if(vp_burst_in_frame(level, -90, finest, &at) != VpBurstNone) wrong++; }
      CHECK(wrong <= 1U); }
    /* clicks: one to six milliseconds, 40 dB over the noise, up to four in a frame (70 a second): loud, but none of them lasts */
    { uint32_t wrong = 0U;
      for(int k = 0; k < 20000; k++) {
          hear_frame(level, 0.0, 0.0, -999.0);
          const uint32_t clicks = 1U + (rnd() % 4U), shift = rnd() % FRAME_SAMPLES;
          for(uint32_t c = 0U; c < clicks; c++) {
              const uint32_t begin = shift + (c * 14U), length = 1U + (rnd() % 6U);
              for(uint32_t i = 0U; i < length; i++) level[(begin + i) % FRAME_SAMPLES] = reading(40.0);
          }
          if(vp_burst_in_frame(level, high, margin, &at) != VpBurstNone) wrong++;
      }
      CHECK(wrong == 0U); }

    /* the edges of the rules, one level at a time */
    memset(level, -70, sizeof level); /* a dead quiet -109 dBm */
    CHECK(vp_burst_in_frame(level, high, margin, &at) == VpBurstNone && at == BURST_STEADY && vp_burst_in_turns(level, high, margin) == VpBurstNone);
    for(uint32_t n = 0U; n <= 12U; n++) { /* n levels of -89 dBm in a row, 20 dB out of the silence, wherever they lie, round the end too */
        for(uint32_t begin = 0U; begin < FRAME_SAMPLES; begin++) {
            memset(level, -70, sizeof level);
            for(uint32_t i = 0U; i < n; i++) level[(begin + i) % FRAME_SAMPLES] = -30;
            CHECK((vp_burst_in_frame(level, high, margin, &at) == VpBurstClear) == (n >= BURST_SOLID));
            CHECK((vp_burst_in_frame(level, -80, margin, &at) == VpBurstFaint) == (n >= 8U)); /* under the threshold: eight, their loudness buys nothing */
            CHECK(vp_burst_in_frame(level, -80, 0, &at) == VpBurstNone); /* MANUAL: nothing under it counts */
        }
    }
    for(int32_t over = 0; over <= 20; over++) { /* a clean burst of 12 levels, `over` steps out of its silence: faint from the margin on */
        memset(level, -70, sizeof level);
        for(uint32_t i = 20U; i < 32U; i++) level[i] = (int8_t)(-70 + over);
        CHECK((vp_burst_in_frame(level, -80, 12, &at) == VpBurstFaint) == (over >= 12) && (vp_burst_in_frame(level, -80, 6, &at) == VpBurstFaint) == (over >= 6));
        if(over >= 6) CHECK(at >= 20U && at <= 22U);
    }
    memset(level, -70, sizeof level); /* first sight: one level over the threshold is a spike, two are something */
    level[7] = 0;
    CHECK(vp_burst_in_turns(level, high, 0) == VpBurstNone && vp_burst_in_turns(level, high, margin) == VpBurstFaint);
    level[12] = 0;
    CHECK(vp_burst_in_turns(level, high, 0) == VpBurstClear);
    memset(level, -70, sizeof level); /* a burst cut by the end of the turns: three levels here, three there */
    for(uint32_t i = 0U; i < 3U; i++) { level[i] = -64; level[(TURNS * TURN_SAMPLES) - 1U - i] = -64; }
    CHECK(vp_burst_in_turns(level, high, margin) == VpBurstFaint);
    memset(level, INT8_MIN, sizeof level); /* a module that died in the middle: the lowest step, everywhere */
    CHECK(vp_burst_in_frame(level, -90, finest, &at) == VpBurstNone && vp_burst_in_turns(level, -90, finest) == VpBurstNone && vp_level_peak(level, FRAME_SAMPLES) == RSSI_MIN_DBM);
}
