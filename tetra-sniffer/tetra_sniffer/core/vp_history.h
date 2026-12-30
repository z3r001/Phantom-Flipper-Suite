/**
 * vp_history.h - the last transmissions of the session, for LEFT / RIGHT of the radar
 *
 * Layer: 0 (core, pure)
 * The radar shows one hit, the last one; what came before it was in the report on the card only. This ring keeps the last HISTORY_MAX
 * transmissions, TETRA and PMR446, as they were announced: a base station that a calibration found is no transmission. A transmission
 * that is on the air follows its centre and its peak like the LAST bar does, and gets its duration when it ends.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_datetime.h"
#include "core/vp_telemetry.h"

#define HISTORY_MAX 16U

typedef struct {
    uint32_t freq_hz;
    uint32_t lasted_ms; // when it is over
    uint8_t hour, minute, second; // of its alert, by the clock of the Flipper
    int8_t rssi_dbm; // its peak
    uint8_t band; // VpHitBand
    bool on_air;
} VpHit;

typedef struct {
    VpHit hit[HISTORY_MAX];
    uint32_t total; // how many there were in the session: the newest one is hit[(total - 1) % HISTORY_MAX]
} VpHistory;

// A new transmission, heard first on `freq_hz` at `when`. Anything but VpHitTetraUl and VpHitPmr is ignored.
void vp_history_add(VpHistory* history, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm, const VpDateTime* when);
// The one of `band` that is on the air: its channel, its peak so far.
void vp_history_follow(VpHistory* history, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm);
// ... it is over.
void vp_history_end(VpHistory* history, VpHitBand band, uint32_t lasted_ms);

// How many can be shown (at most HISTORY_MAX), and number `back` of them, 1 = the newest. NULL for one that is not there.
uint32_t vp_history_count(const VpHistory* history);
const VpHit* vp_history_at(const VpHistory* history, uint32_t back);

// Where the owner is after LEFT (`older`) or RIGHT: 0 = the live radar, then 1 = the newest .. `count` = the oldest. From the live radar
// both keys open the newest one (the page says so when there is none yet); RIGHT on the newest one goes back to the live radar; the oldest
// one is the end.
uint32_t vp_history_step(uint32_t at, uint32_t count, bool older);
