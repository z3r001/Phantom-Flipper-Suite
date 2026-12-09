#include "platform/vp_csvlog_file.h"
#include "platform/vp_datadir.h"

#include <furi.h>
#include <furi_hal.h>
#include <stdio.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <string.h>

#include "core/vp_util.h"
#include "platform/vp_diag.h"
#include "platform/vp_sysinfo.h" // 2.0: vp_heap_allows

bool vp_csvlog_clock(VpDateTime* now) {
    DateTime raw;
    furi_hal_rtc_get_datetime(&raw);
    now->year = raw.year;
    now->month = raw.month;
    now->day = raw.day;
    now->hour = raw.hour;
    now->minute = raw.minute;
    now->second = raw.second;
    return vp_datetime_valid(now);
}

void vp_csvlog_file_begin(VpCsvLogFile* log, const VpDateTime* start, uint32_t random) {
    free(log->buffer);
    memset(log, 0, sizeof(*log));
    log->language = VP_LANGUAGE_DEFAULT;
    if((start != NULL) && vp_datetime_valid(start)) {
        // A valid date has these widths already; the remainders only tell the compiler so (the name always fits).
        snprintf(
            log->base,
            sizeof(log->base),
            "%04u-%02u-%02u_%02u-%02u-%02u",
            (unsigned)(start->year % 10000U),
            (unsigned)(start->month % 100U),
            (unsigned)(start->day % 100U),
            (unsigned)(start->hour % 100U),
            (unsigned)(start->minute % 100U),
            (unsigned)(start->second % 100U));
    } else {
        snprintf(log->base, sizeof(log->base), "session_%08lX", random); // never a made-up date
    }
}

// The file of the session: the first name of "base", "base_2" .. "base_99" that no file has. False when none is free.
static bool csvlog_pick_name(VpCsvLogFile* log, Storage* storage) {
    char path[sizeof(REPORT_DIR) + CSVLOG_NAME_MAX + 2U];
    for(uint32_t attempt = 1U; attempt <= CSVLOG_NAME_ATTEMPTS; attempt++) {
        if(attempt == 1U) {
            snprintf(log->name, sizeof(log->name), "%s%s", log->base, CSVLOG_NAME_EXT);
        } else {
            snprintf(log->name, sizeof(log->name), "%s_%lu%s", log->base, attempt, CSVLOG_NAME_EXT);
        }
        snprintf(path, sizeof(path), "%s/%s", REPORT_DIR, log->name);
        if(!storage_common_exists(storage, path)) return true;
    }
    log->name[0] = '\0';
    return false;
}

// Opens the file of the session for the next lines. The first time: a name no file has, the byte order mark and the header (a
// header the card refused is removed, never left as half a file). Later: the file this session wrote, cut back to the bytes it
// wrote when a write was cut short (a pulled card, a full card): no half line ever stays between two lines. Not inlined: its
// header buffer stays out of the frame of the flush (tests/check_stack_frames.py, frames <= 400 B on the radio thread).
static bool __attribute__((noinline)) csvlog_open(VpCsvLogFile* log, Storage* storage, File* file, char* path, size_t cap) {
    if(!log->created) {
        static const char bom[] = CSVLOG_BOM;
        char header[CSVLOG_HEADER_MAX]; // line 2, the header
        const size_t header_length = vp_csvlog_header(log->language, header, sizeof(header));
        if((header_length == 0U) || !csvlog_pick_name(log, storage)) return false;
        snprintf(path, cap, "%s/%s", REPORT_DIR, log->name);
        if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW)) return false; // never another file
        const bool bom_ok = (storage_file_write(file, bom, sizeof(bom) - 1U) == (sizeof(bom) - 1U));
        // 2.3: line 1, the note for an AI (CSVLOG_AI_NOTE), is copied from the app's assets instead of the image (1.4 KB of RAM); without
        // the asset (assets not unpacked) the report starts with the header, as before 2.2.
        const uint32_t note_length = bom_ok ? vp_asset_copy(storage, ASSET_REPORT_NOTE, file, ASSET_NOTE_MAX) : 0U;
        if(bom_ok && (note_length == 0U)) FURI_LOG_W(TAG, "Report: no note (%s)", ASSET_REPORT_NOTE);
        if(!bom_ok || (storage_file_write(file, header, header_length) != header_length)) {
            storage_file_close(file);
            (void)storage_simply_remove(storage, path); // the next write starts the file over (under a free name)
            return false;
        }
        log->created = true;
        log->bytes = (uint32_t)((sizeof(bom) - 1U) + note_length + header_length);
        return true;
    }
    snprintf(path, cap, "%s/%s", REPORT_DIR, log->name);
    if(!storage_file_open(file, path, FSAM_WRITE, FSOM_OPEN_APPEND)) return false;
    const uint64_t size = storage_file_size(file);
    if(size > log->bytes) {
        // The tail of a write that was cut: removed, the lines go on from the last whole line.
        if(!storage_file_seek(file, log->bytes, true) || !storage_file_truncate(file)) {
            storage_file_close(file);
            return false;
        }
    } else if(size < log->bytes) {
        log->bytes = (uint32_t)size; // shortened (or deleted and created again) by someone else: the lines go on after what is there
    }
    return true;
}

