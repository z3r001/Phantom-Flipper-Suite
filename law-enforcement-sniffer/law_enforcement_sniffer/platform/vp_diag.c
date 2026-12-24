#include "platform/vp_diag.h"
#include "platform/vp_datadir.h"

#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

#include "core/vp_trace.h"

// 2.1: one format for the two safe-mode lines (the image is 74 KB-tight): "<why>, switched off: <what> (delete ... to re-enable)"
#define DIAG_SAFE_LINE "%s, switched off: %s (delete " DIAG_PATH " to re-enable)"

typedef struct {
    FuriMutex* lock; // the leaf mutex of this module (see vp_diag.h)
    VpBreadcrumb crumb;
    bool open;
    Storage* trace_storage; // the storage record, kept open while the trace file is open
    File* trace_file; // NULL: no trace (2.0: switched off in the settings, the default; or it could not be opened, or a write failed)
    VpTrace trace;
    bool crash_trace_kept; // vp_diag_open() kept the trace of a run that died (the first trace of this run says so)
    // Copies for the readers (atomic, written under the lock): the radio asks for the switched-off features in every pass and the main
    // thread in every tick, and the lock is held across writes to the card.
    uint8_t quarantine;
    bool tracing;
} Diag;

static Diag diag;

// Under the lock (or before any other thread exists): what the readers see from now on.
static void diag_publish(void) {
    __atomic_store_n(&diag.quarantine, diag.crumb.quarantine, __ATOMIC_RELEASE);
    __atomic_store_n(&diag.tracing, diag.trace_file != NULL, __ATOMIC_RELEASE);
}

// The breadcrumb file; false when it does not exist or is not a valid line of this version (then it is ignored, never guessed).
static bool diag_read(VpBreadcrumb* out) {
    bool valid = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, DIAG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char text[VP_BREADCRUMB_LINE_MAX + 1U]; // one byte more than a valid file: a longer file must not look valid
        const size_t got = storage_file_read(file, text, sizeof(text));
        valid = (got > 0U) && vp_breadcrumb_parse(text, got, out);
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return valid;
}

