#include "platform/vp_storage.h"
#include "platform/vp_datadir.h"

#include <storage/storage.h>
#include <stdlib.h>

#include "core/vp_cfgtext.h"
#include "core/vp_config.h"
#include "core/vp_prefs.h"

// Memory: Furi's malloc() never returns NULL. pvPortMalloc() ends in
// furi_check(ptr, "out of memory") (furi/core/memmgr_heap.c) and the block comes back zeroed,
// so an exhausted heap is a controlled crash with that message, not a NULL dereference. The
// malloc() calls below (and the one for VineApp) therefore carry no NULL check on purpose.

// Writes `temp_path` (complete and flushed), then renames it onto `full_path`: uplink.cfg and settings.cfg are saved this way.
// What a power loss can leave: the contents are never half-written under the real name,
// but the rename is NOT atomic. Momentum's storage_common_rename() deletes an existing
// destination first and renames afterwards, so a cut in between leaves no real file and a
// complete temporary one; the loaders fall back to that file. The temporary file
// is deleted when it is incomplete or when the real file exists and makes it redundant, and it
// is kept when it is the only complete copy on the card. (FAT directory updates are not
// power-fail safe in general; a damaged file system is outside what this code can repair.)
bool vp_storage_remove_config(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const bool removed = storage_simply_remove(storage, CONFIG_FULL_PATH);
    (void)storage_simply_remove(storage, CONFIG_TEMP_PATH);
    furi_record_close(RECORD_STORAGE);
    return removed;
}

static bool storage_replace_file(Storage* storage, const char* temp_path, const char* full_path, const char* data, size_t length) {
    if(!vp_data_dir(storage)) return false;

    bool written = false; // temporary file complete and flushed
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, temp_path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        written = (storage_file_write(file, data, length) == length) && storage_file_sync(file);
        if(!storage_file_close(file)) written = false;
    }
    storage_file_free(file);

    const bool ok = written && (storage_common_rename(storage, temp_path, full_path) == FSE_OK);
    if(!ok) {
        if(written && !storage_common_exists(storage, full_path)) {
            FURI_LOG_W(TAG, "Rename failed: %s kept", temp_path);
        } else {
            storage_simply_remove(storage, temp_path);
        }
    }
    return ok;
}

bool vp_storage_save_config(VineApp* app) {
    char* buffer = malloc(CONFIG_TEXT_MAX);

    furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
    const size_t length = vp_config_format(&app->freq_list, buffer, CONFIG_TEXT_MAX);
    furi_mutex_release(app->freq_list_lock);

    bool ok = false;
    if(length > 0U) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        ok = storage_replace_file(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH, buffer, length);
        furi_record_close(RECORD_STORAGE);
    }

    free(buffer);
    return ok;
}

// Reads a whole small file into `buffer`. Returns its length; 0 when the file is missing, empty, larger than `cap` or unreadable.
static size_t storage_read_whole(Storage* storage, const char* path, char* buffer, size_t cap) {
    size_t length = 0U;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(file);
        if((size > 0U) && (size <= cap)) {
            if(storage_file_read(file, buffer, (size_t)size) == (size_t)size) length = (size_t)size;
        } else {
            FURI_LOG_W(TAG, "%s has an unusable size", path);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    return length;
}

// Reads one config file into `list`. Returns true when the file has a valid header (the
// list may be empty). `buffer` is a caller-owned CONFIG_BUFFER_SIZE scratch block.
static bool storage_load_file(
    Storage* storage,
    const char* path,
    char* buffer,
    FrequencyList* list) {
    bool ok = false;
    const size_t length = storage_read_whole(storage, path, buffer, CONFIG_BUFFER_SIZE);
    if(length > 0U) {
        const ConfigParseResult result = vp_config_parse(buffer, length, list);
        ok = result.header_ok;
        FURI_LOG_I(TAG, "Config: %lu accepted, %lu skipped", result.accepted, result.skipped);
    }
    if(!ok) vp_frequency_list_clear(list);
    return ok;
}

// Fills `list` from disk. Returns true when a valid file was loaded (it may be empty).
// uplink.cfg wins. Only when it is missing or unusable is uplink.cfg.tmp tried: a save
// interrupted between "delete the old file" and "rename the new one" leaves exactly that
// state, with a complete temporary file. A recovered list is moved back to uplink.cfg by a
// plain rename (nothing is rewritten, so there is no second window). A temporary file next
// to a good uplink.cfg is ignored: it is an unfinished write.
bool vp_storage_load_config(FrequencyList* list) {
    vp_frequency_list_clear(list);

    char* buffer = malloc(CONFIG_BUFFER_SIZE);
    Storage* storage = furi_record_open(RECORD_STORAGE);

    bool ok = storage_load_file(storage, CONFIG_FULL_PATH, buffer, list);
    if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH)) {
        ok = storage_load_file(storage, CONFIG_TEMP_PATH, buffer, list);
        if(ok) {
            const bool restored =
                (storage_common_rename(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH) == FSE_OK);
            FURI_LOG_W(
                TAG, "uplink.cfg bad: %lu uplinks from .tmp (%s)",
                list->count,
                restored ? "moved back to uplink.cfg" : "rename failed, file kept");
        } else {
            FURI_LOG_W(TAG, "uplink.cfg.tmp bad too");
        }
    }

    furi_record_close(RECORD_STORAGE);
    free(buffer);
    return ok;
}

