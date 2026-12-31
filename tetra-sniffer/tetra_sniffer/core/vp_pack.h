/**
 * vp_pack.h - a report file written into the link of the NFC tag, so that the phone gets the file itself
 *
 * Layer: 0 (core, pure)
 * The page behind the link (docs/report/report.js of the project) puts the file together again, byte for byte. What a tag can hold is little,
 * so nothing is said twice: line 1 and the header are the same in every report of the app and shrink to a "!", and a column that is the
 * same as in the row above is left empty.
 *
 *   <name>~<rows left out>~<line 1>~<header>~<row>~<row> ...
 *   a row: its columns with commas between them; empty = as in the row above; "!" = empty in the file; the last ones may be missing
 *   a row that does not have CSVLOG_COLUMNS columns: "*" and the whole of it
 *   a space is "+"; letters, digits and - . _ : ( ) / stay; every other byte is %XX
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_csvlog.h"

typedef struct {
    char* out; // NULL: only counts
    uint32_t cap;
    uint32_t at; // bytes written, or needed
    uint32_t skip; // so many rows are left out, from the first one on
    uint32_t want; // the bytes that have to go ...
    uint32_t fit; // ... and how many rows that takes
    uint32_t rows; // whole ones so far
    uint32_t line_no;
    uint32_t hash; // of line 1 so far
    uint32_t first_at; // where line 1 begins
    uint16_t used;
    bool lost; // a row longer than any of the app: left out
    char line[CSVLOG_LINE_MAX];
    char last[CSVLOG_LINE_MAX]; // the row before
} VpPack;

// Begins the file `name`. `out` NULL counts what it takes; `want` > 0 then also finds how many of the oldest rows have to go for that
// many bytes (`fit`). Written with that number as `skip`.
void vp_pack_begin(VpPack* pack, char* out, uint32_t cap, const char* name, uint32_t skip, uint32_t want);

// The next bytes of the file, cut anywhere. A last row without its end is not there yet.
void vp_pack_feed(VpPack* pack, const char* data, size_t len);
