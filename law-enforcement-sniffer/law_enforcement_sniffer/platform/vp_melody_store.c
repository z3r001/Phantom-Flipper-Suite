#include "platform/vp_melody_store.h"

#include <furi.h>
#include <stdio.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_melody.h"
#include "platform/vp_sound.h"
#include "platform/vp_state.h"
#include "platform/vp_sysinfo.h"

// A name read from the folder: longer than any valid name, so a longer one (cut by storage_dir_read) is still recognised as too long.
#define DIR_NAME_CHARS 64U
#define PATH_CHARS     (sizeof(MELODY_DIR) + 1U + MELODY_NAME_CHARS)

// The example: a fixed tone, a rising and a falling glide, a pause, twice with a pause between (2 x 980 ms + 200 ms).
static const char example_text[] =
    "# Law Enforcement Sniffer - custom melody (the siren while Settings -> Custom is On)\n"
    "# One step per line: freq_hz,freq_end_hz,duration_ms,volume_pct\n"
    "#   freq 100..5000 Hz (0,0 = a pause), duration 10..5000 ms in steps of 10, volume 0..100 % of Siren Volume\n"
    "#   freq_hz = freq_end_hz: a fixed tone; different: a glide. At most 64 steps, the whole sound at most 10 s.\n"
    "# repeat_count=2\n"
    "# pause_between_cycles_ms=200\n"
    MELODY_HEADER "\n"
    "1200,1200,120,70\n"
    "1500,1900,180,85\n"
    "1900,1500,180,85\n"
    "0,0,100,0\n"
    "2400,2400,150,100\n"
    "0,0,50,0\n"
    "2400,2400,200,100\n";

typedef struct {
    uint32_t count; // valid .csv files (not capped)
    uint32_t rank; // files that sort before `current`
    bool current_found;
    char first[MELODY_NAME_CHARS]; // the smallest name ("" for an empty folder)
    char prev[MELODY_NAME_CHARS]; // the largest name below `current` ("" when none)
    char next[MELODY_NAME_CHARS]; // the smallest name above `current` ("" when none)
} FolderScan;

// One pass over MELODY_DIR around `current` ("" = no choice yet). Directories, other extensions and names that are not valid are skipped.
static void folder_scan(Storage* storage, const char* current, FolderScan* scan) {
    memset(scan, 0, sizeof(*scan));
    File* dir = storage_file_alloc(storage);
    if(storage_dir_open(dir, MELODY_DIR)) {
        FileInfo info;
        char name[DIR_NAME_CHARS];
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            const size_t len = strnlen(name, sizeof(name));
            if(file_info_is_dir(&info) || !vp_melody_name_ok(name, len)) continue;
            scan->count++;
            if((scan->first[0] == '\0') || (strcmp(name, scan->first) < 0)) memcpy(scan->first, name, len + 1U);
            if(current[0] == '\0') continue;
            const int order = strcmp(name, current);
            if(order == 0) {
                scan->current_found = true;
            } else if(order < 0) {
                scan->rank++;
                if((scan->prev[0] == '\0') || (strcmp(name, scan->prev) > 0)) memcpy(scan->prev, name, len + 1U);
            } else if((scan->next[0] == '\0') || (strcmp(name, scan->next) < 0)) {
                memcpy(scan->next, name, len + 1U);
            }
        }
    }
    storage_dir_close(dir); // also after a failed open (storage.h)
    storage_file_free(dir);
}

// The example, only into a folder without any .csv; FSOM_CREATE_NEW never opens an existing file.
static void example_write(Storage* storage) {
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, MELODY_DIR "/" MELODY_EXAMPLE_NAME, FSAM_WRITE, FSOM_CREATE_NEW)) {
        const size_t length = sizeof(example_text) - 1U;
        if(storage_file_write(file, example_text, length) != length) FURI_LOG_W(TAG, "Melody: the example was not written whole");
    }
    storage_file_close(file);
    storage_file_free(file);
}

// Reads and checks `name`: a new melody (heap) when it is valid, NULL otherwise (one log line says why).
static VpMelody* melody_read(Storage* storage, const char* name) {
    if(!vp_heap_allows(MELODY_FILE_MAX + sizeof(VpMelody), HEAP_NAME_MELODY)) return NULL; // the refusal is logged there
    char path[PATH_CHARS];
    snprintf(path, sizeof(path), "%s/%s", MELODY_DIR, name);
    char* buffer = malloc(MELODY_FILE_MAX); // Furi's malloc never returns NULL (see vp_storage.c)
    size_t length = 0U;
    bool too_big = false;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(file);
        too_big = size > MELODY_FILE_MAX;
        if(!too_big && (size > 0U) && (storage_file_read(file, buffer, (size_t)size) == (size_t)size)) length = (size_t)size;
    }
    storage_file_close(file);
    storage_file_free(file);
    VpMelody* melody = malloc(sizeof(VpMelody));
    const VpMelodyParse parse = too_big ? (VpMelodyParse){.error = MelodyErrTooBig, .line = 0U} : vp_melody_parse(buffer, length, melody);
    free(buffer);
    if(parse.error != MelodyOk) {
        FURI_LOG_W(TAG, "Melody %s: %s (line %lu): built-in siren", name, vp_melody_error_name(parse.error), parse.line);
        free(melody);
        return NULL;
    }
    FURI_LOG_I(TAG, "Melody %s: %u steps, %u ms", name, (unsigned)melody->steps, (unsigned)melody->total_ms);
    return melody;
}

