/* ---- core/vp_safemode.c: the crash breadcrumb (text format, recovery after a crash, quarantine) ---- */

static bool crumb_equal(const VpBreadcrumb* a, const VpBreadcrumb* b) {
    return a->active == b->active && a->quarantine == b->quarantine && a->last_crash == b->last_crash &&
           a->crashes == b->crashes;
}

static void test_safemode(void) {
    char line[VP_BREADCRUMB_LINE_MAX + 8];
    VpBreadcrumb out = {0xAA, 0xAA, 0xAA, 0xAA};

    /* the exact text of one known value */
    {
        const VpBreadcrumb c = {0x3B, 0x1A, 0x12, 7};
        const size_t n = vp_breadcrumb_format(&c, line, sizeof line);
        CHECK(n == strlen("VP1 a=3B q=1A l=12 c=7\n") && strcmp(line, "VP1 a=3B q=1A l=12 c=7\n") == 0);
        CHECK(vp_breadcrumb_parse(line, n, &out) && crumb_equal(&out, &c));
        /* a trailing NUL (a buffer read with room to spare) is accepted, one more byte of anything is not */
        CHECK(vp_breadcrumb_parse(line, n + 1U, &out));
        char more[VP_BREADCRUMB_LINE_MAX + 8];
        memcpy(more, line, n);
        more[n] = 'x';
        CHECK(!vp_breadcrumb_parse(more, n + 1U, &out));
        more[n] = '\n';
        CHECK(!vp_breadcrumb_parse(more, n + 1U, &out)); /* a second newline: the first line is not the whole file */
    }

    /* 2.0: a file of an earlier version with the bit of the removed accelerometer probe: read, the bit dropped, nothing else lost */
    {
        static const char old[] = "VP1 a=04 q=0C l=04 c=3\n";
        CHECK(vp_breadcrumb_parse(old, strlen(old), &out) && out.active == 0U && out.quarantine == VpOpSiren && out.last_crash == 0U && out.crashes == 3U);
    }

    /* round trip over every legal value that can occur: the full set of operations x quarantine subsets x counts */
    for(unsigned active = 0; active <= VP_OP_ALL; active++) {
        if((active & ~(unsigned)VP_OP_ALL) != 0U) continue; /* 2.0: bit 2 is retired */
        for(unsigned quarantine = 0; quarantine <= VP_OP_QUARANTINABLE; quarantine++) {
            if((quarantine & ~(unsigned)VP_OP_QUARANTINABLE) != 0U) continue;
            const unsigned last = (active * 5U + quarantine) & VP_OP_ALL;
            const unsigned crashes = (active * 7U + quarantine * 3U) % (VP_CRASH_COUNT_MAX + 1U);
            const VpBreadcrumb c = {(uint8_t)active, (uint8_t)quarantine, (uint8_t)last, (uint8_t)crashes};
            const size_t n = vp_breadcrumb_format(&c, line, sizeof line);
            CHECK(n > 0U && n < VP_BREADCRUMB_LINE_MAX && line[n] == '\0' && line[n - 1U] == '\n');
            out = (VpBreadcrumb){0, 0, 0, 0};
            CHECK(vp_breadcrumb_parse(line, n, &out) && crumb_equal(&out, &c));
        }
    }
    {
        const VpBreadcrumb c = {0, 0, 0, 0};
        CHECK(vp_breadcrumb_format(&c, line, VP_BREADCRUMB_LINE_MAX - 1U) == 0U); /* too small: nothing is written */
        CHECK(vp_breadcrumb_format(NULL, line, sizeof line) == 0U && vp_breadcrumb_format(&c, NULL, 40U) == 0U);
        const VpBreadcrumb over = {0, 0, 0, 200};
        CHECK(vp_breadcrumb_format(&over, line, sizeof line) > 0U && strstr(line, "c=99\n") != NULL); /* saturates */
    }

    /* strict parser: every proper prefix, wrong shapes, values outside the rules; *out is never touched on failure */
    {
        const char* good = "VP1 a=01 q=02 l=00 c=3\n";
        const size_t n = strlen(good);
        const VpBreadcrumb sentinel = {0x11, 0x22, 0x33, 0x44};
        for(size_t cut = 0; cut < n; cut++) {
            out = sentinel;
            CHECK(!vp_breadcrumb_parse(good, cut, &out) && crumb_equal(&out, &sentinel));
        }
        const char* bad[] = {
            "",                         "\n",                        "VP2 a=01 q=02 l=00 c=3\n",  "vp1 a=01 q=02 l=00 c=3\n",
            "VP1  a=01 q=02 l=00 c=3\n", "VP1 a=1 q=02 l=00 c=3\n",   "VP1 a=0g q=02 l=00 c=3\n",  "VP1 a=0a q=02 l=00 c=3\n",
            "VP1 q=01 a=02 l=00 c=3\n", "VP1 a=01 q=02 l=00 c=\n",    "VP1 a=01 q=02 l=00 c=100\n", "VP1 a=01 q=02 l=00 c=0003\n",
            "VP1 a=01 q=02 l=00 c=-1\n", "VP1 a=01 q=02 l=00 c=3",    "VP1 a=40 q=02 l=00 c=3\n",   "VP1 a=01 q=20 l=00 c=3\n",
            "VP1 a=01 q=01 l=00 c=3\n", "VP1 a=01 q=02 l=40 c=3\n",   "VP1 a=01 q=02 l=00 c=3 \n",  "VP1 a=01 q=02 l=00\n",
            "VP1 a=01 q=02 l=00 c=3\r\n", "\xEF\xBB\xBFVP1 a=01 q=02 l=00 c=3\n",
        };
        for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
            out = sentinel;
            CHECK(!vp_breadcrumb_parse(bad[i], strlen(bad[i]), &out) && crumb_equal(&out, &sentinel));
        }
        CHECK(!vp_breadcrumb_parse(NULL, 5U, &out) && !vp_breadcrumb_parse(good, n, NULL));
        /* one more check of the shape that must pass: the quarantine may hold any subset of the three features */
        CHECK(vp_breadcrumb_parse("VP1 a=00 q=1A l=3B c=99\n", 24U, &out) && out.quarantine == 0x1A && out.crashes == 99U);
    }

    /* fuzz: random bytes and random single-byte damage never crash the parser; what parses formats back to the same value */
    for(int it = 0; it < 200000; it++) {
        char buf[VP_BREADCRUMB_LINE_MAX + 4];
        const VpBreadcrumb c = {(uint8_t)(rnd() & VP_OP_ALL), (uint8_t)(rnd() & VP_OP_QUARANTINABLE),
                                (uint8_t)(rnd() & VP_OP_ALL), (uint8_t)(rnd() % (VP_CRASH_COUNT_MAX + 1U))};
        size_t n = vp_breadcrumb_format(&c, buf, sizeof buf);
        if((it & 1) != 0) {
            buf[rnd() % n] = (char)(rnd() & 0xFFU);
        } else if((it & 3) == 0) {
            n = rnd() % (n + 1U);
        }
        VpBreadcrumb parsed;
        if(vp_breadcrumb_parse(buf, n, &parsed)) {
            char again[VP_BREADCRUMB_LINE_MAX + 4];
            const size_t m = vp_breadcrumb_format(&parsed, again, sizeof again);
            VpBreadcrumb twice;
            CHECK(m > 0U && vp_breadcrumb_parse(again, m, &twice) && crumb_equal(&twice, &parsed));
            CHECK((parsed.active & ~VP_OP_ALL) == 0 && (parsed.quarantine & ~VP_OP_QUARANTINABLE) == 0 && parsed.crashes <= VP_CRASH_COUNT_MAX);
        }
    }

    /* recovery: a clean previous run changes nothing; a crash records, quarantines what can be quarantined and counts */
    {
        const VpBreadcrumb clean = {0, 0x0A, 0x02, 4};
        /* 1.1: the settings row "Safe mode" clears the switched-off features and the history, never the operations in flight */
        {
            const VpBreadcrumb before = {.active = (uint8_t)(VpOpBoot | VpOpLog), .quarantine = (uint8_t)(VpOpRadioProbe | VpOpSiren), .last_crash = (uint8_t)VpOpRadioProbe, .crashes = 7U};
            const VpBreadcrumb after = vp_breadcrumb_cleared(before);
            CHECK(after.active == before.active && after.quarantine == 0U && after.last_crash == 0U && after.crashes == 0U);
            CHECK(!vp_quarantined(&after, VpOpRadioProbe) && !vp_quarantined(&after, VpOpSiren));
            const VpBreadcrumb twice = vp_breadcrumb_cleared(after);
            CHECK(memcmp(&twice, &after, sizeof after) == 0);
            char line[VP_BREADCRUMB_LINE_MAX];
            CHECK(vp_breadcrumb_format(&after, line, sizeof line) > 0U && !strcmp(line, "VP1 a=11 q=00 l=00 c=0\n"));
        }
        const VpBreadcrumb r0 = vp_breadcrumb_recover(clean);
        CHECK(crumb_equal(&r0, &clean));

        const VpBreadcrumb in_probe = {VpOpBoot | VpOpRadioProbe, 0, 0, 0};
        const VpBreadcrumb r1 = vp_breadcrumb_recover(in_probe);
        CHECK(r1.active == 0 && r1.last_crash == (VpOpBoot | VpOpRadioProbe) && r1.quarantine == VpOpRadioProbe && r1.crashes == 1U);
        CHECK(vp_quarantined(&r1, VpOpRadioProbe) && !vp_quarantined(&r1, VpOpSiren) && !vp_quarantined(&r1, VpOpBoot));

        const VpBreadcrumb boot_only = {VpOpBoot, 0, 0, 0};
        const VpBreadcrumb r2 = vp_breadcrumb_recover(boot_only);
        CHECK(r2.quarantine == 0 && r2.last_crash == VpOpBoot && r2.crashes == 1U); /* recorded, nothing to switch off */

        const VpBreadcrumb exit_only = {VpOpExit, 0, 0, 0};
        const VpBreadcrumb r3 = vp_breadcrumb_recover(exit_only);
        CHECK(r3.quarantine == 0 && r3.last_crash == VpOpExit);

        /* quarantine is sticky: a second crash elsewhere adds to it and a clean run does not clear it */
        const VpBreadcrumb in_siren = {VpOpSiren, r1.quarantine, r1.last_crash, r1.crashes};
        const VpBreadcrumb r4 = vp_breadcrumb_recover(in_siren);
        CHECK(r4.quarantine == (VpOpRadioProbe | VpOpSiren) && r4.crashes == 2U && r4.last_crash == VpOpSiren);
        const VpBreadcrumb r5 = vp_breadcrumb_recover(r4);
        CHECK(crumb_equal(&r5, &r4));

        /* the counter saturates */
        VpBreadcrumb many = {VpOpLog, 0, 0, VP_CRASH_COUNT_MAX};
        many = vp_breadcrumb_recover(many);
        CHECK(many.crashes == VP_CRASH_COUNT_MAX && many.quarantine == VpOpLog);

        /* bits outside the rules never survive a recovery */
        const VpBreadcrumb junk = {0xFF, 0xFF, 0, 0};
        const VpBreadcrumb r6 = vp_breadcrumb_recover(junk);
        CHECK((r6.quarantine & ~VP_OP_QUARANTINABLE) == 0 && (r6.last_crash & ~VP_OP_ALL) == 0 && r6.active == 0);
    }

    /* enter / leave: idempotent, only exact single operations count */
    {
        VpBreadcrumb c = {0, 0, 0, 0};
        c = vp_breadcrumb_enter(c, VpOpSiren);
        c = vp_breadcrumb_enter(c, VpOpSiren);
        CHECK(c.active == VpOpSiren);
        c = vp_breadcrumb_enter(c, VpOpBoot);
        CHECK(c.active == (VpOpSiren | VpOpBoot));
        c = vp_breadcrumb_leave(c, VpOpSiren);
        c = vp_breadcrumb_leave(c, VpOpSiren);
        CHECK(c.active == VpOpBoot);
        c = vp_breadcrumb_enter(c, (VpOp)(VpOpLog | VpOpExit)); /* two bits: refused */
        c = vp_breadcrumb_enter(c, (VpOp)0);
        c = vp_breadcrumb_enter(c, (VpOp)0x80);
        CHECK(c.active == VpOpBoot);
        c = vp_breadcrumb_leave(c, (VpOp)(VpOpBoot | VpOpExit)); /* two bits: refused */
        CHECK(c.active == VpOpBoot);
        c = vp_breadcrumb_leave(c, VpOpBoot);
        CHECK(c.active == 0);
        CHECK(!vp_quarantined(NULL, VpOpSiren) && !vp_quarantined(&c, (VpOp)0) && !vp_quarantined(&c, (VpOp)(VpOpSiren | VpOpLog)));
    }

    /* names and the joined text */
    {
        CHECK(strcmp(vp_op_name(0), "none") == 0 && strcmp(vp_op_name(VpOpRadioProbe), "radio probe") == 0);
        CHECK(strcmp(vp_op_name(VpOpBoot), "start") == 0 && strcmp(vp_op_name(VpOpExit), "exit") == 0);
        CHECK(strcmp(vp_op_name(VpOpSiren | VpOpLog), "?") == 0 && strcmp(vp_op_name(0x80), "?") == 0);
        char text[64];
        CHECK(vp_ops_text(0, text, sizeof text) == 4U && strcmp(text, "none") == 0);
        CHECK(vp_ops_text(VpOpRadioProbe | VpOpSiren, text, sizeof text) == strlen("radio probe, siren") && strcmp(text, "radio probe, siren") == 0);
        CHECK(strcmp((vp_ops_text(VP_OP_ALL, text, sizeof text), text), "start, radio probe, siren, session log, exit") == 0);
        /* every capacity: always terminated, never longer than the capacity, a prefix of the full text */
        const char* full = "start, radio probe, siren, session log, exit";
        for(size_t cap = 1; cap < 70U; cap++) {
            char small[70];
            memset(small, 'x', sizeof small);
            const size_t n = vp_ops_text(VP_OP_ALL, small, cap);
            CHECK(n < cap && small[n] == '\0' && strncmp(small, full, n) == 0 && (n == strlen(full) || n + 1U == cap));
            const size_t m = vp_ops_text(0, small, cap);
            CHECK(m < cap && small[m] == '\0' && strncmp(small, "none", m) == 0);
        }
        CHECK(vp_ops_text(VP_OP_ALL, NULL, 10U) == 0U && vp_ops_text(VP_OP_ALL, text, 0U) == 0U);
    }
}
