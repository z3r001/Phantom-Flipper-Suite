#include "platform/vp_melody_store.h"
#include "platform/vp_datadir.h"

#include <furi.h>
#include <stdio.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_melody.h"
#include "core/vp_melody_fmf.h"
#include "platform/vp_sound.h"
#include "platform/vp_state.h"
#include "platform/vp_sysinfo.h"

// A name read from the folder: longer than any valid name, so a longer one (cut by storage_dir_read) is still recognised as too long.
#define DIR_NAME_CHARS 64U
// 2.2: the full path of a file or a folder on the card: MELODY_DIR, "/", the path relative to it.
#define PATH_CHARS (sizeof(MELODY_DIR) + 1U + MELODY_PATH_CHARS)

// 2.2: one entry of a folder: "..", a subfolder or a file (VpMelodyEntry), and its name.
typedef struct {
    uint8_t kind;
    char name[MELODY_NAME_CHARS];
} Entry;

// What one pass over a folder finds out. `count`, `rank` and `current_found` are all the row shows of the folder, and they are known for
// the neighbours of `current` too (one place before, one after): a step from file to file needs no second pass.
typedef struct {
    uint32_t count; // the entries of the folder ("..", the folders, the valid .csv and .fmf files; not capped)
    uint32_t files; // ... of them the files: they sort last
    uint32_t rank; // the entries that sort before `current`
    bool current_found;
    Entry first; // the first entry (kind None for an empty folder)
    Entry first_real; // the first entry that is not ".." (a folder or a file)
    Entry first_file; // the first file
    Entry prev; // the last entry before `current` (kind None when there is none)
    Entry next; // the first entry after it (kind None when there is none)
} FolderScan;

// The order of the row: ".." first, then the folders, then the files, each group by the bytes of the names.
static int entry_order(uint8_t kind_a, const char* name_a, const Entry* b) {
    if(kind_a != b->kind) return (kind_a < b->kind) ? -1 : 1;
    return strcmp(name_a, b->name);
}

static void entry_set(Entry* out, uint8_t kind, const char* name) {
    out->kind = kind;
    strncpy(out->name, name, sizeof(out->name) - 1U);
    out->name[sizeof(out->name) - 1U] = '\0';
}

// The card path of `relative` (a folder or a file under MELODY_DIR; "" = MELODY_DIR itself).
static void card_path(const char* relative, char* out, size_t cap) {
    snprintf(out, cap, "%s%s%s", MELODY_DIR, (relative[0] != '\0') ? "/" : "", relative);
}

// One entry seen by the scan: counted, and kept when it is the first one or a neighbour of `current`.
static void scan_take(FolderScan* scan, uint8_t kind, const char* name, const Entry* current) {
    scan->count++;
    if(kind == MelodyEntryFile) scan->files++;
    if((scan->first.kind == MelodyEntryNone) || (entry_order(kind, name, &scan->first) < 0)) entry_set(&scan->first, kind, name);
    if((kind != MelodyEntryUp) && ((scan->first_real.kind == MelodyEntryNone) || (entry_order(kind, name, &scan->first_real) < 0))) {
        entry_set(&scan->first_real, kind, name);
    }
    if((kind == MelodyEntryFile) && ((scan->first_file.kind == MelodyEntryNone) || (entry_order(kind, name, &scan->first_file) < 0))) {
        entry_set(&scan->first_file, kind, name);
    }
    if(current->kind == MelodyEntryNone) return;
    const int order = entry_order(kind, name, current);
    if(order == 0) {
        scan->current_found = true;
    } else if(order < 0) {
        scan->rank++;
        if((scan->prev.kind == MelodyEntryNone) || (entry_order(kind, name, &scan->prev) > 0)) entry_set(&scan->prev, kind, name);
    } else if((scan->next.kind == MelodyEntryNone) || (entry_order(kind, name, &scan->next) < 0)) {
        entry_set(&scan->next, kind, name);
    }
}

