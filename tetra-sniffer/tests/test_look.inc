/* What one tuning covers and in which order the scan tunes (core/vp_look.h). Expectations are written out here from the grid (380.0125 MHz +
   n * 25 kHz, 446.00625 MHz + n * 12.5 kHz) and the filter (58 kHz: 29 to either side), not from the functions under test. */

/* a list from channel numbers, in the order given */
static FrequencyList list_of(const uint32_t* channels, uint32_t count) {
    FrequencyList list; vp_frequency_list_clear(&list);
    for(uint32_t i = 0U; i < count; i++) CHECK(vp_frequency_list_add(&list, 380012500UL + (25000UL * channels[i])));
    return list;
}

/* the owner's list: 31 channels side by side and 3 alone */
static FrequencyList owner_list(void) {
    FrequencyList list; vp_frequency_list_clear(&list);
    for(uint32_t i = 0U; i < 31U; i++) CHECK(vp_frequency_list_add(&list, 381312500UL + (25000UL * i)));
    CHECK(vp_frequency_list_add(&list, 384012500UL) && vp_frequency_list_add(&list, 384512500UL) && vp_frequency_list_add(&list, 384987500UL));
    return list;
}

static bool same_look(const VpLook* a, const VpLook* b) { return a->freq == b->freq && a->kind == b->kind && a->first == b->first && a->count == b->count && a->place == b->place; }

/* Every look of the list: whole channels inside the filter, nothing left out, nothing twice, places in ascending order, slots of their own */
static uint32_t check_looks(const FrequencyList* list) {
    bool listed[CHANNEL_COUNT] = {false}, covered[CHANNEL_COUNT] = {false}, slot[UPLINK_LOOKS_MAX] = {false};
    for(uint32_t i = 0U; i < list->count; i++) listed[list->uplink[i]] = true;
    const uint32_t looks = vp_look_uplink(list, CHANNEL_COUNT, NULL);
    uint32_t place = 0U;
    for(uint32_t n = 0U; n < looks; n++) {
        VpLook look; memset(&look, 0xEE, sizeof look);
        CHECK(vp_look_uplink(list, n, &look) == looks);
        CHECK(look.kind == KindUplink && (look.count == 1U || look.count == 2U) && look.place == place);
        uint64_t middle = 0U;
        for(uint32_t k = 0U; k < look.count; k++) {
            const uint32_t channel = look.first + k, hz = 380012500UL + (25000UL * channel);
            CHECK(channel < CHANNEL_COUNT && listed[channel] && !covered[channel]);
            covered[channel] = true; middle += hz;
            const uint32_t off = (hz > look.freq) ? (hz - look.freq) : (look.freq - hz);
            CHECK(off + 12150U <= 29000U); /* the whole signal, 24.3 kHz wide, is inside */
            const ChannelPick pick = vp_look_channel(&look, k);
            CHECK(pick.freq == hz && pick.kind == KindUplink && pick.index == channel);
        }
        CHECK(look.freq == middle / look.count);
        CHECK(look.count == 2U || (look.first + 1U == CHANNEL_COUNT) || !listed[look.first + 1U]); /* alone only when the next one is not listed */
        CHECK(vp_look_channel(&look, look.count).freq == vp_look_channel(&look, 0U).freq); /* past the look: its first channel */
        CHECK(vp_look_slot(&look) < UPLINK_LOOKS_MAX && !slot[vp_look_slot(&look)]);
        slot[vp_look_slot(&look)] = true;
        place += look.count;
    }
    CHECK(place == list->count);
    for(uint32_t c = 0U; c < CHANNEL_COUNT; c++) CHECK(covered[c] == listed[c]);
    return looks;
}

/* The number of a look in its list, checked to be exactly that one */
static uint32_t number_of(const FrequencyList* list, const VpLook* look) {
    const uint32_t looks = vp_look_uplink(list, CHANNEL_COUNT, NULL);
    for(uint32_t n = 0U; n < looks; n++) {
        VpLook one;
        (void)vp_look_uplink(list, n, &one);
        if(one.first == look->first) { CHECK(same_look(&one, look)); return n; }
    }
    CHECK(!"a look that is not in the list");
    return 0U;
}

