#include "core/vp_util.h"

int32_t vp_clamp_i32(int32_t value, int32_t low, int32_t high) {
    if(value < low) return low;
    if(value > high) return high;
    return value;
}

// Wraparound-safe: true when at least `duration` ticks passed since `start`.
const char VP_TAG[] = "LESniffer";

bool vp_ticks_elapsed(uint32_t now, uint32_t start, uint32_t duration) {
    return (uint32_t)(now - start) >= duration;
}

// Writes the decimal digits of `value` (no terminator). Returns the digit count.
size_t vp_u32_to_dec(uint32_t value, char* out) {
    char tmp[10];
    size_t n = 0;
    do {
        tmp[n++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while(value != 0U);
    for(size_t i = 0; i < n; i++) {
        out[i] = tmp[n - 1U - i];
    }
    return n;
}