// One pass over the folder `dir` around `current` (kind None = no entry yet). A folder deeper than MELODY_DEPTH_MAX, a name that is not
// valid, a path that would not fit custom_file and every other file are skipped. False when the folder cannot be opened.
static bool folder_scan(Storage* storage, const char* dir, const Entry* current, FolderScan* scan) {
    memset(scan, 0, sizeof(*scan));
    char path[PATH_CHARS];
    card_path(dir, path, sizeof(path));
    File* folder = storage_file_alloc(storage);
    const bool opened = storage_dir_open(folder, path);
    if(opened) {
        if(dir[0] != '\0') scan_take(scan, MelodyEntryUp, "..", current);
        const bool folders_allowed = vp_melody_dir_depth(dir) < MELODY_DEPTH_MAX;
        const size_t used = strlen(dir) + ((dir[0] != '\0') ? 1U : 0U); // 2.2: no underflow when the folder path itself fills custom_file
        const size_t room = (used < MELODY_PATH_CHARS - 1U) ? (MELODY_PATH_CHARS - 1U - used) : 0U; // what is left of custom_file
        FileInfo info;
        char name[DIR_NAME_CHARS];
        while(storage_dir_read(folder, &info, name, sizeof(name))) {
            const size_t len = strnlen(name, sizeof(name));
            if(file_info_is_dir(&info)) { // a folder only when a shortest file name (5) still fits behind it and its "/"
                if(folders_allowed && (len + 6U <= room) && vp_melody_dir_ok(name, len)) scan_take(scan, MelodyEntryFolder, name, current);
            } else if((len <= room) && vp_melody_name_ok(name, len)) {
                scan_take(scan, MelodyEntryFile, name, current);
            }
        }
    }
    storage_dir_close(folder); // also after a failed open (storage.h)
    storage_file_free(folder);
    return opened;
}

// The scan now speaks of the entry at `rank`, one of those it saw.
static void scan_move(FolderScan* scan, uint32_t rank) {
    scan->rank = rank;
    scan->current_found = true;
}

// The example, only into a folder without any .csv or .fmf; FSOM_CREATE_NEW never opens an existing file.
static void example_write(Storage* storage) {
    File* file = storage_file_alloc(storage);
    bool failed = false;
    if(storage_file_open(file, MELODY_DIR "/" MELODY_EXAMPLE_NAME, FSAM_WRITE, FSOM_CREATE_NEW)) {
        // 2.3: from the app's assets (assets/sounds/custom_melody.csv), not from the image: a fixed tone, a rising and a falling
        // glide, a pause, twice with a pause between. Without the asset no half file stays.
        failed = (vp_asset_copy(storage, ASSET_MELODY_EXAMPLE, file, MELODY_FILE_MAX) == 0U);
    }
    storage_file_close(file);
    storage_file_free(file);
    if(failed) {
        (void)storage_simply_remove(storage, MELODY_DIR "/" MELODY_EXAMPLE_NAME);
        FURI_LOG_W(TAG, "Melody: no example (%s)", ASSET_MELODY_EXAMPLE);
    }
}

// Reads and checks the file `name` of the folder `dir`: a new melody (heap) when it is valid, NULL otherwise (one log line says why).
static VpMelody* melody_read(Storage* storage, const char* dir, const char* name) {
    if(!vp_heap_allows(MELODY_FILE_MAX + sizeof(VpMelody), HEAP_NAME_MELODY)) return NULL; // the refusal is logged there
    // one buffer: MELODY_DIR "/" then the relative path (the log names the relative part)
    char path[PATH_CHARS];
    memcpy(path, MELODY_DIR "/", sizeof(MELODY_DIR));
    char* relative = &path[sizeof(MELODY_DIR)];
    if(!vp_melody_join(dir, name, relative, sizeof(path) - sizeof(MELODY_DIR))) return NULL;
    char* buffer = malloc(MELODY_FILE_MAX); // Furi's malloc never returns NULL (see vp_storage.c)
    // 2.2: a .fmf is a song: a larger file is read in part (its first MELODY_FILE_MAX bytes) and played as far as it goes; a .csv is
    // refused whole, as before
    const bool fmf = vp_melody_name_is_fmf(name, strlen(name));
    size_t length = 0U;
    bool too_big = false;
    bool in_part = false;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(file);
        in_part = fmf && (size > MELODY_FILE_MAX);
        too_big = !fmf && (size > MELODY_FILE_MAX);
        const size_t want = in_part ? MELODY_FILE_MAX : (size_t)size;
        if(!too_big && (want > 0U) && (storage_file_read(file, buffer, want) == want)) length = want;
    }
    storage_file_close(file);
    storage_file_free(file);
    VpMelody* melody = malloc(sizeof(VpMelody));
    const VpMelodyParse parse = too_big ? (VpMelodyParse){.error = MelodyErrTooBig, .line = 0U, .cut_at = 0U} :
                                fmf       ? vp_melody_parse_fmf(buffer, length, in_part, melody) :
                                            vp_melody_parse(buffer, length, melody);
    free(buffer);
    if(parse.error != MelodyOk) {
        FURI_LOG_W(TAG, "Melody %s: %s (line %lu): built-in siren", relative, vp_melody_error_name(parse.error), parse.line);
        free(melody);
        return NULL;
    }
    FURI_LOG_I(TAG, "Melody %s: %u steps, %u ms", relative, (unsigned)melody->steps, (unsigned)melody->total_ms);
    if(parse.cut_at > 0U) FURI_LOG_I(TAG, "Melody %s: the song is cut after %u notes", relative, (unsigned)parse.cut_at);
    return melody;
}

