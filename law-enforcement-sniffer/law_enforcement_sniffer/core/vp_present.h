/**
 * vp_present.h - presentation arithmetic (frequency text, meter)
 *
 * Layer: 0 (core, pure)
 * Everything the screens compute that is not drawing: it can be tested without a canvas.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

// 446006250 Hz -> 446 (MHz part) and 00625 (5 digits, units of 10 Hz).
uint32_t vp_freq_whole_mhz(uint32_t hz);
uint32_t vp_freq_frac_5(uint32_t hz);

// RSSI -> pixels, mapping -110 dBm .. high threshold onto 0 .. full_px.
uint32_t vp_meter_px(int32_t rssi_dbm, int32_t high_dbm, uint32_t full_px);