/* As many frames as the list has looks: every look is listened to exactly twice, never both times in one frame. `order`: the looks as they came */
static void check_two_tours(Scheduler* s, const FrequencyList* list, uint32_t* order) {
    const uint32_t looks = vp_look_uplink(list, CHANNEL_COUNT, NULL), each = (looks > 1U) ? 2U : 1U;
    uint8_t visits[CHANNEL_COUNT] = {0};
    for(uint32_t frame = 0U; frame < looks; frame++) {
        VpHand hand; memset(&hand, 0, sizeof hand);
        CHECK(vp_scheduler_next(s, ModeMonitorUl, list, &hand) && hand.count == each); /* no turn is left empty */
        uint32_t number[2] = {0U, 0U};
        for(uint32_t k = 0U; k < hand.count; k++) {
            CHECK(hand.look[k].kind == KindUplink);
            number[k] = number_of(list, &hand.look[k]);
            visits[number[k]]++;
            if(order != NULL) order[(frame * each) + k] = number[k];
        }
        CHECK(looks == 1U || number[0] != number[1]);
    }
    for(uint32_t n = 0U; n < looks; n++) CHECK(visits[n] == each);
}

static void test_looks(void) {
    { /* pairs from the lowest channel of a run on, whatever the order the list was filled in */
        const uint32_t some[] = {12U, 10U, 199U, 11U, 0U, 13U, 14U, 50U};
        const FrequencyList list = list_of(some, 8U);
        VpLook look;
        CHECK(check_looks(&list) == 6U); /* 0 | 10-11 | 12-13 | 14 | 50 | 199 */
        CHECK(vp_look_uplink(&list, 1U, &look) == 6U && look.first == 10U && look.count == 2U && look.freq == 380275000UL && look.place == 1U);
        CHECK(vp_look_uplink(&list, 3U, &look) == 6U && look.first == 14U && look.count == 1U && look.freq == 380362500UL && look.place == 5U);
        CHECK(vp_look_uplink(&list, 5U, &look) == 6U && look.first == 199U && look.count == 1U && look.freq == 384987500UL && look.place == 7U);
        look.first = 77U;
        CHECK(vp_look_uplink(&list, 6U, &look) == 6U && look.first == 77U); /* not one of them: untouched */
    }
    { /* the owner's list: 19 tunings instead of 34; a full grid: 100 */
        const FrequencyList list = owner_list();
        CHECK(check_looks(&list) == 19U);
        FrequencyList all; vp_frequency_list_clear(&all);
        for(uint32_t c = 0U; c < CHANNEL_COUNT; c++) CHECK(vp_frequency_list_add(&all, vp_channel_frequency(KindUplink, c)));
        CHECK(check_looks(&all) == UPLINK_LOOKS_MAX);
        FrequencyList none; vp_frequency_list_clear(&none);
        CHECK(vp_look_uplink(&none, 0U, NULL) == 0U);
    }
    for(int it = 0; it < 3000; it++) { /* any list */
        FrequencyList list; vp_frequency_list_clear(&list);
        const uint32_t want = 1U + (rnd() % ((it % 3 == 0) ? 12U : 260U));
        for(uint32_t i = 0U; i < want; i++) (void)vp_frequency_list_add(&list, vp_channel_frequency(KindUplink, rnd() % CHANNEL_COUNT));
        const uint32_t looks = check_looks(&list);
        CHECK(looks <= UPLINK_LOOKS_MAX && 2U * looks >= list.count && looks <= list.count);
    }
    { /* PMR446: four looks, each channel in one, 18.75 kHz off its middle at most (a carrier is 11 kHz wide) */
        uint32_t mask = 0U;
        for(uint32_t i = 0U; i < 4U; i++) {
            const VpLook look = vp_look_pmr(i);
            CHECK(look.kind == KindPmr && look.count == 4U && look.first == 4U * i && look.place == 4U * i && look.freq == 446025000UL + (50000UL * i));
            for(uint32_t k = 0U; k < 4U; k++) {
                const ChannelPick pick = vp_look_channel(&look, k);
                CHECK(pick.freq == 446006250UL + (12500UL * ((4U * i) + k)) && labs((long)pick.freq - (long)look.freq) + 5500L <= 29000L);
                mask |= 1U << pick.index;
            }
        }
        CHECK(mask == 0xFFFFU && PMR_LOOKS == 4U);
        const VpLook again = vp_look_pmr(5U), one = vp_look_pmr(1U);
        CHECK(same_look(&again, &one));
    }
}

