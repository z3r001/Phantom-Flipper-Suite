#include "core/vp_trace.h"

#include <stdbool.h>
#include <stdio.h>

#define FULL_NOTICE "trace full: no more lines are written"

size_t vp_trace_next_line(VpTrace* trace, uint32_t tick_ms, uint32_t heap_free, const char* text, char* out, size_t capacity) {
    if(trace == NULL || out == NULL || capacity < VP_TRACE_LINE_MAX) return 0U;
    out[0] = '\0';
    if(trace->lines >= VP_TRACE_MAX_LINES) return 0U;

    // The last line that is allowed says why there are no more.
    const bool last = (trace->lines + 1U) == VP_TRACE_MAX_LINES;
    const char* body = last ? FULL_NOTICE : (text != NULL ? text : "(null)");

    const int header = snprintf(out, capacity, "[%lu ms, heap %lu B] ", (unsigned long)tick_ms, (unsigned long)heap_free);
    if(header < 0 || (size_t)header >= capacity) {
        out[0] = '\0';
        return 0U;
    }

    size_t length = (size_t)header;
    const size_t room = VP_TRACE_LINE_MAX - 2U; // keeps the place of '\n' and of the NUL
    bool cut = false;
    for(const char* c = body; *c != '\0'; c++) {
        if(length >= room) {
            cut = true;
            break;
        }
        const unsigned char value = (unsigned char)*c;
        out[length++] = (value < 0x20U || value == 0x7FU) ? '?' : (char)value;
    }
    if(cut) out[length - 1U] = '~';
    out[length++] = '\n';
    out[length] = '\0';

    trace->lines++;
    return length;
}