// Best effort: a failure only costs the crash information of this one run.
static void diag_write(const VpBreadcrumb* crumb) {
    char line[VP_BREADCRUMB_LINE_MAX];
    const size_t length = vp_breadcrumb_format(crumb, line, sizeof(line));
    if(length == 0U) return;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(vp_data_file_open(storage, file, DIAG_PATH, FSOM_CREATE_ALWAYS, NULL)) {
        if(storage_file_write(file, line, length) != length) FURI_LOG_W(TAG, "Breadcrumb: short write");
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

// ---- the run trace (every function below runs with `lock` held, except trace_begin, which runs in the main thread while no
// worker exists) ----

// Switches the trace off for the rest of the run. `discard`: the file is removed (a failed trace must not look like a crash at
// the next start); a clean end passes false because it renames the file itself.
static void trace_off(bool discard) {
    if(diag.trace_file != NULL) {
        storage_file_close(diag.trace_file);
        storage_file_free(diag.trace_file);
        diag.trace_file = NULL;
        if(discard) (void)storage_simply_remove(diag.trace_storage, TRACE_PATH);
    }
    if(diag.trace_storage != NULL) {
        furi_record_close(RECORD_STORAGE);
        diag.trace_storage = NULL;
    }
}

// One line, written and flushed before the caller goes on. A failure ends the trace, never the run.
static void trace_line(const char* text) {
    if(diag.trace_file == NULL) return;
    char line[VP_TRACE_LINE_MAX];
    const size_t length =
        vp_trace_next_line(&diag.trace, furi_get_tick(), (uint32_t)memmgr_get_free_heap(), text, line, sizeof(line));
    if(length == 0U) return; // the trace is full
    if(storage_file_write(diag.trace_file, line, length) != length || !storage_file_sync(diag.trace_file)) {
        FURI_LOG_W(TAG, "Trace: a write failed, the trace is off for the rest of this run");
        trace_off(true);
        diag_publish();
    }
}

// A trace.txt that is still there belongs to a run that never closed it: that run died. Its trace is kept as crash_trace.txt
// (the rename replaces an older one), whether this run traces or not; then, when `open_new`, the trace of this run is opened
// (2.0: only when the debug trace is switched on; off, no file and no buffer of the storage service is held). Returns true when a
// crashed run's trace was kept.
static bool trace_begin(bool open_new) {
    bool kept = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(storage_common_exists(storage, TRACE_PATH)) {
        kept = (storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH) == FSE_OK);
        FURI_LOG_W(TAG, "The previous run left a trace: %s", kept ? "kept as " CRASH_TRACE_PATH : "it could not be kept");
    }
    if(open_new) {
        File* file = storage_file_alloc(storage);
        if(vp_data_file_open(storage, file, TRACE_PATH, FSOM_CREATE_ALWAYS, NULL)) {
            diag.trace_file = file;
            diag.trace_storage = storage; // the record stays open until trace_off()
            return kept;
        }
        storage_file_free(file);
    }
    furi_record_close(RECORD_STORAGE);
    return kept;
}

// A clean end (or the trace switched off in the settings): the last line, then the file becomes last_trace.txt. When the rename
// fails the file is removed, so that the next start does not take a clean run for a crash.
static void trace_end(const char* last_line) {
    if(diag.trace_file == NULL) return; // no trace in this run
    trace_line(last_line);
    if(diag.trace_file == NULL) return; // trace_line() may have switched the trace off: nothing is left open
    storage_file_close(diag.trace_file);
    storage_file_free(diag.trace_file);
    diag.trace_file = NULL;
    if(storage_common_rename(diag.trace_storage, TRACE_PATH, LAST_TRACE_PATH) != FSE_OK) {
        (void)storage_simply_remove(diag.trace_storage, TRACE_PATH);
    }
    trace_off(false);
}

void vp_diag_open(void) {
    memset(&diag, 0, sizeof(diag));
    diag.lock = furi_mutex_alloc(FuriMutexTypeNormal);

    VpBreadcrumb previous = {0};
    const bool found = diag_read(&previous);
    VpBreadcrumb now = vp_breadcrumb_recover(previous); // all zeros stay zeros: no file = nothing to recover
    if(found && (previous.active != 0U)) {
        char ops[64];
        (void)vp_ops_text(previous.active, ops, sizeof(ops));
        FURI_LOG_W(TAG, "The previous run did not finish (in flight: %s); crash #%u", ops, (unsigned)now.crashes);
        if(now.quarantine != 0U) { // a crash in the start or in the exit is only recorded: nothing is off, so nothing to announce
            (void)vp_ops_text(now.quarantine, ops, sizeof(ops));
            FURI_LOG_W(TAG, DIAG_SAFE_LINE, "Safe mode", ops);
        }
    } else if(now.quarantine != 0U) {
        char ops[64];
        (void)vp_ops_text(now.quarantine, ops, sizeof(ops));
        FURI_LOG_W(TAG, DIAG_SAFE_LINE, "Safe mode from an earlier crash", ops);
    }

    diag.crumb = vp_breadcrumb_enter(now, VpOpBoot);
    diag.open = true;
    diag_write(&diag.crumb);

    diag.crash_trace_kept = trace_begin(false); // a trace.txt that a dead run left is kept as crash_trace.txt, trace on or off
    diag_publish();
}

void vp_diag_start_trace(bool on) {
    if(!diag.open || !on) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    if(diag.trace_file == NULL) {
        (void)trace_begin(true);
        trace_line(APP_NAME_ASCII " " APP_VERSION_FULL); // the codes: platform/vp_diag.h; the LAST line is the last point reached
        if(diag.crash_trace_kept) trace_line("PREV CRASH");
    }
    diag_publish();
    furi_mutex_release(diag.lock);
}

void vp_diag_close(void) {
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    diag.crumb.active = 0U; // a clean end: the next start finds nothing in flight
    diag_write(&diag.crumb);
    trace_end("END");
    diag.crumb.quarantine = 0U; // closed: the readers answer as before vp_diag_open()
    diag_publish();
    diag.open = false;
    furi_mutex_release(diag.lock);
    furi_mutex_free(diag.lock);
    diag.lock = NULL;
}

void vp_diag_stage(const char* text) {
    FURI_LOG_I(TAG, "%s", text);
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    trace_line(text);
    furi_mutex_release(diag.lock);
}

void vp_diag_log_stack(const char* place) {
    const unsigned long free_bytes = (unsigned long)furi_thread_get_stack_space(furi_thread_get_current_id());
    FURI_LOG_I(TAG, "%s %lu", place, free_bytes);
    if(!diag.open) return;
    char text[32];
    (void)snprintf(text, sizeof(text), "%s %lu", place, free_bytes);
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    trace_line(text);
    furi_mutex_release(diag.lock);
}

void vp_diag_set_trace_enabled(bool enabled) {
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    if(enabled && (diag.trace_file == NULL)) {
        // 2.0: switched on in the settings: a new trace.txt from here (nothing of this run is left over at this point)
        (void)trace_begin(true);
        trace_line(APP_NAME_ASCII " " APP_VERSION_FULL " TRACE ON");
    } else if(!enabled && (diag.trace_file != NULL)) {
        // switched off: closed like a clean end (last_trace.txt), so the next start does not take it for a crash; the file and the
        // buffers of the storage service are freed
        trace_end("TRACE OFF");
    }
    diag_publish();
    furi_mutex_release(diag.lock);
}

bool vp_diag_trace_enabled(void) {
    return __atomic_load_n(&diag.tracing, __ATOMIC_ACQUIRE);
}

static void diag_change(VpOp op, bool entering) {
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    const VpBreadcrumb next = entering ? vp_breadcrumb_enter(diag.crumb, op) : vp_breadcrumb_leave(diag.crumb, op);
    if(next.active != diag.crumb.active) {
        diag.crumb = next;
        diag_write(&diag.crumb);
        char text[32];
        (void)snprintf(text, sizeof(text), "OP%c %s", entering ? '+' : '-', vp_op_name((uint8_t)op));
        trace_line(text);
    }
    furi_mutex_release(diag.lock);
}

void vp_diag_enter(VpOp op) {
    diag_change(op, true);
}

void vp_diag_leave(VpOp op) {
    diag_change(op, false);
}

bool vp_diag_quarantined(VpOp op) {
    const VpBreadcrumb crumb = {.quarantine = __atomic_load_n(&diag.quarantine, __ATOMIC_ACQUIRE)};
    return vp_quarantined(&crumb, op);
}

bool vp_diag_safe_mode(void) {
    return __atomic_load_n(&diag.quarantine, __ATOMIC_ACQUIRE) != 0U;
}

void vp_diag_clear_safe_mode(void) {
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    diag.crumb = vp_breadcrumb_cleared(diag.crumb);
    diag_write(&diag.crumb);
    trace_line("SAFE 0"); // cleared from the settings, lastrun.txt rewritten
    diag_publish();
    furi_mutex_release(diag.lock);
}