// The position of the shown entry in the shared state (state_lock held): the copy for the rows, the folder shown, and whether it is the
// file in use.
static void store_show_locked(VineApp* app, const FolderScan* scan, const char* dir, const Entry* shown, bool valid) {
    VpMelodyChoice* custom = &app->custom;
    custom->valid = valid;
    custom->count = (uint8_t)((scan->count < MELODY_FILES_MAX) ? scan->count : MELODY_FILES_MAX);
    custom->more = scan->count > MELODY_FILES_MAX;
    custom->rank = (uint8_t)((scan->rank < (MELODY_FILES_MAX - 1U)) ? scan->rank : (MELODY_FILES_MAX - 1U));
    custom->has_prev = scan->rank > 0U;
    custom->has_next = (scan->rank + (scan->current_found ? 1U : 0U)) < scan->count;
    custom->kind = shown->kind;
    custom->in_folder = (dir[0] != '\0');
    memcpy(custom->name, shown->name, sizeof(custom->name));
    if(app->melody_dir != dir) {
        strncpy(app->melody_dir, dir, sizeof(app->melody_dir) - 1U);
        app->melody_dir[sizeof(app->melody_dir) - 1U] = '\0';
    }
    // the shown entry is the file in use only when it is a file and its path is the path in use
    const size_t dir_len = strlen(app->melody_dir);
    const char* active = app->melody_active;
    const bool same_dir = (strncmp(active, app->melody_dir, dir_len) == 0) && ((dir_len == 0U) || (active[dir_len] == '/'));
    const char* active_name = &active[(dir_len > 0U) ? (dir_len + 1U) : 0U];
    const bool same = (shown->kind == MelodyEntryFile) && same_dir && (vp_melody_path_dir_len(active, strlen(active)) == dir_len) &&
                      (strcmp(active_name, shown->name) == 0);
    custom->browsing = !same && ((shown->kind != MelodyEntryNone) || (active[0] != '\0'));
}

// 2.2: the work of one key, on the heap for that key only (two paths and a scan would pass the frame budget of the stacks,
// tests/check_stack_frames.py). Furi's malloc never returns NULL (see vp_storage.c).
typedef struct {
    FolderScan scan;
    char dir[MELODY_PATH_CHARS];
    char path[MELODY_PATH_CHARS];
    Entry entry;
} Work;

static Work* work_alloc(void) {
    Work* work = malloc(sizeof(Work));
    memset(work, 0, sizeof(*work));
    return work;
}

// What the row shows now (dir, entry) into `work`, read from the shared state.
static void shown_read(VineApp* app, Work* work) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    memcpy(work->dir, app->melody_dir, sizeof(work->dir));
    work->entry.kind = app->custom.kind;
    memcpy(work->entry.name, app->custom.name, sizeof(work->entry.name));
    furi_mutex_release(app->state_lock);
    work->dir[sizeof(work->dir) - 1U] = '\0';
    work->entry.name[sizeof(work->entry.name) - 1U] = '\0';
}

