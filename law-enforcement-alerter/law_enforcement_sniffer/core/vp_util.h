/**
 * vp_util.h - integer helpers shared by every layer
 *
 * Layer: 0 (core, pure)
 * Clamping, wrap-safe tick arithmetic and decimal formatting. No allocation, no Furi.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VP_ARRAY_LEN(array) (sizeof(array) / sizeof((array)[0]))

int32_t vp_clamp_i32(int32_t value, int32_t low, int32_t high);

// Wraparound-safe: true when at least `duration` ticks passed since `start`.
bool vp_ticks_elapsed(uint32_t now, uint32_t start, uint32_t duration);

// Writes the decimal digits of `value` (no terminator). `out` must hold 10 bytes.
// Returns the digit count.
size_t vp_u32_to_dec(uint32_t value, char* out);
