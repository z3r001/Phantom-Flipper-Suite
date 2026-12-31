#include "core/vp_pack.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define NOTE_HASH 0x284D2454U // FNV-1a of line 1 as the app writes it, without its line end (checked by the tests)

static void pack_put(VpPack* pack, char c) {
    if((pack->out != NULL) && (pack->at < pack->cap)) pack->out[pack->at] = c;
    pack->at++;
}

static void pack_byte(VpPack* pack, char c) {
    static const char hex[] = "0123456789ABCDEF";
    const bool plain = ((c >= '0') && (c <= '9')) || ((c >= 'a') && (c <= 'z')) || ((c >= 'A') && (c <= 'Z')) || ((c != '\0') && (strchr("-._:()/", c) != NULL));
    if(plain) {
        pack_put(pack, c);
    } else if(c == ' ') {
        pack_put(pack, '+');
    } else {
        pack_put(pack, '%');
        pack_put(pack, hex[(uint8_t)c >> 4]);
        pack_put(pack, hex[(uint8_t)c & 0x0FU]);
    }
}

static void pack_bytes(VpPack* pack, const char* text, size_t len) {
    for(size_t i = 0U; i < len; i++) pack_byte(pack, text[i]);
}

void vp_pack_begin(VpPack* pack, char* out, uint32_t cap, const char* name, uint32_t skip, uint32_t want) {
    memset(pack, 0, sizeof(*pack));
    pack->out = out;
    pack->cap = cap;
    pack->skip = skip;
    pack->want = want;
    pack->hash = 0x811C9DC5U;
    char count[12];
    snprintf(count, sizeof(count), "%" PRIu32, skip);
    pack_bytes(pack, name, strlen(name));
    pack_put(pack, '~');
    pack_bytes(pack, count, strlen(count));
    pack_put(pack, '~');
    pack->first_at = pack->at;
}

// The length of the column at `text`: up to the next comma, the last one up to the end.
static size_t column_len(const char* text, uint32_t column) {
    return (column + 1U < CSVLOG_COLUMNS) ? strcspn(text, ",") : strlen(text);
}

static void pack_row(VpPack* pack) {
    uint32_t commas = 0U;
    for(const char* p = pack->line; *p != '\0'; p++) commas += (*p == ',') ? 1U : 0U;
    if(commas < CSVLOG_COLUMNS - 1U) { // not a row of the app: as it is, and the next one is compared with the one before it
        pack_put(pack, '*');
        pack_bytes(pack, pack->line, strlen(pack->line));
        return;
    }
    const char* now = pack->line;
    const char* before = pack->last;
    uint32_t owed = 0U; // commas not written yet: they are only needed when something follows
    for(uint32_t column = 0U; column < CSVLOG_COLUMNS; column++) {
        const size_t len = column_len(now, column);
        const size_t old = column_len(before, column);
        if((len != old) || (memcmp(now, before, len) != 0)) {
            for(; owed > 0U; owed--) pack_put(pack, ',');
            if(len == 0U) pack_put(pack, '!');
            pack_bytes(pack, now, len);
        }
        owed++;
        now += len + ((now[len] == ',') ? 1U : 0U);
        before += old + ((before[old] == ',') ? 1U : 0U);
    }
    memcpy(pack->last, pack->line, sizeof(pack->last));
}

static void pack_line_end(VpPack* pack) {
    if((pack->used > 0U) && (pack->line[pack->used - 1U] == '\r')) pack->used--;
    pack->line[pack->used] = '\0';
    if(pack->line_no == 1U) {
        char header[CSVLOG_LINE_MAX];
        size_t len = vp_csvlog_header(VpLanguageEn, header, sizeof(header));
        while((len > 0U) && ((header[len - 1U] == '\r') || (header[len - 1U] == '\n'))) len--;
        if((len == pack->used) && (memcmp(header, pack->line, len) == 0)) {
            pack_put(pack, '!');
        } else {
            pack_bytes(pack, pack->line, pack->used);
        }
    } else if(pack->lost) {
        pack->rows++; // counted, or the rows after it would be the wrong ones
    } else {
        const uint32_t start = pack->at;
        if(pack->rows >= pack->skip) {
            pack_put(pack, '~');
            pack_row(pack);
            if((pack->out != NULL) && (pack->at > pack->cap)) pack->at = start; // never half a row
        }
        pack->rows++;
        if((pack->want > 0U) && (pack->fit == 0U) && (pack->at - pack->first_at >= pack->want)) pack->fit = pack->rows;
    }
}

void vp_pack_feed(VpPack* pack, const char* data, size_t len) {
    for(size_t i = 0U; i < len; i++) {
        const char c = data[i];
        if(c == '\n') {
            if(pack->line_no == 0U) {
                if(pack->hash == NOTE_HASH) {
                    pack->at = pack->first_at;
                    pack_put(pack, '!');
                }
                pack_put(pack, '~');
            } else {
                pack_line_end(pack);
            }
            pack->line_no++;
            pack->used = 0U;
            pack->lost = false;
        } else if(pack->line_no == 0U) { // longer than any buffer: written as it comes
            if(c == '\r') continue;
            pack->hash = (pack->hash ^ (uint8_t)c) * 0x01000193U;
            pack_byte(pack, c);
        } else if(pack->used < (sizeof(pack->line) - 1U)) {
            pack->line[pack->used++] = c;
        } else {
            pack->lost = true;
        }
    }
}