// The row shows `entry` of the folder `dir`; `scan` knows its place there. A file is read and heard at once when `audition` (the melody
// once, or the two low beeps); a folder and ".." are silent.
static void __attribute__((noinline))
store_show(VineApp* app, Storage* storage, const FolderScan* scan, const char* dir, const Entry* entry, bool audition) {
    VpMelody* melody = (entry->kind == MelodyEntryFile) ? melody_read(storage, dir, entry->name) : NULL;
    const bool valid = (melody != NULL);
    vp_sound_set_melody(app, VpMelodySlotAudition, melody); // the slot of the audition owns it now (NULL: none)
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    store_show_locked(app, scan, dir, entry, valid);
    furi_mutex_release(app->state_lock);
    if(audition && (entry->kind == MelodyEntryFile)) vp_sound_request(app, valid ? VpSoundAudition : VpSoundError);
}

void vp_melody_store_init(VineApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Work* work = work_alloc();
    bool there = folder_scan(storage, "", &work->entry, &work->scan); // entry: none
    if(!there) there = vp_data_dir(storage) && storage_simply_mkdir(storage, MELODY_DIR);
    if(!there) {
        FURI_LOG_W(TAG, "Melody: %s cannot be made: built-in siren", MELODY_DIR);
    } else if(work->scan.count == 0U) {
        example_write(storage); // an empty sounds/ (a folder of melodies counts: no example then)
    }
    free(work);
    furi_record_close(RECORD_STORAGE);
    vp_melody_store_refresh(app);
}

void vp_melody_store_refresh(VineApp* app) {
    Work* work = work_alloc();
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    memcpy(work->path, app->prefs.custom_file, sizeof(work->path)); // the path of settings.cfg
    const bool on = app->prefs.custom_sound;
    furi_mutex_release(app->state_lock);
    work->path[sizeof(work->path) - 1U] = '\0';
    // the folder of the file of settings.cfg and its name; a path that is not valid, or a folder that is gone: sounds/ itself
    const size_t wanted_len = strlen(work->path);
    if(vp_melody_path_ok(work->path, wanted_len)) {
        const size_t dir_len = vp_melody_path_dir_len(work->path, wanted_len);
        memcpy(work->dir, work->path, dir_len);
        work->dir[dir_len] = '\0';
        entry_set(&work->entry, MelodyEntryFile, &work->path[(dir_len > 0U) ? (dir_len + 1U) : 0U]);
    }
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(!folder_scan(storage, work->dir, &work->entry, &work->scan)) {
        work->dir[0] = '\0';
        (void)folder_scan(storage, work->dir, &work->entry, &work->scan);
    }
    if(!work->scan.current_found) { // no choice yet, or the file is gone: the first file of its folder, else of sounds/, else none
        work->entry = work->scan.first_file;
        if((work->entry.kind == MelodyEntryNone) && (work->dir[0] != '\0')) {
            work->dir[0] = '\0';
            (void)folder_scan(storage, work->dir, &work->entry, &work->scan); // entry: none
            work->entry = work->scan.first_file;
        }
        // the files sort last; without one the row shows the first entry of sounds/ (a folder) or nothing
        if(work->scan.count > 0U) scan_move(&work->scan, (work->entry.kind == MelodyEntryFile) ? (work->scan.count - work->scan.files) : 0U);
    }
    work->path[0] = '\0'; // from here: the path of the file in use
    VpMelody* melody = NULL;
    if(work->entry.kind == MelodyEntryFile) {
        (void)vp_melody_join(work->dir, work->entry.name, work->path, sizeof(work->path));
        melody = melody_read(storage, work->dir, work->entry.name);
    } else {
        work->entry = work->scan.first;
    }
    furi_record_close(RECORD_STORAGE);
    const bool valid = (melody != NULL);
    if(!on) {
        free(melody); // Custom Off: the built-in siren, no block kept
        melody = NULL;
    }
    vp_sound_set_melody(app, VpMelodySlotActive, melody);
    vp_sound_set_melody(app, VpMelodySlotAudition, NULL); // the browsing is over
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    memcpy(app->melody_active, work->path, sizeof(app->melody_active));
    store_show_locked(app, &work->scan, work->dir, &work->entry, valid);
    app->custom.active_valid = valid;
    furi_mutex_release(app->state_lock);
    free(work);
}

