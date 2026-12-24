#include "workers/vp_gps.h"

#include <expansion/expansion.h>
#include <furi.h>
#include <furi_hal.h>
#include <stdlib.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_nmea.h"
#include "platform/vp_diag.h"
#include "platform/vp_power.h"
#include "platform/vp_sysinfo.h" // 2.0: vp_heap_allows

// ============================================================================
// GPS: THE USART OF THE HEADER, ITS INTERRUPT AND THE THREAD THAT READS THE SENTENCES (2.0)
//   interrupt  one byte at a time into the stream buffer (furi_stream_buffer_send with no wait: a full buffer drops the byte, the
//              sentence then fails its checksum, never the app)
//   GPS thread the bytes from the stream buffer into the NMEA reader; every GGA / RMC published under state_lock
//   main       vp_gps_start / vp_gps_stop (app/vp_app.c, its tick follows the switch)
// ============================================================================

struct VpGps {
    VineApp* app;
    FuriHalSerialHandle* serial;
    FuriStreamBuffer* rx;
    FuriThread* thread;
    Expansion* expansion;
    bool stop; // written by main, read by the GPS thread: both under state_lock
    VpNmeaReader reader; // GPS thread only
    VpGpsFix fix; // GPS thread only: the state receives copies
};

// Interrupt context.
static void gps_on_rx(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    VpGps* gps = context;
    if((event & FuriHalSerialRxEventData) != 0) {
        const uint8_t byte = furi_hal_serial_async_rx(handle);
        (void)furi_stream_buffer_send(gps->rx, &byte, 1U, 0U);
    }
}

// The GPS thread: a sentence with a right checksum says the module talks; a GGA / RMC also carries the fix.
static void gps_publish(VpGps* gps, bool position) {
    VineApp* app = gps->app;
    const uint32_t now = furi_get_tick();
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    const bool had_fix = app->gps_fix.valid;
    app->gps_heard = true;
    app->gps_data_tick = now;
    if(position) {
        app->gps_fix = gps->fix;
        if(gps->fix.valid) app->gps_fix_tick = now;
    }
    furi_mutex_release(app->state_lock);
    if(position && (had_fix != gps->fix.valid)) {
        FURI_LOG_I(TAG, "GPS: %s (%u satellites)", gps->fix.valid ? "fix" : "fix lost", (unsigned)gps->fix.satellites);
    }
}

static bool gps_stopping(VpGps* gps) {
    furi_mutex_acquire(gps->app->state_lock, FuriWaitForever);
    const bool stop = gps->stop;
    furi_mutex_release(gps->app->state_lock);
    return stop;
}

static int32_t gps_worker(void* context) {
    VpGps* gps = context;
    uint8_t chunk[GPS_RX_TRIGGER];
    uint32_t good = 0U;
    uint32_t refused = 0U;
    while(!gps_stopping(gps)) {
        const size_t count = furi_stream_buffer_receive(gps->rx, chunk, sizeof(chunk), furi_ms_to_ticks(GPS_READ_TIMEOUT_MS));
        for(size_t i = 0; i < count; i++) {
            const VpNmeaResult result = vp_nmea_feed(&gps->reader, (char)chunk[i], &gps->fix);
            if(result == VpNmeaNone) continue;
            if((result == VpNmeaBad) || !vp_nmea_gnss_talker(&gps->reader)) { // 2.0: $GP / $GN only (another talker is not heard)
                refused++;
                continue;
            }
            good++;
            gps_publish(gps, result != VpNmeaOther);
        }
    }
    FURI_LOG_I(TAG, "GPS: %lu sentences read, %lu refused", good, refused);
    return 0;
}

// state_lock: the GPS starts (or stops) with nothing heard and no position.
static void gps_reset_state(VineApp* app, bool busy) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->gps_busy = busy;
    app->gps_heard = false;
    app->gps_data_tick = 0U;
    app->gps_fix_tick = 0U;
    memset(&app->gps_fix, 0, sizeof(app->gps_fix));
    furi_mutex_release(app->state_lock);
}

VpGps* vp_gps_start(VineApp* app) {
    // 2.0: the block, the thread with its stack and the stream buffer, or nothing: the row says Busy (HEAP_RESERVE_BYTES)
    if(!vp_heap_allows(sizeof(VpGps) + GPS_THREAD_STACK + GPS_RX_BUFFER + GPS_HEAP_OVERHEAD, "the GPS")) {
        gps_reset_state(app, true);
        return NULL;
    }
    VpGps* gps = malloc(sizeof(VpGps)); // Furi's malloc never returns NULL (see vp_storage.c)
    memset(gps, 0, sizeof(*gps));
    gps->app = app;
    vp_nmea_reader_init(&gps->reader);
    const bool switched = vp_power_5v_acquire(&app->power5v);
    gps->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(gps->expansion); // the expansion service listens on this USART for modules: not while the GPS uses it
    gps->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(gps->serial == NULL) {
        FURI_LOG_W(TAG, "GPS: USART busy, not started");
        expansion_enable(gps->expansion);
        furi_record_close(RECORD_EXPANSION);
        vp_power_5v_release(&app->power5v);
        free(gps);
        gps_reset_state(app, true);
        return NULL;
    }
    furi_hal_serial_init(gps->serial, GPS_BAUD);
    gps->rx = furi_stream_buffer_alloc(GPS_RX_BUFFER, GPS_RX_TRIGGER);
    gps->thread = furi_thread_alloc_ex("LesGps", GPS_THREAD_STACK, gps_worker, gps);
    gps_reset_state(app, false);
    furi_thread_start(gps->thread);
    furi_hal_serial_async_rx_start(gps->serial, gps_on_rx, gps, false); // last: every byte finds the buffer and the thread
    VP_STAGE("G01", "GPS started");
    FURI_LOG_I(TAG, "GPS: USART %u bps, 5 V %s", (unsigned)GPS_BAUD, switched ? "switched on" : "already on");
    return gps;
}

void vp_gps_stop(VineApp* app, VpGps* gps) {
    if(gps == NULL) {
        gps_reset_state(app, false);
        return;
    }
    furi_hal_serial_async_rx_stop(gps->serial); // first: no byte arrives any more
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    gps->stop = true; // the thread sees it within GPS_READ_TIMEOUT_MS (its wait for bytes)
    furi_mutex_release(app->state_lock);
    furi_thread_join(gps->thread);
    furi_thread_free(gps->thread);
    furi_hal_serial_deinit(gps->serial);
    furi_hal_serial_control_release(gps->serial);
    expansion_enable(gps->expansion);
    furi_record_close(RECORD_EXPANSION);
    furi_stream_buffer_free(gps->rx);
    vp_power_5v_release(&app->power5v);
    free(gps);
    gps_reset_state(app, false);
    VP_STAGE("G02", "GPS stopped");
    FURI_LOG_I(TAG, "GPS: stopped, USART freed");
}
