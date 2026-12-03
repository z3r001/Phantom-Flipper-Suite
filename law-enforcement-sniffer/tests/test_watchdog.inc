/* ---- core/vp_watchdog.c: the continuous carrier watchdog (1.2) ----
 * A carrier that is always there (a stuck relay, a local interferer, a beacon) is muted when its run of sightings lasts longer than
 * WATCHDOG_MUTE_AFTER_MS (12 s); a window that finds it absent for WATCHDOG_CONTINUITY_MS (1.5 s) ends the run; a muted carrier that
 * is not seen above the threshold for longer than WATCHDOG_RELEASE_MS (3 s) is released. On the host a tick is a millisecond. */
#define WD_F1     381012500UL
#define WD_F2     382512500UL
#define WD_OTHER  383012500UL /* the channels the scan visits between two windows of the channel under test */
#define WD_BASE   400000000UL /* the table-filling tests: WD_BASE + i * 25 kHz */
#define WD_NEW    500000000UL

static const FreqWatchdogSpans wd_spans = {
    .continuity_ticks = WATCHDOG_CONTINUITY_MS,
    .mute_after_ticks = WATCHDOG_MUTE_AFTER_MS,
    .release_ticks = WATCHDOG_RELEASE_MS,
};

static WatchdogVerdict wd_visit(FreqWatchdog* w, uint32_t freq, bool above, uint32_t now) {
    return vp_watchdog_visit(w, freq, above, now, &wd_spans);
}

static const FreqWatchdogEntry* wd_entry(const FreqWatchdog* w, uint32_t freq) {
    for(size_t i = 0; i < WATCHDOG_ENTRIES; i++) {
        if(w->entry[i].frequency == freq) return &w->entry[i];
    }
    return NULL;
}

static unsigned wd_entry_count(const FreqWatchdog* w) {
    unsigned n = 0U;
    for(size_t i = 0; i < WATCHDOG_ENTRIES; i++) n += (w->entry[i].frequency != 0U) ? 1U : 0U;
    return n;
}

/* the channel under test is visited on every tick of the list from `from` to `to` (inclusive), one visit every `step` ticks; the verdict of the last */
static WatchdogVerdict wd_hold(FreqWatchdog* w, uint32_t freq, bool above, uint32_t from, uint32_t to, uint32_t step) {
    WatchdogVerdict v = {.muted = false, .event = WatchdogEventNone};
    for(uint32_t t = from; (uint32_t)(t - from) <= (uint32_t)(to - from); t += step) v = wd_visit(w, freq, above, t);
    return v;
}

/* the scan visits other channels (below the threshold) from `from` to `to`, every 200 ticks: the time between two windows of a channel */
static void wd_fill(FreqWatchdog* w, uint32_t from, uint32_t to) {
    for(uint32_t t = from; (uint32_t)(t - from) <= (uint32_t)(to - from); t += 200U) wd_visit(w, WD_OTHER, false, t);
}

/* a long rotation: the scan comes back to the channel only every `period` ticks, from `from` to `to`, with the other channels in between */
static WatchdogVerdict wd_rotation(FreqWatchdog* w, uint32_t freq, bool above, uint32_t from, uint32_t to, uint32_t period) {
    WatchdogVerdict v = wd_visit(w, freq, above, from);
    for(uint32_t t = from + period; t <= to; t += period) {
        wd_fill(w, t - period + 200U, t - 1U);
        v = wd_visit(w, freq, above, t);
    }
    return v;
}

/* the same `count` carriers (WD_BASE + i * 25 kHz) seen on every round, one round every `step` ticks, `i` ms apart, from `from` to `to` */
static void wd_hold_many(FreqWatchdog* w, uint32_t count, uint32_t from, uint32_t to, uint32_t step) {
    for(uint32_t t = from; t <= to; t += step) {
        for(uint32_t i = 0U; i < count; i++) wd_visit(w, WD_BASE + i * 25000UL, true, t + i);
    }
}

/* the reference model: the same rules as the specification states them, with 64-bit times and one record per frequency index */
typedef struct {
    bool known[8];
    bool muted[8];
    int64_t first[8];
    int64_t last[8];
    int64_t last_visit;
} WdModel;