void vp_melody_store_step(VineApp* app, int32_t step) {
    Work* work = work_alloc();
    shown_read(app, work);
    if((step != 0) && (work->entry.kind != MelodyEntryNone)) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        (void)folder_scan(storage, work->dir, &work->entry, &work->scan);
        const Entry* target = (step < 0) ? &work->scan.prev : &work->scan.next;
        if(target->kind != MelodyEntryNone) { // an end of the folder: no wrap
            scan_move(&work->scan, (step < 0) ? (work->scan.rank - 1U) : (work->scan.rank + (work->scan.current_found ? 1U : 0U)));
            store_show(app, storage, &work->scan, work->dir, target, true);
        }
        furi_record_close(RECORD_STORAGE);
    }
    free(work);
}

// 2.2: the folder above the shown one, showing the folder it came from. False in sounds/ itself.
static bool store_up(VineApp* app, Work* work) {
    if(work->dir[0] == '\0') return false;
    const size_t parent_len = vp_melody_path_dir_len(work->dir, strlen(work->dir));
    Entry left;
    entry_set(&left, MelodyEntryFolder, &work->dir[(parent_len > 0U) ? (parent_len + 1U) : 0U]);
    work->dir[parent_len] = '\0'; // the parent
    Storage* storage = furi_record_open(RECORD_STORAGE);
    (void)folder_scan(storage, work->dir, &left, &work->scan);
    store_show(app, storage, &work->scan, work->dir, &left, false);
    furi_record_close(RECORD_STORAGE);
    return true;
}

// 2.2: into the folder shown: its first entry after ".." (or ".." itself when it is empty).
static void store_open(VineApp* app, Work* work) {
    if(!vp_melody_join(work->dir, work->entry.name, work->path, sizeof(work->path))) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const Entry none = {.kind = MelodyEntryNone, .name = ""};
    if(folder_scan(storage, work->path, &none, &work->scan)) {
        const bool real = (work->scan.first_real.kind != MelodyEntryNone); // ".." is the first entry of every folder of sounds/
        scan_move(&work->scan, real ? 1U : 0U);
        store_show(app, storage, &work->scan, work->path, real ? &work->scan.first_real : &work->scan.first, true);
    }
    furi_record_close(RECORD_STORAGE);
}

bool vp_melody_store_back(VineApp* app) {
    Work* work = work_alloc();
    shown_read(app, work);
    const bool up = store_up(app, work);
    free(work);
    return up;
}

bool vp_melody_store_apply(VineApp* app) {
    Work* work = work_alloc();
    shown_read(app, work);
    if(work->entry.kind == MelodyEntryUp) {
        (void)store_up(app, work);
        free(work);
        return false;
    }
    if(work->entry.kind == MelodyEntryFolder) {
        store_open(app, work);
        free(work);
        return false;
    }
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool usable = (work->entry.kind == MelodyEntryFile) && app->custom.valid && vp_melody_join(work->dir, work->entry.name, work->path, sizeof(work->path));
    const bool changed = usable && (!app->prefs.custom_sound || (strcmp(app->prefs.custom_file, work->path) != 0) ||
                                    (strcmp(app->melody_active, work->path) != 0));
    if(changed) {
        memcpy(app->prefs.custom_file, work->path, sizeof(app->prefs.custom_file));
        app->prefs.custom_sound = true;
        app->prefs_save_request = true;
    }
    furi_mutex_release(app->state_lock);
    free(work);
    if(!usable) {
        vp_sound_request(app, VpSoundError); // nothing to choose: the two low beeps
        return false;
    }
    if(changed) {
        vp_melody_store_refresh(app); // read again into the siren's slot (the file may have changed since the audition)
        vp_sound_request(app, VpSoundConfirm);
    } else {
        vp_sound_request(app, VpSoundAudition); // already in use: OK plays it again
    }
    return changed;
}

void vp_melody_store_browse_end(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool browsing = app->custom.browsing;
    furi_mutex_release(app->state_lock);
    if(browsing) vp_melody_store_refresh(app);
}
