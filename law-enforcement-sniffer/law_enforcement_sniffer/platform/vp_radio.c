#include "platform/vp_radio.h"

#include <furi.h>
#include <furi_hal.h>

#include "core/vp_config.h"
#include "core/vp_detect.h"
#include "core/vp_util.h"
#include "platform/vp_radio_hal.h"

// Tunes to `freq`, then samples RSSI for `window_ms`. idle() / rx() block until the
// chip reached the requested state and set_frequency() runs the PLL calibration, so
// the only extra wait needed is the RSSI/AGC settling time.
WindowResult vp_radio_measure(VineApp* app, uint32_t freq, uint32_t window_ms, int32_t high_dbm) {
    WindowResult result = {.peak_dbm = RSSI_MIN_DBM, .hits = 0U, .samples = 0U, .tuned = false};

    // The single place that tunes the radio is also the single place that guards it: the
    // internal HAL calls furi_crash() for a frequency outside the CC1101 bands.
    if(!vp_radio_hal_is_frequency_valid(app, freq)) return result;

    vp_radio_hal_idle(app);
    // 2.0: a channel the synthesizer did not lock on (or a module that could not be tuned) is not measured: an RSSI read on it
    // would be the level of another frequency, or of none.
    if(vp_radio_hal_set_frequency(app, freq) == 0U) {
        // Nothing was measured and nothing slept. A radio that locks nowhere in the band would keep this thread running for good, and the
        // timer service, which makes the long presses, runs below it: the owner could not even leave the app.
        furi_delay_tick(1U);
        return result;
    }
    result.tuned = true;
    vp_radio_hal_flush_rx(app);
    vp_radio_hal_rx(app);
    furi_delay_ms(RX_SETTLE_MS);

    const uint32_t window_ticks = furi_ms_to_ticks(window_ms);
    const uint32_t sample_ticks = furi_ms_to_ticks(SAMPLE_DELAY_MS);
    const uint32_t started = furi_get_tick();
    do {
        const int32_t dbm = vp_rssi_to_dbm(vp_radio_hal_get_rssi(app));
        if(dbm > result.peak_dbm) {
            result.peak_dbm = dbm;
        }
        if(dbm > high_dbm) {
            result.hits++;
        }
        result.samples++;
        // 1.2 audit: one sample per kernel tick. furi_delay_ms(1) is NOT 1 ms: the firmware adds a tick (furi/core/kernel.c,
        // `milliseconds += 1`), so a loop of it sampled every 2 ms and a 6 ms PMR window held 3 samples, not the 6 the design counts.
        // The settle above stays furi_delay_ms(): it must last at least RX_SETTLE_MS, and a tick delay may end at once.
        furi_delay_tick(sample_ticks);
    } while(!vp_ticks_elapsed(furi_get_tick(), started, window_ticks));

    return result;
}
