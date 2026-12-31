#include "core/vp_sheet.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_config.h"

void vp_sheet_begin(VpSheet* sheet, char* text, uint32_t cap, VpLanguage language) {
    *sheet = (VpSheet){.text = text, .cap = cap, .low = cap, .high = cap, .language = language};
}

// Takes the oldest transmissions off the end until `need` bytes are free, then moves the rest there. A quarter of the page more goes with
// them, so a report of thousands of lines does not move the page once per line.
static void sheet_make_room(VpSheet* sheet, uint32_t need) {
    const uint32_t want = need + (sheet->cap / 4U);
    while((sheet->kept > 0U) && ((sheet->low - SHEET_HEAD_MAX) + (sheet->cap - sheet->high) < want)) {
        sheet->high--; // its last line end
        do sheet->high--;
        while((sheet->high > sheet->low) && !((sheet->text[sheet->high] == '\n') && (sheet->text[sheet->high + 1U] == '\n')));
        if(sheet->high > sheet->low) sheet->high++; // the line end of the one before it stays
        sheet->kept--;
    }
    const uint32_t len = sheet->high - sheet->low;
    memmove(&sheet->text[sheet->cap - len], &sheet->text[sheet->low], len);
    sheet->high = sheet->cap;
    sheet->low = sheet->cap - len;
}

void vp_sheet_take(VpSheet* sheet, const VpReader* reader) {
    if(reader->count - sheet->seen > READER_HITS) sheet->seen = reader->count - READER_HITS; // not a file of this app
    for(; sheet->seen < reader->count; sheet->seen++) {
        char text[SHEET_HIT_MAX];
        const uint32_t len = (uint32_t)vp_reader_hit(&reader->hits[sheet->seen % READER_HITS], sheet->language, text, sizeof(text));
        if(sheet->low < SHEET_HEAD_MAX + len) sheet_make_room(sheet, len);
        sheet->low -= len;
        memcpy(&sheet->text[sheet->low], text, len);
        sheet->kept++;
    }
}

uint32_t vp_sheet_end(VpSheet* sheet, const VpReader* reader, const char* name) {
    const uint32_t left_out = reader->count - sheet->kept;
    if((left_out > 0U) && ((sheet->low - SHEET_HEAD_MAX) + (sheet->cap - sheet->high) < SHEET_FOOT_MAX)) sheet_make_room(sheet, SHEET_FOOT_MAX);
    char title[READER_TITLE_MAX];
    vp_reader_title(name, title, sizeof(title));
    char head[SHEET_HEAD_MAX];
    snprintf(head, sizeof(head), "TETRA Sniffer\n%s\n%.40s\n%s: %" PRIu32 "\n", title, name, vp_str(sheet->language, VpStrHits), reader->count);
    const uint32_t head_len = (uint32_t)strlen(head);
    const uint32_t len = sheet->high - sheet->low;
    memcpy(sheet->text, head, head_len);
    memmove(&sheet->text[head_len], &sheet->text[sheet->low], len);
    uint32_t at = head_len + len;
    if(reader->count > sheet->kept) {
        char foot[SHEET_FOOT_MAX + 1U];
        const uint32_t foot_len = (uint32_t)snprintf(foot, sizeof(foot), "\n... +%" PRIu32, reader->count - sheet->kept);
        memcpy(&sheet->text[at], foot, foot_len);
        at += foot_len;
    }
    return at;
}
