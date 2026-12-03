#include "platform/vp_lang_store.h"

#include <furi.h>
#include <stdio.h>
#include <storage/storage.h>

#include "core/vp_config.h"
#include "platform/vp_sysinfo.h"

// The file into the text of a block sized for it; false (nothing allocated) when it is missing, empty, too large or the heap
// cannot give the block.
static VpLangPack* lang_store_read(Storage* storage, const char* path) {
    VpLangPack* pack = NULL;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t size = storage_file_size(file);
        if((size == 0U) || (size > LANG_PACK_FILE_MAX)) {
            FURI_LOG_W(TAG, "Language pack %s: unusable size", path);
        } else if(vp_heap_allows(vp_lang_pack_bytes((size_t)size), "a language pack")) {
            pack = malloc(vp_lang_pack_bytes((size_t)size)); // Furi's malloc never returns NULL (see vp_storage.c)
            pack->length = (size_t)size;
            if(storage_file_read(file, pack->text, (size_t)size) != (size_t)size) {
                free(pack);
                pack = NULL;
            } else {
                pack->text[pack->length] = '\0';
            }
        }
        storage_file_close(file);
    } else {
        FURI_LOG_W(TAG, "Language pack %s: not found (English)", path);
    }
    storage_file_free(file);
    return pack;
}

VpLangPack* vp_lang_store_load(VpLanguage language) {
    if(vp_language_builtin(language) == (uint32_t)language) return NULL; // Romanian and English are in the program
    char path[48];
    snprintf(path, sizeof(path), APP_ASSETS_PATH("lang/%s.lng"), vp_language_token(language));
    Storage* storage = furi_record_open(RECORD_STORAGE);
    VpLangPack* pack = lang_store_read(storage, path);
    furi_record_close(RECORD_STORAGE);
    if(pack == NULL) return NULL;
    const VpLangPackParse result = vp_lang_pack_parse(pack, language);
    FURI_LOG_I(
        TAG,
        "Language pack %s: %lu texts, %lu unknown keys, %lu repeated, %lu invalid (%u B on the heap)",
        vp_language_token(language),
        result.accepted,
        result.unknown,
        result.duplicate,
        result.invalid,
        (unsigned)vp_lang_pack_bytes(pack->length));
    if(!result.header_ok || (result.accepted == 0U)) {
        FURI_LOG_W(TAG, "Language pack %s: not a pack (English)", vp_language_token(language));
        free(pack);
        return NULL;
    }
    return pack;
}

void vp_lang_store_free(VpLangPack* pack) {
    free(pack);
}
