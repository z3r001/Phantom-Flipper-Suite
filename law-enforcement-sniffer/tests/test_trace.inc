/* ---- core/vp_trace.c: the lines of the run trace that the app keeps on the SD card ---- */

static size_t trace_count(const char* text, char c) {
    size_t n = 0U;
    for(; *text != '\0'; text++) n += (*text == c) ? 1U : 0U;
    return n;
}

/* The invariants of EVERY produced line, whatever the text: one line, one newline, inside the buffer, no control characters. */
static bool trace_line_ok(const char* line, size_t length) {
    if(length == 0U || length >= VP_TRACE_LINE_MAX || strlen(line) != length || line[0] != '[' || line[length - 1U] != '\n') return false;
    for(size_t i = 0; i + 1U < length; i++) {
        const unsigned char c = (unsigned char)line[i];
        if(c < 0x20U || c == 0x7FU) return false;
    }
    return trace_count(line, '\n') == 1U;
}

static void test_trace(void) {
    char out[VP_TRACE_LINE_MAX];
    VpTrace trace = {0};

    /* the exact text of one known line */
    {
        const char* want = "[1234 ms, heap 56789 B] BOOT A: allocating VineApp\n";
        const size_t n = vp_trace_next_line(&trace, 1234U, 56789U, "BOOT A: allocating VineApp", out, sizeof out);
        CHECK(n == strlen(want) && strcmp(out, want) == 0 && trace.lines == 1U);
    }

    /* the longest header (both numbers at 2^32-1) leaves room for the text, and a text that fills the line exactly is not cut */
    {
        trace = (VpTrace){0};
        const char* header = "[4294967295 ms, heap 4294967295 B] ";
        const size_t header_len = strlen(header);
        CHECK(header_len < VP_TRACE_LINE_MAX - 120U); /* the header of vp_trace.h: at least 120 characters of text remain */
        const size_t room = (VP_TRACE_LINE_MAX - 2U) - header_len;
        char text[VP_TRACE_LINE_MAX + 80U];
        memset(text, 'a', sizeof text);
        text[room] = '\0';
        size_t n = vp_trace_next_line(&trace, 0xFFFFFFFFU, 0xFFFFFFFFU, text, out, sizeof out);
        CHECK(n == header_len + room + 1U && out[n - 2U] == 'a' && trace_line_ok(out, n)); /* exactly full: no '~' */
        text[room] = 'a';
        text[room + 1U] = '\0';
        n = vp_trace_next_line(&trace, 0xFFFFFFFFU, 0xFFFFFFFFU, text, out, sizeof out);
        CHECK(n == header_len + room + 1U && out[n - 2U] == '~' && out[n - 3U] == 'a' && trace_line_ok(out, n)); /* one more: cut, marked */
        memset(text, 'b', sizeof text);
        text[sizeof text - 1U] = '\0';
        n = vp_trace_next_line(&trace, 0xFFFFFFFFU, 0xFFFFFFFFU, text, out, sizeof out);
        CHECK(n == VP_TRACE_LINE_MAX - 1U && out[n - 2U] == '~' && trace_line_ok(out, n)); /* a very long text: the line still fits the buffer */
    }

    /* control characters never split a line: each becomes '?', the line stays one line */
    {
        trace = (VpTrace){0};
        const size_t n = vp_trace_next_line(&trace, 1U, 2U, "a\nb\rc\td\x7f" "e\x01" "f", out, sizeof out);
        CHECK(n > 0U && strcmp(out, "[1 ms, heap 2 B] a?b?c?d?e?f\n") == 0 && trace_line_ok(out, n));
    }

    /* NULL and empty text */
    {
        trace = (VpTrace){0};
        size_t n = vp_trace_next_line(&trace, 5U, 6U, NULL, out, sizeof out);
        CHECK(n > 0U && strcmp(out, "[5 ms, heap 6 B] (null)\n") == 0);
        n = vp_trace_next_line(&trace, 5U, 6U, "", out, sizeof out);
        CHECK(n > 0U && strcmp(out, "[5 ms, heap 6 B] \n") == 0 && trace_line_ok(out, n));
    }

    /* a buffer that is too small, and NULL arguments: nothing is written, nothing is counted */
    {
        trace = (VpTrace){0};
        char small[VP_TRACE_LINE_MAX];
        memset(small, 'X', sizeof small);
        CHECK(vp_trace_next_line(&trace, 1U, 1U, "x", small, VP_TRACE_LINE_MAX - 1U) == 0U && trace.lines == 0U);
        CHECK(vp_trace_next_line(&trace, 1U, 1U, "x", small, 0U) == 0U && trace.lines == 0U);
        CHECK(vp_trace_next_line(&trace, 1U, 1U, "x", NULL, VP_TRACE_LINE_MAX) == 0U && trace.lines == 0U);
        CHECK(vp_trace_next_line(NULL, 1U, 1U, "x", small, sizeof small) == 0U);
        CHECK(vp_trace_next_line(&trace, 1U, 1U, "x", small, sizeof small) > 0U && trace.lines == 1U);
    }

    /* the limit: line 400 is the notice, then no more lines, and the counter stays where it is */
    {
        trace = (VpTrace){0};
        size_t produced = 0U;
        for(unsigned i = 1; i < VP_TRACE_MAX_LINES; i++) {
            const size_t n = vp_trace_next_line(&trace, i, i * 2U, "stage", out, sizeof out);
            CHECK(n > 0U && strstr(out, "stage") != NULL && trace.lines == i);
            produced += (n > 0U) ? 1U : 0U;
        }
        CHECK(produced == VP_TRACE_MAX_LINES - 1U);
        size_t n = vp_trace_next_line(&trace, 9999U, 8888U, "this text is replaced", out, sizeof out);
        CHECK(n > 0U && strstr(out, "trace full: no more lines are written") != NULL && strstr(out, "replaced") == NULL && trace_line_ok(out, n));
        CHECK(trace.lines == VP_TRACE_MAX_LINES);
        for(int again = 0; again < 5; again++) {
            memset(out, 'X', sizeof out);
            n = vp_trace_next_line(&trace, 1U, 1U, "more", out, sizeof out);
            CHECK(n == 0U && out[0] == '\0' && trace.lines == VP_TRACE_MAX_LINES);
        }
    }

    /* every byte value inside a text: the line is one line, whatever the byte */
    for(unsigned value = 1U; value <= 255U; value++) {
        trace = (VpTrace){0};
        const char text[] = {'x', (char)value, 'y', '\0'};
        const size_t n = vp_trace_next_line(&trace, 7U, 9U, text, out, sizeof out);
        CHECK(n > 0U && trace_line_ok(out, n) && strncmp(out, "[7 ms, heap 9 B] x", 18U) == 0 && out[n - 2U] == 'y');
    }

    /* random texts, ticks and heaps: the invariants hold for every line, and the counter grows by one per line */
    trace = (VpTrace){0};
    for(unsigned round = 0; round < 3000U; round++) {
        char text[300];
        const size_t wanted = rnd() % (sizeof text - 1U);
        for(size_t i = 0; i < wanted; i++) text[i] = (char)(1U + (rnd() % 255U));
        text[wanted] = '\0';
        const unsigned before = trace.lines;
        const size_t n = vp_trace_next_line(&trace, rnd() * 4099U, rnd() * 8191U, text, out, sizeof out);
        if(before + 1U < VP_TRACE_MAX_LINES) {
            CHECK(trace_line_ok(out, n) && trace.lines == before + 1U);
        } else {
            CHECK(trace.lines <= VP_TRACE_MAX_LINES && (n == 0U || trace_line_ok(out, n)));
        }
        if(trace.lines >= VP_TRACE_MAX_LINES - 1U) trace = (VpTrace){0}; /* keep the counter inside the range the loop checks */
    }
}