static void test_visiting_order(void) {
    for(int it = 0; it < 2000; it++) { /* any list: every look once per tour, in half as many frames, tour after tour */
        FrequencyList list; vp_frequency_list_clear(&list);
        const uint32_t want = 1U + (rnd() % ((it % 2 == 0) ? 20U : 220U));
        for(uint32_t i = 0U; i < want; i++) (void)vp_frequency_list_add(&list, vp_channel_frequency(KindUplink, rnd() % CHANNEL_COUNT));
        Scheduler s; memset(&s, 0, sizeof s);
        for(int round = 0; round < 2; round++) check_two_tours(&s, &list, NULL);
    }
    /* A handset beside the edge of its look is heard in the next look too, and that one comes about half a tour later, whatever the length of
       the list (from four looks on): never in the same frame, and in the frame after it only when there are no more than three */
    for(uint32_t looks = 4U; looks <= 40U; looks++) {
        FrequencyList list; vp_frequency_list_clear(&list);
        for(uint32_t i = 0U; i < 2U * looks; i++) CHECK(vp_frequency_list_add(&list, vp_channel_frequency(KindUplink, 20U + i)));
        Scheduler s; memset(&s, 0, sizeof s);
        uint32_t order[80];
        check_two_tours(&s, &list, order);
        for(uint32_t i = 0U; i < 2U * looks; i++) for(uint32_t k = i + 1U; k < 2U * looks; k++) {
            const uint32_t gap = (order[i] > order[k]) ? (order[i] - order[k]) : (order[k] - order[i]);
            const uint32_t frames = (k / 2U) - (i / 2U);
            if(gap == 1U) CHECK(frames >= 1U && 2U * (k - i) + 3U >= looks);
        }
    }
    { /* the owner's list: 19 looks in 9.5 frames of 57 ms */
        const FrequencyList list = owner_list();
        Scheduler s; memset(&s, 0, sizeof s);
        uint32_t order[38];
        check_two_tours(&s, &list, order);
        CHECK(order[0] == 0U && order[1] == 2U && order[9] == 18U && order[10] == 1U && order[18] == 17U && order[19] == 0U);
    }
    { /* the list changes under the scheduler (a calibration adds to it, Clear Uplink List empties it): always a valid hand, never a hang */
        FrequencyList list; vp_frequency_list_clear(&list);
        Scheduler s; memset(&s, 0, sizeof s);
        for(int it = 0; it < 60000; it++) {
            const uint32_t dice = rnd() % 100U;
            if(dice < 5U) vp_frequency_list_clear(&list);
            else if(dice < 40U) (void)vp_frequency_list_add(&list, vp_channel_frequency(KindUplink, rnd() % CHANNEL_COUNT));
            if(dice == 99U) { s.uplink = rnd(); s.pmr = rnd(); s.pmr_turn = (rnd() & 1U) != 0U; } /* whatever the state holds */
            VpHand hand; memset(&hand, 0, sizeof hand);
            CHECK(vp_scheduler_next(&s, ModeMonitorUl, &list, &hand) == (list.count > 0U));
            for(uint32_t k = 0U; k < hand.count; k++) for(uint32_t c = 0U; c < hand.look[k].count; c++) CHECK(vp_frequency_list_contains(&list, vp_look_channel(&hand.look[k], c).freq));
        }
    }
    { /* PMR: the four looks one after the other. HYBRID: uplinks and PMR in turns, uplinks first; PMR only with an empty list. No downlink ever */
        const FrequencyList list = owner_list(), none = {0};
        Scheduler s; memset(&s, 0, sizeof s);
        VpHand hand;
        for(uint32_t i = 0U; i < 12U; i++) CHECK(vp_scheduler_next(&s, ModePmr, &none, &hand) && hand.count == 1U && hand.look[0].kind == KindPmr && hand.look[0].first == 4U * (i % 4U));
        memset(&s, 0, sizeof s);
        for(uint32_t i = 0U; i < 80U; i++) CHECK(vp_scheduler_next(&s, ModeHybrid, &list, &hand) && (hand.look[0].kind == KindUplink) == (i % 2U == 0U) && (hand.look[0].kind == KindUplink || (hand.look[0].kind == KindPmr && hand.count == 1U)));
        for(uint32_t i = 0U; i < 8U; i++) CHECK(vp_scheduler_next(&s, ModeHybrid, &none, &hand) && hand.look[0].kind == KindPmr);
        CHECK(!vp_scheduler_next(&s, ModeMonitorUl, &none, &hand) && !vp_scheduler_next(&s, ModeCount, &list, &hand) && !vp_scheduler_next(&s, (AppMode)99, &list, &hand));
    }
}

