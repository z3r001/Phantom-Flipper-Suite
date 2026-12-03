/**
 * vp_settings_text.h - the numbers of the settings screen as text (2.1: taken out of core/vp_settings_rows.c, which had no room)
 *
 * Layer: 0 (core, pure)
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

// `prefix` + the decimal value (a minus sign for a negative one) + `suffix` into `out`; "" when it does not fit.
const char* vp_settings_format_number(int32_t value, const char* prefix, const char* suffix, char* out, size_t cap);
