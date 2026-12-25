/* The last transmissions of the session (core/vp_history.h): what LEFT / RIGHT of the radar walk. */
static VpDateTime clock_of(uint32_t n) { return (VpDateTime){.year = 2026U, .month = 12U, .day = 25U, .hour = (uint8_t)((n / 3600U) % 24U), .minute = (uint8_t)((n / 60U) % 60U), .second = (uint8_t)(n % 60U)}; }

static void test_history(void) {
    VpHistory h; memset(&h, 0, sizeof h);
    VpDateTime when = clock_of(7384U); /* 02:03:04 */
    CHECK(vp_history_count(&h) == 0U && vp_history_at(&h, 0U) == NULL && vp_history_at(&h, 1U) == NULL);
    vp_history_follow(&h, VpHitTetraUl, 1U, -10); vp_history_end(&h, VpHitTetraUl, 5U); /* none is on: nothing */
    /* a base station of a calibration and a hit without a band are no transmissions */
    vp_history_add(&h, VpHitTetraDl, 391012500UL, -70, &when); vp_history_add(&h, VpHitNone, 1U, -70, &when); vp_history_add(&h, VpHitBandCount, 1U, -70, &when);
    CHECK(vp_history_count(&h) == 0U);
    /* a transmission from its alert to its end: the channel is found out after the alert, the peak only rises */
    vp_history_add(&h, VpHitTetraUl, 381450000UL, -80, &when);
    const VpHit* hit = vp_history_at(&h, 1U);
    CHECK(vp_history_count(&h) == 1U && hit != NULL && hit->on_air && hit->freq_hz == 381450000UL && hit->rssi_dbm == -80 && hit->band == VpHitTetraUl && hit->hour == 2U && hit->minute == 3U && hit->second == 4U);
    vp_history_follow(&h, VpHitTetraUl, 381437500UL, -84);
    CHECK(hit->freq_hz == 381437500UL && hit->rssi_dbm == -80);
    vp_history_follow(&h, VpHitTetraUl, 381437500UL, -61);
    vp_history_follow(&h, VpHitPmr, 446006250UL, -20); /* another band: not this one */
    CHECK(hit->rssi_dbm == -61 && hit->freq_hz == 381437500UL);
    /* a walkie-talkie in between: each band follows its own */
    when = clock_of(7390U);
    vp_history_add(&h, VpHitPmr, 446025000UL, -50, &when);
    vp_history_end(&h, VpHitTetraUl, 4200U);
    CHECK(vp_history_at(&h, 2U) == hit && !hit->on_air && hit->lasted_ms == 4200U && vp_history_at(&h, 1U)->on_air && vp_history_at(&h, 1U)->band == VpHitPmr);
    vp_history_follow(&h, VpHitTetraUl, 1U, -1); vp_history_end(&h, VpHitTetraUl, 9U); /* it is over: nothing moves any more */
    CHECK(hit->freq_hz == 381437500UL && hit->lasted_ms == 4200U && hit->rssi_dbm == -61);
    /* the peak is kept inside the range of the chip */
    vp_history_add(&h, VpHitTetraUl, 380012500UL, -5000, &when); CHECK(vp_history_at(&h, 1U)->rssi_dbm == RSSI_MIN_DBM);
    vp_history_follow(&h, VpHitTetraUl, 380012500UL, 5000); CHECK(vp_history_at(&h, 1U)->rssi_dbm == RSSI_MAX_DBM);

    /* the ring: the last HISTORY_MAX, newest first, whatever came before */
    memset(&h, 0, sizeof h);
    for(uint32_t n = 1U; n <= 100U; n++) {
        when = clock_of(n);
        vp_history_add(&h, (n % 3U == 0U) ? VpHitPmr : VpHitTetraUl, 380000000UL + n, -90, &when);
        const uint32_t kept = (n < HISTORY_MAX) ? n : HISTORY_MAX;
        CHECK(vp_history_count(&h) == kept && vp_history_at(&h, 0U) == NULL && vp_history_at(&h, kept + 1U) == NULL && vp_history_at(&h, 0xFFFFFFFFU) == NULL);
        for(uint32_t back = 1U; back <= kept; back++) CHECK(vp_history_at(&h, back)->freq_hz == 380000000UL + (n + 1U - back) && vp_history_at(&h, back)->second == (n + 1U - back) % 60U);
    }

    /* LEFT and RIGHT: 0 is the live radar */
    CHECK(vp_history_step(0U, 0U, true) == 1U && vp_history_step(0U, 0U, false) == 1U); /* none yet: the page opens and says so */
    CHECK(vp_history_step(1U, 0U, true) == 1U && vp_history_step(1U, 0U, false) == 0U);
    CHECK(vp_history_step(0U, 5U, true) == 1U && vp_history_step(0U, 5U, false) == 1U);
    uint32_t at = 0U;
    for(uint32_t i = 1U; i <= 9U; i++) { at = vp_history_step(at, 5U, true); CHECK(at == ((i < 5U) ? i : 5U)); } /* the oldest is the end */
    for(uint32_t i = 1U; i <= 5U; i++) { at = vp_history_step(at, 5U, false); CHECK(at == 5U - i); } /* past the newest: the live radar */
    CHECK(vp_history_step(9U, 3U, true) == 9U && vp_history_step(9U, 3U, false) == 8U);
}
