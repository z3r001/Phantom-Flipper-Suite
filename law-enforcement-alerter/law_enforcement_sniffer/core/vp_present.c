#include "core/vp_present.h"
#include "core/vp_util.h"

uint32_t vp_freq_whole_mhz(uint32_t hz) {
    return hz / 1000000UL;
}

// Fractional part in units of 10 Hz -> 5 digits (446.00625 MHz -> 00625).
uint32_t vp_freq_frac_5(uint32_t hz) {
    return (hz % 1000000UL) / 10UL;
}

// RSSI -> pixels, mapping -110 dBm .. high threshold onto 0 .. full_px. The span is kept
// at 10 dB or more so a very low threshold cannot divide by (almost) zero.
uint32_t vp_meter_px(int32_t rssi_dbm, int32_t high_dbm, uint32_t full_px) {
    const int32_t low = -110;
    int32_t top = high_dbm;
    if(top < (low + 10)) top = low + 10;
    const int32_t value = vp_clamp_i32(rssi_dbm, low, top);
    return ((uint32_t)(value - low) * full_px) / (uint32_t)(top - low);
}

