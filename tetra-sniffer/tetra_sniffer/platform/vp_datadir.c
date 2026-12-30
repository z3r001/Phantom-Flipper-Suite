#include "platform/vp_datadir.h"

#include "core/vp_config.h"

#include <storage/storage.h>

void vp_data_dir_adopt(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(storage_common_exists(storage, STORAGE_OLD_PATH)) {
        // A rename when the new folder is not there; otherwise file by file, and nothing that is there already is overwritten. The old
        // folder goes only after everything has moved.
        const FS_Error error = storage_common_migrate(storage, STORAGE_OLD_PATH, STORAGE_PATH);
        FURI_LOG_I(TAG, "Files of the old name moved: %s", storage_error_get_desc(error));
    }
    furi_record_close(RECORD_STORAGE);
}

bool vp_data_dir(Storage* storage) {
    return storage_simply_mkdir(storage, STORAGE_PARENT_PATH) && storage_simply_mkdir(storage, STORAGE_PATH);
}

bool vp_data_file_open(Storage* storage, File* file, const char* path, FS_OpenMode mode, const char* folder) {
    if(storage_file_open(file, path, FSAM_WRITE, mode)) return true;
    (void)storage_file_close(file); // storage.h wants it after a failed open too: the service keeps an entry for the file until then
    return vp_data_dir(storage) && ((folder == NULL) || storage_simply_mkdir(storage, folder)) && storage_file_open(file, path, FSAM_WRITE, mode);
}

uint32_t vp_asset_copy(Storage* storage, const char* asset_path, File* to, uint32_t max_bytes) {
    uint32_t written = 0U;
    File* from = storage_file_alloc(storage);
    if(storage_file_open(from, asset_path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(from);
        if((size > 0U) && (size <= max_bytes)) {
            char chunk[ASSET_COPY_CHUNK];
            char last = '\n';
            bool ok = true;
            for(uint32_t left = (uint32_t)size; ok && (left > 0U);) {
                const size_t step = (left < sizeof(chunk)) ? left : sizeof(chunk);
                ok = (storage_file_read(from, chunk, step) == step) && (storage_file_write(to, chunk, step) == step);
                if(ok) {
                    last = chunk[step - 1U];
                    left -= (uint32_t)step;
                    written += (uint32_t)step;
                }
            }
            if(ok && (last != '\n')) ok = (storage_file_write(to, "\n", 1U) == 1U) && (++written > 0U);
            if(!ok) written = 0U;
        }
        storage_file_close(from);
    }
    storage_file_free(from);
    return written;
}
