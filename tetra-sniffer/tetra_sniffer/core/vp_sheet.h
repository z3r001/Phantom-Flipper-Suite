/**
 * vp_sheet.h - a whole report as a page of text for a phone: what the NFC tag of "Read Reports" carries
 *
 * Layer: 0 (core, pure)
 * The screen shows the last READER_HITS transmissions, the page as many as its memory holds, the newest first here too. The file is read
 * once, from its beginning: every new transmission is written in front of the ones before it, so the page fills from its end
 * towards its start, and the oldest ones make room when it is full. How many were left out is the last line.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "core/vp_lang.h"
#include "core/vp_reader.h"

#define SHEET_HEAD_MAX 128U // the first lines: the app, the date, the file, how many
#define SHEET_FOOT_MAX 16U // "\n... +4294967295"
#define SHEET_HIT_MAX  128U // one transmission in the longest language, with its position
#define SHEET_MIN      512U // no page smaller than this

typedef struct {
    char* text;
    uint32_t cap;
    uint32_t low; // the transmissions lie at text[low .. high)
    uint32_t high;
    uint32_t seen; // of the reader's count
    uint32_t kept;
    VpLanguage language;
} VpSheet;

// An empty page in the `cap` bytes of `text` (SHEET_MIN at least).
void vp_sheet_begin(VpSheet* sheet, char* text, uint32_t cap, VpLanguage language);

// Takes the transmissions `reader` has found since the last call. Called after every READER_PIECE of the file: no more than READER_HITS
// complete lines of the app fit into one.
void vp_sheet_take(VpSheet* sheet, const VpReader* reader);

// Puts the first lines in front (the report is the file `name`) and closes the text up. Returns its length, without a NUL.
uint32_t vp_sheet_end(VpSheet* sheet, const VpReader* reader, const char* name);