/* ---- which channel is it: the scale (vp_search_step) with a filter whose edge is a real one ---- */
/* dB lost by a signal `half` Hz to either side of its middle, `off` Hz away from where the radio listens: 28 kHz pass, then 2.2 dB per kHz down to 45 */
static double filter_loss(double off, double half) {
    double power = 0.0;
    for(int i = 0; i < 40; i++) {
        const double f = fabs(off - half + (2.0 * half * (i + 0.5) / 40.0));
        const double loss = (f <= 28000.0) ? 0.0 : fmin((f - 28000.0) * 0.0022, 45.0);
        power += pow(10.0, -loss / 10.0);
    }
    return -10.0 * log10(power / 40.0);
}
/* walks the way the radio worker does; returns the channel, and in `asked` how many comparisons it took */
static uint32_t find_channel(const VpLook* look, double carrier_hz, double half, double level, double crystal_hz, bool listed, uint32_t* asked) {
    const bool pmr = (look->kind == KindPmr);
    const double reach = pmr ? 31250.0 : 37500.0;
    VpSearch search = vp_search_begin(look);
    CHECK(search.channel >= look->first && search.channel < (uint32_t)look->first + look->count);
    *asked = 0U;
    while(true) {
        const double here = (double)vp_channel_frequency(look->kind, search.channel) + crystal_hz;
        const double below = fmax(0.0, level - filter_loss(carrier_hz - (here - reach), half)); /* over the noise: what is under it is not heard */
        const double above = fmax(0.0, level - filter_loss(carrier_hz - (here + reach), half));
        (*asked)++;
        CHECK(*asked <= TX_CENTER_STEPS + 1U); /* and once more after a step into silence */
        if(!vp_search_step(&search, (int32_t)lround(4.0 * below), (int32_t)lround(4.0 * above), listed, vp_channel_count(look->kind))) return search.channel;
    }
}

/* one comparison in which one side is as loud as before and the other one `tilt` below it */
static bool tip(VpSearch* s, int32_t tilt) { return vp_search_step(s, (tilt < 0) ? tilt : 0, (tilt > 0) ? -tilt : 0, true, 200U); }

