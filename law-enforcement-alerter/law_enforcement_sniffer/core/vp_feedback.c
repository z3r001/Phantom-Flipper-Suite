#include "core/vp_feedback.h"

#include "core/vp_channels.h"
#include "core/vp_detect.h"

uint32_t vp_sonar_interval_ms(uint8_t progress) {
    if(progress > 100U) progress = 100U;
    const uint32_t range = SONAR_START_INTERVAL_MS - SONAR_END_INTERVAL_MS;
    return SONAR_START_INTERVAL_MS - ((range * progress) / 100U);
}

void vp_calibration_plan(CalibrationPlan* plan, bool full) {
    const uint32_t dl_stride = full ? CAL_FULL_DL_STRIDE : CAL_QUICK_DL_STRIDE;
    const uint32_t ul_stride = full ? CAL_FULL_UL_STRIDE : CAL_QUICK_UL_STRIDE;
    plan->units[CalPhaseDownlink] = vp_calibration_samples(vp_channel_count(KindDownlink), dl_stride);
    plan->units[CalPhaseDiscovery] = full ? CAL_DISCOVERY_UNITS : 0U;
    plan->units[CalPhaseUplink] = vp_calibration_samples(vp_channel_count(KindUplink), ul_stride);
    plan->units[CalPhasePmr] = vp_calibration_samples(vp_channel_count(KindPmr), 1U);
    plan->total = 0U;
    for(uint32_t phase = 0; phase < (uint32_t)CalPhaseCount; phase++) plan->total += plan->units[phase];
}

uint8_t vp_calibration_progress(const CalibrationPlan* plan, CalPhase phase, uint32_t done, uint32_t of) {
    if((plan->total == 0U) || ((uint32_t)phase >= (uint32_t)CalPhaseCount)) return 100U;

    uint32_t reached = 0U;
    for(uint32_t before = 0; before < (uint32_t)phase; before++) reached += plan->units[before];

    const uint32_t weight = plan->units[phase];
    if(of == 0U) {
        reached += weight;
    } else {
        if(done > of) done = of;
        reached += (weight * done) / of; // weight <= a few hundred: no overflow
    }
    if(reached >= plan->total) return 100U;
    return (uint8_t)((reached * 100U) / plan->total);
}