bool vp_csvlog_file_flush(VpCsvLogFile* log) {
    if((log->buffer == NULL) || (log->used == 0U) || !log->armed) return true; // 2.2: before the first alert the lines wait
    bool ok = false;
    vp_diag_enter(VpOpLog); // a crash inside the write switches the log off for the next runs (platform/vp_diag.h)
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    char path[sizeof(REPORT_DIR) + CSVLOG_NAME_MAX + 2U];
    if(vp_data_dir(storage) && storage_simply_mkdir(storage, REPORT_DIR) && csvlog_open(log, storage, file, path, sizeof(path))) {
        const size_t written = storage_file_write(file, log->buffer, log->used);
        ok = (written == log->used);
        if(ok) {
            log->bytes += (uint32_t)written;
        } else if(written > 0U) {
            // Half a line would stay: cut back now (or by the next write, if the card refuses this too).
            if(storage_file_seek(file, log->bytes, true)) (void)storage_file_truncate(file);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    vp_diag_leave(VpOpLog);

    if(ok) {
        log->written += log->waiting;
    } else {
        log->lost += log->waiting;
        FURI_LOG_W(TAG, "Session log: a write failed, %lu lines lost", (uint32_t)log->waiting);
    }
    log->failed = !ok;
    log->used = 0U;
    log->waiting = 0U;
    log->last_write_tick = furi_get_tick();
    return ok;
}

// The line of `row` formatted in place, after the waiting lines: at most CSVLOG_LINE_MAX bytes, never more than what is left.
static size_t csvlog_format(VpCsvLogFile* log, const VpLogRow* row) {
    const size_t room = CSVLOG_BUFFER - log->used;
    return vp_csvlog_line(log->language, row, &log->buffer[log->used], (room < CSVLOG_LINE_MAX) ? room : CSVLOG_LINE_MAX);
}

bool vp_csvlog_file_add(VpCsvLogFile* log, const VpLogRow* row, VpLanguage language) {
    if(!log->created && (log->used == 0U)) log->language = language; // the language of the file is the one of its first line
    if(log->buffer == NULL) {
        if(!vp_heap_allows(CSVLOG_BUFFER, "the session log")) { // 2.0: the line is lost (counted), the next one asks again
            log->lost++;
            return false;
        }
        log->buffer = malloc(CSVLOG_BUFFER); // Furi's malloc never returns NULL (see vp_storage.c)
        log->used = 0U;
        log->waiting = 0U;
        log->last_write_tick = furi_get_tick();
    }
    // Formatted where it will wait (no copy of the line on the radio thread's stack). A line that does not fit in what is left
    // writes the buffer to the card first and is formatted again; one that does not fit an empty buffer is lost (counted).
    size_t length = csvlog_format(log, row);
    if((length == 0U) && (log->used > 0U)) {
        if(!log->armed) return false; // 2.2: no alert yet: the first lines are kept, this one is dropped (not a failure of the card)
        (void)vp_csvlog_file_flush(log);
        length = csvlog_format(log, row);
    }
    if(length == 0U) {
        log->lost++;
        return false;
    }
    log->used += length;
    log->waiting++;
    return true;
}

void vp_csvlog_file_tick(VpCsvLogFile* log, uint32_t now) {
    if(log->armed && (log->buffer != NULL) && (log->used > 0U) && vp_ticks_elapsed(now, log->last_write_tick, furi_ms_to_ticks(CSVLOG_FLUSH_MS))) {
        (void)vp_csvlog_file_flush(log);
    }
}

void vp_csvlog_file_end(VpCsvLogFile* log) {
    (void)vp_csvlog_file_flush(log);
    free(log->buffer);
    log->buffer = NULL;
    log->used = 0U;
    log->waiting = 0U;
}

void vp_csvlog_file_arm(VpCsvLogFile* log) {
    log->armed = true;
}

void vp_csvlog_file_restart(VpCsvLogFile* log) {
    free(log->buffer);
    const VpLanguage language = log->language;
    char base[CSVLOG_BASE_MAX];
    memcpy(base, log->base, sizeof(base));
    memset(log, 0, sizeof(*log));
    memcpy(log->base, base, sizeof(base));
    log->language = language;
}

// A report of REPORT_DIR: a file ending in ".csv" or ".tmp" (any case).
static bool csvlog_is_report(const char* name, size_t len) {
    if(len < 5U) return false;
    char ext[5];
    for(size_t i = 0; i < 4U; i++) {
        const char c = name[len - 4U + i];
        ext[i] = ((c >= 'A') && (c <= 'Z')) ? (char)(c - 'A' + 'a') : c;
    }
    ext[4] = '\0';
    return (strcmp(ext, ".csv") == 0) || (strcmp(ext, ".tmp") == 0);
}

#define CLEAR_BATCH      8U // reports found per pass over the folder (2.2): a pass costs a full read of the folder, a batch spares most of them
#define CLEAR_NAME_CHARS (CSVLOG_NAME_MAX + 16U)

int32_t vp_csvlog_reports_clear(void) {
    int32_t cleared = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* dir = storage_file_alloc(storage);
    char(*names)[CLEAR_NAME_CHARS] = malloc(CLEAR_BATCH * CLEAR_NAME_CHARS); // on the heap for the work only (Furi's malloc never returns NULL)
    char path[sizeof(REPORT_DIR) + CLEAR_NAME_CHARS + 1U];
    // Up to CLEAR_BATCH reports are collected per pass, then the folder is closed and they are deleted (FatFs never deletes under an
    // open directory). A name that was cut (longer than the buffer) or a file the card refuses to delete ends the work: never an endless loop.
    while(cleared < INT32_MAX) {
        uint32_t found = 0U;
        if(storage_dir_open(dir, REPORT_DIR)) {
            FileInfo info;
            char name[CLEAR_NAME_CHARS];
            while((found < CLEAR_BATCH) && storage_dir_read(dir, &info, name, sizeof(name))) {
                const size_t len = strnlen(name, sizeof(name));
                if(!file_info_is_dir(&info) && (len < (sizeof(name) - 1U)) && csvlog_is_report(name, len)) memcpy(names[found++], name, len + 1U);
            }
        }
        storage_dir_close(dir); // also after a failed open (storage.h)
        bool refused = (found == 0U);
        for(uint32_t i = 0U; (i < found) && !refused; i++) {
            snprintf(path, sizeof(path), "%s/%s", REPORT_DIR, names[i]);
            if(!storage_simply_remove(storage, path) || storage_common_exists(storage, path)) {
                FURI_LOG_W(TAG, "Clear Reports: %s not deleted", names[i]);
                refused = true;
            } else {
                cleared++;
            }
        }
        if(refused) break;
    }
    free(names);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);
    FURI_LOG_I(TAG, "Clear Reports: %ld deleted", (long)cleared);
    return cleared;
}
