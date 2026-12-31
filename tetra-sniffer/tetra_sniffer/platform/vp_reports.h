/**
 * vp_reports.h - finds and reads the reports of the card for "Read Reports"
 *
 * Layer: 1 (platform)
 * Main thread only, outside every lock: the card is slow. The names begin with the date, so their order is the order in time;
 * the reports of sessions without a clock come after them.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_reader.h"
#include "core/vp_sheet.h"
#include "platform/vp_csvlog_file.h"

#define REPORT_NAME_CHARS (CSVLOG_NAME_MAX + 16U)

typedef enum {
    VpReportNewest = 0,
    VpReportOlder, // than `name`
    VpReportNewer,
    VpReportSame, // `name` itself, read again
} VpReportPick;

typedef struct {
    char name[REPORT_NAME_CHARS]; // "" while there is no report
    uint16_t number; // 1 = the newest
    uint16_t count;
} VpReportPlace;

// Moves `place` to the report `pick`. False when there is none there; `place` then stays as it was, with a fresh count.
bool vp_reports_find(VpReportPlace* place, VpReportPick pick);

// Reads the report `name` into `reader`, and all of it as a page for a phone into `sheet` (NULL: none is wanted). False when the card does
// not give it (removed, or being written at this moment).
bool vp_reports_read(const char* name, VpReader* reader, VpSheet* sheet);

// The file `name` packed for a link into the `cap` bytes of `out` (core/vp_pack.h); when it does not fit, without its oldest rows. Returns the
// length, 0 when the heap or the card does not give it.
uint32_t vp_reports_pack(const char* name, char* out, uint32_t cap);