static WatchdogVerdict wd_model_visit(WdModel* m, unsigned f, bool above, int64_t t) {
    WatchdogVerdict v = {.muted = false, .event = WatchdogEventNone};
    if((t - m->last_visit) > (int64_t)WATCHDOG_RELEASE_MS) memset(m->known, 0, sizeof m->known);
    m->last_visit = t;
    if(!above) {
        if(!m->known[f]) return v;
        const int64_t absent = t - m->last[f];
        if(!m->muted[f]) {
            if(absent >= (int64_t)WATCHDOG_CONTINUITY_MS) m->known[f] = false;
        } else if(absent > (int64_t)WATCHDOG_RELEASE_MS) {
            m->known[f] = false;
            v.event = WatchdogEventReleased;
        } else {
            v.muted = true;
        }
        return v;
    }
    if(!m->known[f]) {
        m->known[f] = true;
        m->muted[f] = false;
        m->first[f] = t;
        m->last[f] = t;
        return v;
    }
    m->last[f] = t;
    if(!m->muted[f] && (t - m->first[f]) > (int64_t)WATCHDOG_MUTE_AFTER_MS) {
        m->muted[f] = true;
        v.event = WatchdogEventMuted;
    }
    v.muted = m->muted[f];
    return v;
}

/* the model and the module, fed with the same random visits (carriers that come and go, stops of the scan), and the tick counter
 * starting at `base` (a value near 2^32 makes the run cross the wrap of the counter) */
static void test_watchdog_model(uint32_t base, unsigned* muted_events, unsigned* released_events) {
    static const unsigned above_percent[8] = {97U, 90U, 80U, 60U, 95U, 99U, 50U, 85U};
    FreqWatchdog w;
    WdModel m;
    memset(&w, 0, sizeof w);
    memset(&m, 0, sizeof m);
    int64_t t = 0;
    for(unsigned step = 0U; step < 40000U; step++) {
        t += 20 + (int64_t)(rnd() % 700U);
        if((rnd() % 400U) == 0U) t += 3001 + (int64_t)(rnd() % 4000U); /* the scan stops for a while */
        const unsigned f = rnd() % 8U;
        const bool above = (rnd() % 100U) < above_percent[f];
        const WatchdogVerdict want = wd_model_visit(&m, f, above, t);
        const WatchdogVerdict got = wd_visit(&w, 1000000U + f, above, (uint32_t)((int64_t)base + t));
        CHECK(got.muted == want.muted && got.event == want.event);
        if(got.event == WatchdogEventMuted) (*muted_events)++;
        if(got.event == WatchdogEventReleased) (*released_events)++;
        CHECK(wd_entry_count(&w) <= 8U);
    }
}

/* what worker_visit_channel does with the verdict: a muted window is no detection (above = false), and it does not reach the report */
typedef struct {
    DetectState state;
    FreqWatchdog dog;
    unsigned alerts;
    unsigned reported; /* the windows that reach the report and the radar's events */
    unsigned muted_windows;
} WdChannel;

static void wd_channel_window(WdChannel* c, bool carrier, uint32_t now) {
    const int32_t high = -90;
    const int32_t peak = carrier ? -60 : -110;
    const bool above_raw = vp_window_above(peak, carrier ? MIN_HITS : 0U, high);
    const WatchdogVerdict v = wd_visit(&c->dog, WD_F1, above_raw, now);
    const bool above = above_raw && !v.muted;
    if(vp_detect_update(&c->state, above, peak < vp_threshold_low_dbm(high), DETECT_CONFIRM, now, 5000U) == DetectAlert) c->alerts++;
    if(v.muted) {
        c->muted_windows++;
    } else {
        c->reported++;
    }
}

