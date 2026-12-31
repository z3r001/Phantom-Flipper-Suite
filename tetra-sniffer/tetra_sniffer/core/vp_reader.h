/**
 * vp_reader.h - a report of the card in words: what "Read Reports" shows on the screen
 *
 * Layer: 0 (core, pure)
 * The file is read piece by piece, so a long report costs no more memory than a short one. Only the lines with a frequency AND a
 * duration count: the app writes one per transmission, when it ends. Calibrations, base stations, the header and the note are
 * passed over. The names of the events are not looked at: they are in the language the report was written in, while the columns
 * (core/vp_csvlog.h) are the same in all of them.
 * The newest READER_HITS transmissions are kept, all are counted.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_csvlog.h"
#include "core/vp_lang.h"

#define READER_HITS      24U // two lines each on the screen
#define READER_TEXT_MAX  1400U // the text of all of them in any language (checked by the tests)
#define READER_PIECE     512U // a sector of the card
#define READER_TITLE_MAX 32U // "25.12.2026 14:32"
#define READER_PLACE_MAX 25U
#define READER_STRONG_DBM (-65) // a level from here up is called strong
#define READER_MEDIUM_DBM (-85) // ... and from here up medium

typedef struct {
    uint32_t hz100; // the frequency in units of 100 Hz
    uint8_t channel; // of the PMR446 radio, 0 on every other frequency
    uint32_t start_s; // of the day, when it began (READER_NO_TIME without a clock)
    uint32_t seconds; // how long it was on the air
    int16_t peak_dbm;
    char place[READER_PLACE_MAX]; // "44.4353908,26.1090535" as the report has it, "" without a GPS
} VpReaderHit;
#define READER_NO_TIME UINT32_MAX

typedef struct {
    uint32_t count; // every transmission of the report
    VpReaderHit hits[READER_HITS]; // a ring: number n lies at n % READER_HITS
    char line[CSVLOG_LINE_MAX];
    uint16_t used;
    bool too_long; // the note of line 1: passed over up to its end
    char piece[READER_PIECE]; // where the caller reads the file into (not used here)
} VpReader;

// Starts with an empty report.
void vp_reader_begin(VpReader* reader);

// The next `len` bytes of the file, cut anywhere. A last line without its end is not counted: it was not finished.
void vp_reader_feed(VpReader* reader, const char* data, size_t len);

// The text for the screen, newest first, ASCII, two lines per transmission. "" never: a report without one says so.
// Returns its length; `cap` of READER_TEXT_MAX always holds it.
size_t vp_reader_text(const VpReader* reader, VpLanguage language, char* out, size_t cap);

// One transmission as a phone shows it (core/vp_sheet.h): an empty line in front, then "14:32:07 TETRA 381.2125 MHz", then how long and how
// strong, in words and in dBm, then the position when there is one. Returns its length; 128 bytes always hold it.
size_t vp_reader_hit(const VpReaderHit* hit, VpLanguage language, char* out, size_t cap);

// "2026-12-25_14-32-07.csv" as "25.12.2026 14:32"; any other name without its ending, cut to `cap`.
void vp_reader_title(const char* name, char* out, size_t cap);
