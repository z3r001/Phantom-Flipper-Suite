#include "core/vp_channels.h"

#include <string.h>

// ---- grid ----

uint32_t vp_scan_channel_downlink(uint32_t index) {
    return DOWNLINK_START + ((index % CHANNEL_COUNT) * DOWNLINK_STEP);
}

uint32_t vp_pmr_channel(uint32_t index) {
    return PMR_START + ((index % PMR_CHANNEL_COUNT) * PMR_STEP);
}

uint32_t vp_channel_count(ChannelKind kind) {
    return (kind == KindPmr) ? PMR_CHANNEL_COUNT : CHANNEL_COUNT;
}

// Uplink grid index i is the downlink channel i minus the duplex offset.
uint32_t vp_channel_frequency(ChannelKind kind, uint32_t index) {
    switch(kind) {
    case KindUplink:
        return vp_scan_channel_downlink(index) - UPLINK_OFFSET;
    case KindPmr:
        return vp_pmr_channel(index);
    default:
        return vp_scan_channel_downlink(index);
    }
}

bool vp_uplink_is_valid(uint32_t uplink) {
    return (uplink >= UPLINK_MIN) && (uplink <= UPLINK_MAX) &&
           (((uplink - UPLINK_MIN) % DOWNLINK_STEP) == 0UL);
}

// ---- signal classes ----

SignalClass vp_signal_class(ChannelKind kind, uint32_t freq) {
    (void)freq;
    if(kind == KindPmr) return SignalPmr;
    return SignalVoice;
}

// ---- uplink list ----

void vp_frequency_list_clear(FrequencyList* list) {
    memset(list, 0, sizeof(*list));
}

uint32_t vp_frequency_list_at(const FrequencyList* list, uint32_t i) {
    return vp_channel_frequency(KindUplink, list->uplink[i]);
}

bool vp_frequency_list_contains(const FrequencyList* list, uint32_t uplink) {
    if(!vp_uplink_is_valid(uplink)) return false; // only grid frequencies are ever in the list
    const uint8_t index = (uint8_t)((uplink - UPLINK_MIN) / DOWNLINK_STEP);
    for(uint32_t i = 0; i < list->count; i++) {
        if(list->uplink[i] == index) {
            return true;
        }
    }
    return false;
}

// Appends an uplink. Returns true only when the list actually changed.
bool vp_frequency_list_add(FrequencyList* list, uint32_t uplink) {
    if(!vp_uplink_is_valid(uplink)) return false;
    if(vp_frequency_list_contains(list, uplink)) return false;
    if(list->count >= MAX_FREQUENCIES) return false;
    list->uplink[list->count] = (uint8_t)((uplink - UPLINK_MIN) / DOWNLINK_STEP);
    list->count++;
    return true;
}

// ---- modes ----

AppMode vp_mode_next(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m + 1U < (uint32_t)ModeCount) ? (AppMode)(m + 1U) : mode; // the last mode stays
}

AppMode vp_mode_prev(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m > 0U) ? (AppMode)(m - 1U) : mode; // the first mode stays
}

const char* vp_mode_name(AppMode mode) {
    switch(mode) {
    case ModeMonitorUl:
        return "MONITOR_UL";
    case ModeHybrid:
        return "HYBRID";
    case ModePmr:
        return "PMR";
    default:
        return "?";
    }
}

uint32_t vp_window_ms_for_kind(ChannelKind kind) {
    switch(kind) {
    case KindUplink:
        return MONITOR_WINDOW_MS;
    case KindPmr:
        return PMR_WINDOW_MS;
    default:
        return SCAN_WINDOW_MS;
    }
}
