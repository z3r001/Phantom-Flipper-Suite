#include "core/vp_history.h"

#include "core/vp_util.h"

// The transmission of `band` that is on the air: the newest one of the band, or none.
static VpHit* history_live(VpHistory* history, VpHitBand band) {
    for(uint32_t back = 1U; back <= vp_history_count(history); back++) {
        VpHit* hit = &history->hit[(history->total - back) % HISTORY_MAX];
        if(hit->band == (uint8_t)band) return hit->on_air ? hit : NULL;
    }
    return NULL;
}

void vp_history_add(VpHistory* history, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm, const VpDateTime* when) {
    if((band != VpHitTetraUl) && (band != VpHitPmr)) return;
    history->hit[history->total % HISTORY_MAX] = (VpHit){
        .freq_hz = freq_hz, .lasted_ms = 0U, .hour = when->hour, .minute = when->minute, .second = when->second,
        .rssi_dbm = (int8_t)vp_clamp_i32(rssi_dbm, RSSI_MIN_DBM, RSSI_MAX_DBM), .band = (uint8_t)band, .on_air = true};
    history->total++;
}

void vp_history_follow(VpHistory* history, VpHitBand band, uint32_t freq_hz, int32_t rssi_dbm) {
    VpHit* hit = history_live(history, band);
    if(hit == NULL) return;
    hit->freq_hz = freq_hz;
    if(rssi_dbm > hit->rssi_dbm) hit->rssi_dbm = (int8_t)vp_clamp_i32(rssi_dbm, RSSI_MIN_DBM, RSSI_MAX_DBM);
}

void vp_history_end(VpHistory* history, VpHitBand band, uint32_t lasted_ms) {
    VpHit* hit = history_live(history, band);
    if(hit == NULL) return;
    hit->on_air = false;
    hit->lasted_ms = lasted_ms;
}

uint32_t vp_history_count(const VpHistory* history) {
    return (history->total < HISTORY_MAX) ? history->total : HISTORY_MAX;
}

const VpHit* vp_history_at(const VpHistory* history, uint32_t back) {
    if((back == 0U) || (back > vp_history_count(history))) return NULL;
    return &history->hit[(history->total - back) % HISTORY_MAX];
}

uint32_t vp_history_step(uint32_t at, uint32_t count, bool older) {
    if(at == 0U) return 1U;
    if(!older) return at - 1U;
    return (at < count) ? (at + 1U) : at;
}