static void test_search(void) {
    /* every channel of the TETRA band, alone or in a pair, weak and strong, with the crystal 10 ppm off (3.9 kHz) either way: always the right one */
    for(uint32_t channel = 0U; channel < CHANNEL_COUNT; channel++) {
        for(int pair = 0; pair < 3; pair++) {
            VpLook look = {.freq = 0U, .kind = KindUplink, .first = (uint8_t)channel, .count = (pair == 0) ? 1U : 2U, .place = 0U};
            if(pair == 1) { if(channel == 0U) continue; look.first = (uint8_t)(channel - 1U); } /* the upper one of its look */
            if((uint32_t)look.first + look.count > CHANNEL_COUNT) continue;
            for(double level = 6.0; level <= 60.0; level += 18.0) for(double crystal = -3900.0; crystal <= 3900.0; crystal += 3900.0) {
                uint32_t asked = 0U;
                CHECK(find_channel(&look, 380012500.0 + (25000.0 * channel), 12150.0, level, crystal, true, &asked) == channel);
                CHECK(asked <= 3U);
                CHECK(find_channel(&look, 380012500.0 + (25000.0 * channel), 12150.0, level, crystal, false, &asked) == channel);
            }
        }
    }
    /* every PMR channel from its own look and from the one beside it (a strong carrier just past the edge) */
    for(uint32_t channel = 0U; channel < PMR_CHANNEL_COUNT; channel++) for(uint32_t l = 0U; l < PMR_LOOKS; l++) {
        const VpLook look = vp_look_pmr(l);
        const bool own = (channel >= look.first) && (channel < (uint32_t)look.first + 4U);
        const bool beside = (channel + 1U == look.first) || (channel == (uint32_t)look.first + 4U);
        if(!own && !beside) continue;
        for(double level = 8.0; level <= 60.0; level += 13.0) for(double crystal = -4000.0; crystal <= 4000.0; crystal += 4000.0) {
            uint32_t asked = 0U;
            CHECK(find_channel(&look, 446006250.0 + (12500.0 * channel), 3000.0, level, crystal, true, &asked) == channel);
        }
    }
    /* the rules one by one: even = here; it follows the louder side; tipped over = the better balanced of the two; never past the band; never for ever */
    VpSearch s = {.channel = 10U, .tilt = 0, .steps = 0U};
    CHECK(!tip(&s, TX_BALANCE) && s.channel == 10U);
    s = (VpSearch){.channel = 10U, .tilt = 0, .steps = 0U};
    CHECK(tip(&s, 60) && s.channel == 9U && tip(&s, 40) && s.channel == 8U && !tip(&s, -20) && s.channel == 8U);
    s = (VpSearch){.channel = 10U, .tilt = 0, .steps = 0U};
    CHECK(tip(&s, -30) && s.channel == 11U && !tip(&s, 50) && s.channel == 10U);
    s = (VpSearch){.channel = 0U, .tilt = 0, .steps = 0U};
    CHECK(!tip(&s, 80) && s.channel == 0U);
    s = (VpSearch){.channel = 199U, .tilt = 0, .steps = 0U};
    CHECK(!tip(&s, -80) && s.channel == 199U);
    s = (VpSearch){.channel = 50U, .tilt = 0, .steps = 0U};
    uint32_t steps = 0U;
    while(tip(&s, -99)) steps++;
    CHECK(steps == TX_CENTER_STEPS - 1U && s.channel == 50U + steps);
    /* silence after a step down to a channel that is not on the list: one step back it is asked once more, and only when the lower side still hears
       something the step was right; a step up needs no second question, nor one after which the edges of the signal are heard (9 dB weaker) */
    const VpSearch handset = {.channel = 10U, .tilt = 0, .steps = 0U};
    s = handset; /* the key was released: only the end of the last burst was heard */
    CHECK(vp_search_step(&s, -20, -200, false, 200U) && s.channel == 9U && vp_search_step(&s, -198, -202, false, 200U) && s.channel == 10U && !vp_search_step(&s, -199, -201, false, 200U) && s.channel == 10U);
    s = handset; /* a single level of it: half as loud, the same silence */
    CHECK(vp_search_step(&s, -150, -200, false, 200U) && s.channel == 9U && vp_search_step(&s, -193, -201, false, 200U) && s.channel == 10U && !vp_search_step(&s, -196, -192, false, 200U) && s.channel == 10U);
    s = handset; /* a faint one that still talks, a channel lower: its own channel is silent on both sides */
    CHECK(vp_search_step(&s, -164, -200, false, 200U) && s.channel == 9U && vp_search_step(&s, -196, -198, false, 200U) && s.channel == 10U && !vp_search_step(&s, -165, -201, false, 200U) && s.channel == 9U);
    s = handset;
    CHECK(vp_search_step(&s, -200, -20, false, 200U) && s.channel == 11U && !vp_search_step(&s, -202, -198, false, 200U) && s.channel == 11U);
    s = handset;
    CHECK(vp_search_step(&s, -20, -200, false, 200U) && s.channel == 9U && !vp_search_step(&s, -56, -58, false, 200U) && s.channel == 9U);
    s = handset; /* the border between a faint edge and silence */
    CHECK(vp_search_step(&s, 0, -200, false, 200U) && !vp_search_step(&s, -199 + TX_GONE, -199 + TX_GONE, false, 200U) && s.channel == 9U);
    s = handset;
    CHECK(vp_search_step(&s, 0, -200, false, 200U) && vp_search_step(&s, -200 + TX_GONE, -200 + TX_GONE, false, 200U) && s.channel == 10U && s.back);
    CHECK(!vp_search_step(&s, TX_BALANCE - 200, -200, false, 200U) && s.channel == 10U);
    s = (VpSearch){.channel = 10U, .tilt = 40, .steps = 1U, .back = true};
    CHECK(!vp_search_step(&s, TX_BALANCE - 199, -200, false, 200U) && s.channel == 9U);
    s = handset; /* a channel of the list: somebody may well have been there until just now */
    CHECK(vp_search_step(&s, -20, -200, false, 200U) && s.channel == 9U && !vp_search_step(&s, -198, -202, true, 200U) && s.channel == 9U);
}
