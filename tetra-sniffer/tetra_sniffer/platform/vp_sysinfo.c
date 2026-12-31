#include "platform/vp_sysinfo.h"

#include <furi.h>
#include <furi_hal.h>
#include <loader/loader.h>
#include <storage/storage.h>
#include <string.h>
#include <toolbox/version.h>

#include "core/vp_config.h"

// The size of the .fap this app was launched from; 0 when the loader gives no path (an app started by name) or the card no size.
static uint32_t sysinfo_fap_size(void) {
    uint32_t size = 0U;
    FuriString* path = furi_string_alloc();
    Loader* loader = furi_record_open(RECORD_LOADER);
    const bool have_path = loader_get_application_launch_path(loader, path);
    furi_record_close(RECORD_LOADER);
    if(have_path && (furi_string_size(path) > 0U)) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        FileInfo file_info;
        memset(&file_info, 0, sizeof(file_info));
        if((storage_common_stat(storage, furi_string_get_cstr(path), &file_info) == FSE_OK) && (file_info.size <= UINT32_MAX)) {
            size = (uint32_t)file_info.size;
        }
        furi_record_close(RECORD_STORAGE);
    }
    furi_string_free(path);
    return size;
}

size_t vp_heap_room(size_t beside, size_t least, size_t most) {
    const size_t largest = memmgr_heap_get_max_free_block();
    const size_t taken = beside + HEAP_RESERVE_BYTES;
    const size_t room = (largest > taken) ? (largest - taken) : 0U;
    return (room < least) ? least : (room > most) ? most : room;
}

bool vp_heap_allows(size_t bytes, const char* what) {
    const size_t largest = memmgr_heap_get_max_free_block();
    const bool fits = (bytes <= largest) && ((largest - bytes) >= HEAP_RESERVE_BYTES);
    if(!fits) FURI_LOG_W(TAG, "Heap: %s needs %u B, max block %u B: refused", what, (unsigned)bytes, (unsigned)largest);
    return fits;
}

void vp_sysinfo_read(VpSysInfo* info) {
    const VpRadioSource radio = info->radio;
    const uint8_t chip = info->ext_chip_version;
    memset(info, 0, sizeof(*info));
    info->radio = radio;
    info->ext_chip_version = chip;
    info->heap_free = (uint32_t)memmgr_get_free_heap();
    info->heap_min_free = (uint32_t)memmgr_get_minimum_free_heap();
    info->heap_total = (uint32_t)memmgr_get_total_heap();
    furi_hal_info_get_api_version(&info->api_major, &info->api_minor);
    const char* firmware = version_get_version(NULL);
    if(firmware != NULL) {
        strncpy(info->firmware, firmware, sizeof(info->firmware) - 1U);
        info->firmware[sizeof(info->firmware) - 1U] = '\0';
    }
    info->fap_size = sysinfo_fap_size();
}
