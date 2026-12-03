#include "core/vp_settings_text.h"

#include <string.h>

#include "core/vp_util.h"

// (moved from core/vp_settings_rows.c in 2.1) `prefix` + the decimal value (a minus sign for a negative one) + `suffix` into `out`; "" when it does not fit.
const char* vp_settings_format_number(int32_t value, const char* prefix, const char* suffix, char* out, size_t cap) {
    char digits[10];
    const bool negative = (value < 0);
    const uint32_t magnitude = negative ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
    const size_t count = vp_u32_to_dec(magnitude, digits);
    const size_t head = strlen(prefix);
    const size_t tail = strlen(suffix);
    if(cap == 0U) return "";
    if(head + (negative ? 1U : 0U) + count + tail + 1U > cap) {
        out[0] = '\0';
        return out;
    }
    size_t at = 0;
    memcpy(&out[at], prefix, head);
    at += head;
    if(negative) out[at++] = '-';
    memcpy(&out[at], digits, count);
    at += count;
    memcpy(&out[at], suffix, tail);
    at += tail;
    out[at] = '\0';
    return out;
}
