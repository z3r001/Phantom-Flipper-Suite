#include "platform/vp_radio.h"

#include <furi.h>
#include <furi_hal.h>

#include "core/vp_burst.h"
#include "platform/vp_radio_hal.h"

// Tunes to `freq` and takes `samples` levels, one per kernel tick, the first one no earlier than `valid_us` after the receiver started.
// idle() and rx() block until the chip has reached the state and set_frequency() runs the calibration of the PLL, so the settling is
// the only wait of its own.
static bool radio_listen(VineApp* app, uint32_t freq, uint32_t valid_us, uint32_t samples, int8_t* level, uint32_t* first_tick) {
    // The single place that tunes the radio is also the single place that guards it: the internal HAL calls furi_crash() for a
    // frequency outside the CC1101 bands.
    if(!vp_radio_hal_is_frequency_valid(app, freq)) return false;

    const uint32_t began = furi_get_tick();
    vp_radio_hal_idle(app);
    // A channel the synthesizer did not lock on (or a module that could not be tuned) is not measured: an RSSI read on it
    // would be the level of another frequency, or of none.
    if(vp_radio_hal_set_frequency(app, freq) == 0U) {
        // Nothing was measured and nothing slept. A radio that locks nowhere in the band would keep this thread running for good, and the
        // timer service, which makes the long presses, runs below it: the owner could not even leave the app.
        furi_delay_tick(1U);
        return false;
    }
    vp_radio_hal_flush_rx(app);
    vp_radio_hal_rx(app);
    const FuriHalCortexTimer valid = furi_hal_cortex_timer_get(valid_us);
    const uint32_t tuned = furi_get_tick() - began;
    if(tuned < RSSI_SETTLE_TICKS) furi_delay_tick(RSSI_SETTLE_TICKS - tuned); // keeps the turns of a frame in step
    while(!furi_hal_cortex_timer_is_expired(valid)) furi_delay_tick(1U); // a tune that was held up

    // One level per kernel tick. furi_delay_ms(1) is NOT 1 ms: the firmware adds a tick (furi/core/kernel.c, `milliseconds += 1`), so a
    // loop of it would sample every 2 ms.
    const uint32_t started = furi_get_tick();
    *first_tick = started;
    uint32_t count = 0U;
    while(true) {
        const int8_t now = vp_radio_hal_get_level(app);
        // The place of a level is its time: the ticks another thread took are filled with the level that follows them.
        const uint32_t place = furi_get_tick() - started;
        while((count <= place) && (count < samples)) level[count++] = now;
        if(count >= samples) return true;
        furi_delay_tick(1U);
    }
}

void vp_radio_watch(VineApp* app, const uint32_t* freq, uint32_t looks, uint32_t turns, uint32_t samples, VpHeard* heard) {
    for(uint32_t look = 0U; look < looks; look++) heard[look].count = 0U;
    furi_delay_tick(1U); // every tune begins with a tick, the first one too: the settling is counted from there
    for(uint32_t turn = 0U; turn < turns; turn++) {
        for(uint32_t look = 0U; look < looks; look++) {
            VpHeard* one = &heard[look];
            uint32_t tick = 0U;
            if((one->count != turn * samples) || !radio_listen(app, freq[look], RSSI_VALID_US, samples, &one->level[one->count], &tick)) continue;
            if(turn == 0U) one->tick = tick;
            one->count += samples;
        }
    }
    for(uint32_t look = 0U; look < looks; look++) {
        if(heard[look].count != turns * samples) heard[look].count = 0U;
    }
}

WindowResult vp_radio_measure(VineApp* app, uint32_t freq, uint32_t window_ms, int32_t high_dbm) {
    int8_t level[FRAME_SAMPLES];
    const uint32_t samples = window_ms / SAMPLE_DELAY_MS;
    uint32_t tick = 0U;
    WindowResult result = {.peak_dbm = RSSI_MIN_DBM, .hits = 0U, .tuned = false};
    if((samples > FRAME_SAMPLES) || !radio_listen(app, freq, RSSI_EXACT_US, samples, level, &tick)) return result;
    result.peak_dbm = vp_level_peak(level, samples);
    result.hits = vp_level_hits(level, samples, high_dbm);
    result.tuned = true;
    return result;
}
