/**
 * vp_cfgtext.h - text format of uplink.cfg (formatter and tolerant parser)
 *
 * Layer: 0 (core, pure)
 * No file access here: the functions work on a memory buffer; vp_storage.c does the I/O.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_channels.h"

typedef struct {
    bool header_ok;
    uint32_t accepted;
    uint32_t skipped;
} ConfigParseResult;

// Returns the number of bytes written (not NUL terminated) or 0 when `cap` is too small.
size_t vp_config_format(const FrequencyList* list, char* buf, size_t cap);

// Parses a config file image. The list is rebuilt from scratch. A file without the magic line
// is rejected as a whole; afterwards every bad line (not a number, off the 25 kHz grid, out of
// range, duplicate, list full) is skipped and counted.
ConfigParseResult vp_config_parse(const char* buf, size_t len, FrequencyList* list);