// One settings file: true when it carried the magic line (every line it understood is applied, the rest keeps the defaults).
// 2.2: up to `cap` bytes of a settings file. A larger one (a hand-edited file full of notes) is read up to its last whole line within
// `cap`, never ignored whole. Returns the length read, 0 when the file is missing, empty or unreadable.
static size_t storage_read_head(Storage* storage, const char* path, char* buffer, size_t cap) {
    size_t length = 0U;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(file);
        const size_t want = (size > cap) ? cap : (size_t)size;
        if((want > 0U) && (storage_file_read(file, buffer, want) == want)) {
            length = want;
            if(size > cap) {
                while((length > 0U) && (buffer[length - 1U] != '\n')) length--; // the cut line is dropped
                FURI_LOG_W(TAG, "%s: %lu B, the first %lu read", path, (uint32_t)size, (uint32_t)length);
            }
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    return length;
}

// One settings file: true when it is one (its magic line, or a line understood): every line it understood is applied, the rest keeps
// the defaults.
static bool storage_load_prefs_file(Storage* storage, const char* path, char* buffer, VpPrefs* prefs) {
    const size_t length = storage_read_head(storage, path, buffer, PREFS_FILE_MAX);
    if(length == 0U) return false;
    const VpPrefsParse result = vp_prefs_parse(buffer, length, prefs);
    FURI_LOG_I(TAG, "settings.cfg: %lu accepted, %lu skipped%s", result.accepted, result.skipped, result.header_ok ? "" : " (no setting in it: ignored)");
    return result.header_ok;
}

bool vp_storage_migrate_legacy(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool moved = false;
    if(storage_dir_exists(storage, LEGACY_STORAGE_PATH)) {
        if(storage_common_exists(storage, STORAGE_PATH)) {
            FURI_LOG_W(TAG, "Both %s and %s exist: old one kept", LEGACY_STORAGE_PATH, STORAGE_PATH);
        } else {
            // rename_safe: refused when the new path exists (a folder made in between is never merged into)
            const FS_Error error = storage_common_rename_safe(storage, LEGACY_STORAGE_PATH, STORAGE_PATH);
            moved = (error == FSE_OK);
            if(moved) {
                FURI_LOG_I(TAG, "The data of 1.x was taken over: %s -> %s", LEGACY_STORAGE_PATH, STORAGE_PATH);
            } else {
                FURI_LOG_E(TAG, "1.x data not moved (%s): kept in %s", storage_error_get_desc(error), LEGACY_STORAGE_PATH);
            }
        }
    }
    furi_record_close(RECORD_STORAGE);
    return moved;
}

// The same order as the uplink list: settings.cfg first, the temporary copy only when the real file is missing or unusable
// (a save cut between the delete and the rename), moved back by a plain rename.
bool vp_storage_load_prefs(VpPrefs* prefs) {
    // 2.0: on the heap, for the time of the read (512 B on the stack of the entry point would pass the frame budget of
    // tests/check_stack_frames.py); Furi's malloc never returns NULL.
    char* buffer = malloc(PREFS_FILE_MAX);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool ok = storage_load_prefs_file(storage, PREFS_FULL_PATH, buffer, prefs);
    if(!ok && storage_common_exists(storage, PREFS_FULL_PATH)) {
        // 2.2: a file that is there but is not a settings file (hand-edited into nonsense, a wrong file copied over it) is kept as
        // settings.cfg.bad (an older .bad is replaced) before the defaults are written over its name: the owner's text is never lost
        (void)storage_simply_remove(storage, PREFS_BAD_PATH);
        const bool kept = (storage_common_rename(storage, PREFS_FULL_PATH, PREFS_BAD_PATH) == FSE_OK);
        FURI_LOG_W(TAG, "settings.cfg is not a settings file: %s", kept ? "kept as settings.cfg.bad, the defaults are written" : "could not be moved aside");
    }
    if(!ok && storage_common_exists(storage, PREFS_TEMP_PATH)) {
        ok = storage_load_prefs_file(storage, PREFS_TEMP_PATH, buffer, prefs);
        if(ok) {
            const bool restored = (storage_common_rename(storage, PREFS_TEMP_PATH, PREFS_FULL_PATH) == FSE_OK);
            FURI_LOG_W(TAG, "settings.cfg unusable: recovered from settings.cfg.tmp (%s)", restored ? "moved back to settings.cfg" : "rename failed, file kept");
        }
    }
    furi_record_close(RECORD_STORAGE);
    free(buffer);
    if(!ok) vp_prefs_default(prefs);
    FURI_LOG_I(
        TAG,
        "Preferences: language %s (%s)",
        vp_language_token(prefs->language),
        ok ? "settings.cfg" : "defaults");
    return ok;
}

bool vp_storage_save_prefs(const VpPrefs* prefs) {
    char* buffer = malloc(PREFS_TEXT_MAX);
    const size_t length = vp_prefs_format(prefs, buffer, PREFS_TEXT_MAX);
    bool ok = false;
    if(length > 0U) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        ok = storage_replace_file(storage, PREFS_TEMP_PATH, PREFS_FULL_PATH, buffer, length);
        furi_record_close(RECORD_STORAGE);
    }
    free(buffer);
    if(ok) {
        FURI_LOG_I(TAG, "settings.cfg saved: language %s", vp_language_token(prefs->language));
    } else {
        FURI_LOG_E(TAG, "settings.cfg NOT saved: the choice holds until the app is left");
    }
    return ok;
}

bool vp_storage_remove_prefs(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    (void)storage_simply_remove(storage, PREFS_TEMP_PATH);
    (void)storage_simply_remove(storage, PREFS_FULL_PATH);
    const bool gone = !storage_common_exists(storage, PREFS_FULL_PATH) && !storage_common_exists(storage, PREFS_TEMP_PATH);
    furi_record_close(RECORD_STORAGE);
    FURI_LOG_I(TAG, gone ? "settings.cfg deleted (Reset Settings): the defaults" : "settings.cfg NOT deleted (Reset Settings)");
    return gone;
}
