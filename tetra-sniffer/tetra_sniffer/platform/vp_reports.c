#include "platform/vp_reports.h"

#include <stdio.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_pack.h"
#include "platform/vp_datadir.h"
#include "platform/vp_sysinfo.h"

#define PACK_SPARE 400U

// Above 0 when the report `a` is newer than `b` ("" is older than any). The names begin with the date; a session without a clock is
// named by a number, its time is unknown, so it comes after every dated one.
static int report_order(const char* a, const char* b) {
    const bool a_dated = (a[0] >= '0') && (a[0] <= '9');
    const bool b_dated = (b[0] >= '0') && (b[0] <= '9');
    if(a_dated != b_dated) return a_dated ? 1 : -1;
    return strcmp(a, b);
}

bool vp_reports_find(VpReportPlace* place, VpReportPick pick) {
    char best[REPORT_NAME_CHARS] = "";
    uint16_t count = 0U;
    uint16_t newer = 0U; // than the one in `place`
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* dir = storage_file_alloc(storage);
    if(storage_dir_open(dir, REPORT_DIR)) {
        FileInfo info;
        char name[REPORT_NAME_CHARS];
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            const size_t len = strnlen(name, sizeof(name));
            if(file_info_is_dir(&info) || (len >= (sizeof(name) - 1U)) || !vp_csvlog_is_report(name, len) || ((name[len - 1U] | 0x20) == 'p')) continue; // ".tmp"
            count++;
            const int order = report_order(name, place->name);
            if(order > 0) newer++;
            if((pick == VpReportOlder) && (order >= 0)) continue;
            if((pick == VpReportNewer) && (order <= 0)) continue;
            const int against = report_order(name, best);
            if((best[0] == '\0') || ((pick == VpReportNewer) ? (against < 0) : (against > 0))) memcpy(best, name, len + 1U);
        }
    }
    storage_dir_close(dir); // also after a failed open (storage.h)
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    place->count = count;
    if(best[0] == '\0') return false;
    memcpy(place->name, best, sizeof(best));
    place->number = (pick == VpReportNewest) ? 1U : (pick == VpReportOlder) ? (uint16_t)(newer + 2U) : newer;
    return true;
}

// The bytes of the report `name`, a sector at a time, for `take`.
typedef void (*ReportsTake)(void* context, const char* data, size_t len);
static bool reports_pass(const char* name, char* piece, ReportsTake take, void* context) {
    char path[sizeof(REPORT_DIR) + REPORT_NAME_CHARS + 1U];
    snprintf(path, sizeof(path), "%s/%s", REPORT_DIR, name);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    const bool opened = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    size_t got;
    while(opened && ((got = storage_file_read(file, piece, READER_PIECE)) > 0U)) take(context, piece, got);
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return opened;
}

typedef struct {
    VpReader* reader;
    VpSheet* sheet;
} ReadContext;

static void read_take(void* context, const char* data, size_t len) {
    const ReadContext* read = context;
    vp_reader_feed(read->reader, data, len);
    if(read->sheet != NULL) vp_sheet_take(read->sheet, read->reader);
}

bool vp_reports_read(const char* name, VpReader* reader, VpSheet* sheet) {
    ReadContext context = {.reader = reader, .sheet = sheet};
    vp_reader_begin(reader);
    return reports_pass(name, reader->piece, read_take, &context);
}

typedef struct {
    VpPack pack;
    char piece[READER_PIECE];
} PackWork;

static void pack_take(void* context, const char* data, size_t len) {
    vp_pack_feed(context, data, len);
}

uint32_t vp_reports_pack(const char* name, char* out, uint32_t cap) {
    if(!vp_heap_allows(sizeof(PackWork), "the NFC tag")) return 0U;
    PackWork* work = malloc(sizeof(PackWork)); // for this call only
    uint32_t skip = 0U;
    vp_pack_begin(&work->pack, NULL, 0U, name, 0U, 0U); // how much is it?
    bool read = reports_pass(name, work->piece, pack_take, &work->pack);
    if(read && (work->pack.at > cap)) { // the oldest rows go; a little more than needed, the first one that stays has all its columns
        vp_pack_begin(&work->pack, NULL, 0U, name, 0U, (work->pack.at - cap) + PACK_SPARE);
        read = reports_pass(name, work->piece, pack_take, &work->pack);
        skip = work->pack.fit;
    }
    if(read) {
        vp_pack_begin(&work->pack, out, cap, name, skip, 0U);
        read = reports_pass(name, work->piece, pack_take, &work->pack);
    }
    const uint32_t len = (read && (work->pack.at <= cap)) ? work->pack.at : 0U;
    free(work);
    return len;
}