// One file of the folder looked up and read: `wanted` ("" or a file that is gone: the first file). The scan around it, the name found
// ("" for an empty folder) and its melody (NULL when it is not valid) are returned.
static VpMelody* store_lookup(const char* wanted, FolderScan* scan, char* found) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    strncpy(found, wanted, MELODY_NAME_CHARS - 1U);
    found[MELODY_NAME_CHARS - 1U] = '\0';
    folder_scan(storage, found, scan);
    if(!scan->current_found) { // no choice yet, or the file of settings.cfg is gone: the first file (or none)
        memcpy(found, scan->first, MELODY_NAME_CHARS);
        if(found[0] != '\0') folder_scan(storage, found, scan);
    }
    VpMelody* melody = (found[0] != '\0') ? melody_read(storage, found) : NULL;
    furi_record_close(RECORD_STORAGE);
    return melody;
}

// The position of the shown file in the shared state (state_lock held).
static void store_show_locked(VpMelodyChoice* custom, const FolderScan* scan, const char* name, bool valid) {
    custom->valid = valid;
    custom->count = (uint8_t)((scan->count < MELODY_FILES_MAX) ? scan->count : MELODY_FILES_MAX);
    custom->more = scan->count > MELODY_FILES_MAX;
    custom->rank = (uint8_t)((scan->rank < (MELODY_FILES_MAX - 1U)) ? scan->rank : (MELODY_FILES_MAX - 1U));
    custom->has_prev = scan->prev[0] != '\0';
    custom->has_next = scan->next[0] != '\0';
    memcpy(custom->name, name, sizeof(custom->name));
}

void vp_melody_store_init(VineApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(storage_simply_mkdir(storage, STORAGE_PARENT_PATH) && storage_simply_mkdir(storage, STORAGE_PATH) &&
       storage_simply_mkdir(storage, MELODY_DIR)) {
        FolderScan scan;
        folder_scan(storage, "", &scan);
        if(scan.count == 0U) example_write(storage);
    } else {
        FURI_LOG_W(TAG, "Melody: %s cannot be made: built-in siren", MELODY_DIR);
    }
    furi_record_close(RECORD_STORAGE);
    vp_melody_store_refresh(app);
}

void vp_melody_store_refresh(VineApp* app) {
    char wanted[MELODY_NAME_CHARS];
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    memcpy(wanted, app->prefs.custom_file, sizeof(wanted));
    const bool on = app->prefs.custom_sound;
    furi_mutex_release(app->state_lock);
    wanted[sizeof(wanted) - 1U] = '\0';
    FolderScan scan;
    char found[MELODY_NAME_CHARS];
    VpMelody* melody = store_lookup(wanted, &scan, found);
    const bool valid = (melody != NULL);
    if(!on) {
        free(melody); // Custom Off: the built-in siren, no block kept
        melody = NULL;
    }
    vp_sound_set_melody(app, VpMelodySlotActive, melody);
    vp_sound_set_melody(app, VpMelodySlotAudition, NULL); // the browsing is over
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    store_show_locked(&app->custom, &scan, found, valid);
    memcpy(app->custom.active, found, sizeof(app->custom.active));
    app->custom.active_valid = valid;
    furi_mutex_release(app->state_lock);
}

void vp_melody_store_step(VineApp* app, int32_t step) {
    char current[MELODY_NAME_CHARS];
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    memcpy(current, app->custom.name, sizeof(current));
    furi_mutex_release(app->state_lock);
    current[sizeof(current) - 1U] = '\0';
    if((step == 0) || (current[0] == '\0')) return;
    FolderScan scan;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    folder_scan(storage, current, &scan);
    furi_record_close(RECORD_STORAGE);
    char target[MELODY_NAME_CHARS];
    memcpy(target, (step < 0) ? scan.prev : scan.next, sizeof(target));
    if(target[0] == '\0') return; // an end of the folder: no wrap
    char found[MELODY_NAME_CHARS];
    VpMelody* melody = store_lookup(target, &scan, found);
    const bool valid = (melody != NULL);
    vp_sound_set_melody(app, VpMelodySlotAudition, melody); // the slot of the audition owns it now (NULL: none)
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    store_show_locked(&app->custom, &scan, found, valid);
    furi_mutex_release(app->state_lock);
    vp_sound_request(app, valid ? VpSoundAudition : VpSoundError); // heard at once: the melody once, or the two low beeps
}

bool vp_melody_store_apply(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    VpMelodyChoice* custom = &app->custom;
    const bool usable = custom->valid && (custom->name[0] != '\0');
    const bool changed = usable && (!app->prefs.custom_sound || (strcmp(app->prefs.custom_file, custom->name) != 0) ||
                                    (strcmp(custom->active, custom->name) != 0));
    if(changed) {
        memcpy(app->prefs.custom_file, custom->name, sizeof(app->prefs.custom_file));
        app->prefs.custom_sound = true;
        app->prefs_save_request = true;
    }
    furi_mutex_release(app->state_lock);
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
    const bool browsing = strcmp(app->custom.name, app->custom.active) != 0;
    furi_mutex_release(app->state_lock);
    if(browsing) vp_melody_store_refresh(app);
}
