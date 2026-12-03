#include "core/vp_profile.h"

DetectProfile vp_detect_profile(ChannelKind kind, uint32_t freq) {
    DetectProfile profile;
    profile.window_ms = vp_window_ms_for_kind(kind);
    profile.need = (kind == KindDownlink) ? DISCOVER_CONFIRM : DETECT_CONFIRM;
    profile.min_hits = MIN_HITS;
    (void)freq; // 2.1: every TETRA uplink has the same profile (no data band)
    return profile;
}

bool vp_profile_window_above(const DetectProfile* profile, int32_t peak_dbm, uint32_t hits, int32_t high_dbm) {
    return (hits >= profile->min_hits) && (peak_dbm > high_dbm);
}