static void test_watchdog(void) {
    FreqWatchdog w;
    WatchdogVerdict v;
    const FreqWatchdogEntry* e;

    /* the table is a fixed one and starts free; no entry for a frequency that was never seen above the threshold */
    memset(&w, 0, sizeof w);
    CHECK(sizeof(w.entry) / sizeof(w.entry[0]) == WATCHDOG_ENTRIES && WATCHDOG_ENTRIES == 32U);
    v = wd_visit(&w, WD_F1, false, 100000U);
    CHECK(!v.muted && v.event == WatchdogEventNone && wd_entry_count(&w) == 0U);
    v = wd_visit(&w, 0U, true, 100100U); /* frequency 0 is the free entry: ignored */
    CHECK(!v.muted && v.event == WatchdogEventNone && wd_entry_count(&w) == 0U);

    /* the first sighting adds the entry: first = last = now, not muted */
    v = wd_visit(&w, WD_F1, true, 100200U);
    e = wd_entry(&w, WD_F1);
    CHECK(!v.muted && v.event == WatchdogEventNone && e != NULL && e->first_seen_tick == 100200U && e->last_seen_tick == 100200U && !e->is_muted);

    /* a carrier seen on every visit: not muted at exactly 12000 ms (the rule is "longer than"), muted at the first visit after it */
    memset(&w, 0, sizeof w);
    v = wd_hold(&w, WD_F1, true, 5000U, 5000U + WATCHDOG_MUTE_AFTER_MS, 100U);
    CHECK(!v.muted && v.event == WatchdogEventNone);
    e = wd_entry(&w, WD_F1);
    CHECK(e != NULL && !e->is_muted && e->first_seen_tick == 5000U && e->last_seen_tick == 5000U + WATCHDOG_MUTE_AFTER_MS);
    v = wd_visit(&w, WD_F1, true, 5000U + WATCHDOG_MUTE_AFTER_MS + 100U);
    CHECK(v.muted && v.event == WatchdogEventMuted);
    e = wd_entry(&w, WD_F1);
    CHECK(e != NULL && e->is_muted && e->first_seen_tick == 5000U && e->last_seen_tick == 5000U + WATCHDOG_MUTE_AFTER_MS + 100U);
    v = wd_visit(&w, WD_F1, true, 5000U + WATCHDOG_MUTE_AFTER_MS + 200U);
    CHECK(v.muted && v.event == WatchdogEventNone); /* the news is told once */

    /* a window without the carrier for less than 1.5 s does not end the run ... */
    memset(&w, 0, sizeof w);
    wd_hold(&w, WD_F1, true, 5000U, 10000U, 100U);
    v = wd_hold(&w, WD_F1, false, 10100U, 10000U + WATCHDOG_CONTINUITY_MS - 100U, 100U); /* absent 1400 ms at the last window */
    CHECK(!v.muted && wd_entry(&w, WD_F1) != NULL);
    v = wd_visit(&w, WD_F1, true, 10000U + WATCHDOG_CONTINUITY_MS);
    e = wd_entry(&w, WD_F1);
    CHECK(!v.muted && e != NULL && e->first_seen_tick == 5000U && e->last_seen_tick == 10000U + WATCHDOG_CONTINUITY_MS);
    v = wd_hold(&w, WD_F1, true, 11600U, 5000U + WATCHDOG_MUTE_AFTER_MS, 100U);
    CHECK(!v.muted);
    v = wd_visit(&w, WD_F1, true, 5000U + WATCHDOG_MUTE_AFTER_MS + 100U);
    CHECK(v.muted && v.event == WatchdogEventMuted); /* the whole 12 s counted from the first sighting, the short absence included */

    /* ... 1.5 s or more does: the entry is released on the window that finds the carrier absent, and the next sighting starts a new run */
    memset(&w, 0, sizeof w);
    wd_hold(&w, WD_F1, true, 5000U, 10000U, 100U);
    wd_hold(&w, WD_F1, false, 10100U, 10000U + WATCHDOG_CONTINUITY_MS - 100U, 100U);
    CHECK(wd_entry(&w, WD_F1) != NULL);
    v = wd_visit(&w, WD_F1, false, 10000U + WATCHDOG_CONTINUITY_MS);
    CHECK(!v.muted && v.event == WatchdogEventNone && wd_entry(&w, WD_F1) == NULL);
    v = wd_visit(&w, WD_F1, true, 11600U);
    e = wd_entry(&w, WD_F1);
    CHECK(!v.muted && e != NULL && e->first_seen_tick == 11600U && !e->is_muted);
    v = wd_hold(&w, WD_F1, true, 11700U, 5000U + WATCHDOG_MUTE_AFTER_MS + 100U, 100U); /* the old run would be muted by now */
    CHECK(!v.muted && !wd_entry(&w, WD_F1)->is_muted);
    v = wd_hold(&w, WD_F1, true, 17200U, 11600U + WATCHDOG_MUTE_AFTER_MS, 100U);
    CHECK(!v.muted); /* 12000 ms after the first sighting of the new run: not muted yet */
    v = wd_visit(&w, WD_F1, true, 11600U + WATCHDOG_MUTE_AFTER_MS + 100U);
    CHECK(v.muted && v.event == WatchdogEventMuted);

    /* a muted carrier: gone for exactly 3000 ms is still the muted carrier; longer, and it is released, on the window that finds it absent */
    memset(&w, 0, sizeof w);
    wd_hold(&w, WD_F1, true, 0U, 13000U, 100U);
    CHECK(wd_entry(&w, WD_F1)->is_muted);
    v = wd_hold(&w, WD_F1, false, 13100U, 13000U + WATCHDOG_RELEASE_MS, 100U);
    CHECK(v.muted && v.event == WatchdogEventNone && wd_entry(&w, WD_F1) != NULL); /* a window without the carrier is no detection either */
    v = wd_visit(&w, WD_F1, false, 13000U + WATCHDOG_RELEASE_MS + 100U);
    CHECK(!v.muted && v.event == WatchdogEventReleased && wd_entry(&w, WD_F1) == NULL);
    v = wd_visit(&w, WD_F1, false, 13000U + WATCHDOG_RELEASE_MS + 200U);
    CHECK(!v.muted && v.event == WatchdogEventNone); /* said once */
    v = wd_visit(&w, WD_F1, true, 16300U); /* it comes back: a new carrier, heard again */
    e = wd_entry(&w, WD_F1);
    CHECK(!v.muted && v.event == WatchdogEventNone && e != NULL && e->first_seen_tick == 16300U && !e->is_muted);

    /* a dip shorter than the release span does not release it */
    memset(&w, 0, sizeof w);
    wd_hold(&w, WD_F1, true, 0U, 13000U, 100U);
    wd_hold(&w, WD_F1, false, 13100U, 14900U, 100U);
    v = wd_visit(&w, WD_F1, true, 15000U);
    e = wd_entry(&w, WD_F1);
    CHECK(v.muted && v.event == WatchdogEventNone && e != NULL && e->is_muted && e->first_seen_tick == 0U && e->last_seen_tick == 15000U);

    /* a long rotation: the scan comes back to the channel only every 4 s (a long list, a wide Custom range). The time between two windows
     * is no absence: the carrier is muted after 12 s of sightings (the literal "gap < 1.5 s" rule would never see a run) */
    memset(&w, 0, sizeof w);
    v = wd_rotation(&w, WD_F1, true, 1000U, 1000U + WATCHDOG_MUTE_AFTER_MS, 4000U); /* 1000, 5000, 9000, 13000 */
    CHECK(!v.muted && wd_entry(&w, WD_F1) != NULL && !wd_entry(&w, WD_F1)->is_muted);
    wd_fill(&w, 13200U, 16999U);
    v = wd_visit(&w, WD_F1, true, 17000U);
    CHECK(v.muted && v.event == WatchdogEventMuted);
    /* ... but a window that finds it absent ends the run, however far apart the windows are */
    memset(&w, 0, sizeof w);
    wd_rotation(&w, WD_F1, true, 1000U, 9000U, 4000U);
    CHECK(wd_entry(&w, WD_F1) != NULL);
    wd_fill(&w, 9200U, 12999U);
    v = wd_visit(&w, WD_F1, false, 13000U);
    CHECK(!v.muted && wd_entry(&w, WD_F1) == NULL);
    /* and a muted carrier that is found absent after a rotation longer than the release span is released */
    memset(&w, 0, sizeof w);
    wd_rotation(&w, WD_F1, true, 1000U, 17000U, 4000U);
    CHECK(wd_entry(&w, WD_F1)->is_muted);
    wd_fill(&w, 17200U, 20999U);
    v = wd_visit(&w, WD_F1, false, 21000U);
    CHECK(!v.muted && v.event == WatchdogEventReleased && wd_entry(&w, WD_F1) == NULL);
    /* a rotation of 2 s: sightings every 2 s are one run */
    memset(&w, 0, sizeof w);
    v = wd_rotation(&w, WD_F1, true, 1000U, 13000U, 2000U);
    CHECK(!v.muted);
    wd_fill(&w, 13200U, 14999U);
    v = wd_visit(&w, WD_F1, true, 15000U);
    CHECK(v.muted && v.event == WatchdogEventMuted);

    /* the scan stops (no window of any frequency for longer than 3000 ms: a calibration, a report written to the card): everything is released */
    memset(&w, 0, sizeof w);
    wd_hold(&w, WD_F1, true, 0U, 13000U, 100U);
    wd_hold(&w, WD_F2, true, 13000U, 15000U, 100U);
    CHECK(wd_entry(&w, WD_F1)->is_muted && wd_entry(&w, WD_F2) != NULL);
    wd_visit(&w, WD_F2, true, 15000U + WATCHDOG_RELEASE_MS); /* exactly 3000 ms after the last window: nothing is forgotten */
    CHECK(wd_entry(&w, WD_F1) != NULL && wd_entry(&w, WD_F1)->is_muted && wd_entry(&w, WD_F2)->first_seen_tick == 13000U);
    v = wd_visit(&w, WD_F2, true, 15000U + 2U * WATCHDOG_RELEASE_MS + 1U); /* 3001 ms of silence */
    e = wd_entry(&w, WD_F2);
    CHECK(wd_entry(&w, WD_F1) == NULL && e != NULL && e->first_seen_tick == 15000U + 2U * WATCHDOG_RELEASE_MS + 1U && !v.muted);

    /* two frequencies are followed independently */
    memset(&w, 0, sizeof w);
    wd_hold(&w, WD_F1, true, 0U, 13000U, 100U);
    wd_visit(&w, WD_F2, true, 13050U);
    CHECK(wd_entry(&w, WD_F1)->is_muted && !wd_entry(&w, WD_F2)->is_muted && wd_entry(&w, WD_F2)->first_seen_tick == 13050U);
    v = wd_visit(&w, WD_F2, true, 13150U);
    CHECK(!v.muted);
    v = wd_visit(&w, WD_F1, true, 13200U);
    CHECK(v.muted);

    /* a reset forgets everything */
    vp_watchdog_reset(&w);
    CHECK(wd_entry_count(&w) == 0U);
    v = wd_visit(&w, WD_F1, true, 13300U);
    CHECK(!v.muted && wd_entry(&w, WD_F1)->first_seen_tick == 13300U);

    /* the tick counter wraps in the middle of a run: the 12 s are counted across the wrap, and so is the release */
    memset(&w, 0, sizeof w);
    {
        const uint32_t t0 = 0xFFFFF000U; /* 4096 ms before the wrap */
        v = wd_hold(&w, WD_F1, true, t0, t0 + WATCHDOG_MUTE_AFTER_MS, 100U);
        CHECK(!v.muted && (uint32_t)(t0 + WATCHDOG_MUTE_AFTER_MS) < t0);
        v = wd_visit(&w, WD_F1, true, t0 + WATCHDOG_MUTE_AFTER_MS + 100U);
        CHECK(v.muted && v.event == WatchdogEventMuted);
        v = wd_hold(&w, WD_F1, false, t0 + WATCHDOG_MUTE_AFTER_MS + 200U, t0 + WATCHDOG_MUTE_AFTER_MS + 100U + WATCHDOG_RELEASE_MS, 100U);
        CHECK(v.muted);
        v = wd_visit(&w, WD_F1, false, t0 + WATCHDOG_MUTE_AFTER_MS + 200U + WATCHDOG_RELEASE_MS);
        CHECK(!v.muted && v.event == WatchdogEventReleased);
    }

    /* the table holds WATCHDOG_ENTRIES carriers at the same time; the 33rd makes room by overwriting the entry that has waited longest */
    memset(&w, 0, sizeof w);
    for(uint32_t i = 0U; i < WATCHDOG_ENTRIES; i++) wd_visit(&w, WD_BASE + i * 25000UL, true, 1000U + i * 10U);
    CHECK(wd_entry_count(&w) == WATCHDOG_ENTRIES);
    v = wd_visit(&w, WD_NEW, true, 1400U);
    CHECK(!v.muted && wd_entry_count(&w) == WATCHDOG_ENTRIES && wd_entry(&w, WD_NEW) != NULL && wd_entry(&w, WD_BASE) == NULL);
    for(uint32_t i = 1U; i < WATCHDOG_ENTRIES; i++) CHECK(wd_entry(&w, WD_BASE + i * 25000UL) != NULL);
    /* an entry that an absence ended (age >= 1.5 s) goes before a run that is still going: here the 17 oldest are of no use, #0 is the oldest */
    memset(&w, 0, sizeof w);
    for(uint32_t i = 0U; i < WATCHDOG_ENTRIES; i++) wd_visit(&w, WD_BASE + i * 25000UL, true, 1000U + i * 100U);
    wd_visit(&w, WD_NEW, true, 1000U + 31U * 100U + 50U);
    CHECK(wd_entry(&w, WD_NEW) != NULL && wd_entry(&w, WD_BASE) == NULL && wd_entry(&w, WD_BASE + 25000UL) != NULL);
    /* a muted carrier that is still there is never given up for a new one, even when it is older than a run that is going: 31 muted + 1 run */
    memset(&w, 0, sizeof w);
    wd_hold_many(&w, WATCHDOG_ENTRIES - 1U, 0U, 13000U, 100U);
    CHECK(wd_entry_count(&w) == WATCHDOG_ENTRIES - 1U && wd_entry(&w, WD_BASE)->is_muted);
    wd_visit(&w, WD_BASE + 31U * 25000UL, true, 13100U); /* the 32nd: a run that has just begun */
    CHECK(wd_entry_count(&w) == WATCHDOG_ENTRIES && !wd_entry(&w, WD_BASE + 31U * 25000UL)->is_muted);
    v = wd_visit(&w, WD_NEW, true, 13200U); /* the 33rd: takes the place of the run, not of a muted carrier */
    CHECK(!v.muted && wd_entry(&w, WD_NEW) != NULL && wd_entry(&w, WD_BASE + 31U * 25000UL) == NULL);
    for(uint32_t i = 0U; i < WATCHDOG_ENTRIES - 1U; i++) CHECK(wd_entry(&w, WD_BASE + i * 25000UL) != NULL && wd_entry(&w, WD_BASE + i * 25000UL)->is_muted);
    /* a table of muted carriers that are all still there has no room: the new frequency is not followed, so it is never muted (the worst case is
     * the behavior without the watchdog), and not one of the muted carriers is lost */
    memset(&w, 0, sizeof w);
    wd_hold_many(&w, WATCHDOG_ENTRIES, 0U, 13000U, 100U);
    for(uint32_t i = 0U; i < WATCHDOG_ENTRIES; i++) CHECK(wd_entry(&w, WD_BASE + i * 25000UL)->is_muted);
    v = wd_visit(&w, WD_NEW, true, 13200U);
    CHECK(!v.muted && v.event == WatchdogEventNone && wd_entry(&w, WD_NEW) == NULL && wd_entry_count(&w) == WATCHDOG_ENTRIES);
    v = wd_visit(&w, WD_NEW, true, 30000U); /* the whole table is released by the stop of the scan: now it can be followed */
    CHECK(!v.muted && wd_entry(&w, WD_NEW) != NULL && wd_entry_count(&w) == 1U);

    /* the module against the reference model, on random visits: from a small tick value and across the wrap of the counter */
    {
        unsigned muted_events = 0U, released_events = 0U;
        test_watchdog_model(1000U, &muted_events, &released_events);
        test_watchdog_model(0xFFFF8000U, &muted_events, &released_events);
        CHECK(muted_events > 20U && released_events > 20U); /* the run exercised the rules, it did not just stay quiet */
    }

    /* the effect on one channel, as worker_visit_channel applies it: a steady carrier at -60 dBm (6 visits a second) alerts at once and
     * again every 5 s (REALERT_MS) while it is heard, and not at all once it is muted (after 12 s); after it has been gone for 3 s it is
     * heard again, as a new carrier. Nothing reaches the report while it is muted. */
    {
        WdChannel c;
        memset(&c, 0, sizeof c);
        uint32_t t = 50000U;
        unsigned alerts_at_12s = 0U, reported_at_12s = 0U;
        for(; t < 50000U + 30000U; t += 160U) {
            wd_channel_window(&c, true, t);
            if(t < 50000U + WATCHDOG_MUTE_AFTER_MS) {
                alerts_at_12s = c.alerts;
                reported_at_12s = c.reported;
            }
        }
        CHECK(alerts_at_12s == 3U); /* at the start, after 5 s, after 10 s */
        CHECK(c.alerts == alerts_at_12s); /* 18 more seconds of the same carrier: silence */
        CHECK(c.reported <= reported_at_12s + 2U && c.muted_windows > 100U); /* the report stopped growing with the mute */
        const unsigned alerts_before_gap = c.alerts;
        for(unsigned i = 0U; i < 20U; i++, t += 160U) wd_channel_window(&c, false, t); /* 3.2 s without the carrier */
        CHECK(wd_entry(&c.dog, WD_F1) == NULL);
        for(unsigned i = 0U; i < 10U; i++, t += 160U) wd_channel_window(&c, true, t);
        CHECK(c.alerts == alerts_before_gap + 1U); /* it is back: heard, once */
    }
    /* a call that is not continuous is never muted: three bursts of 8 s, separated by silences of 2 s, give an alert for each */
    {
        WdChannel c;
        memset(&c, 0, sizeof c);
        uint32_t t = 1000U;
        for(unsigned burst = 0U; burst < 3U; burst++) {
            for(unsigned i = 0U; i < 50U; i++, t += 160U) wd_channel_window(&c, true, t);
            for(unsigned i = 0U; i < 13U; i++, t += 160U) wd_channel_window(&c, false, t);
        }
        CHECK(c.alerts >= 3U && c.muted_windows == 0U);
    }
}
