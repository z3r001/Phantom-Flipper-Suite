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

// ---- signal classes (by kind; 2.1: no data band) ----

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

// ---- modes and scheduling ----

AppMode vp_mode_next(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m + 1U < (uint32_t)ModeCount) ? (AppMode)(m + 1U) : mode; // RIGHT on the last mode does nothing
}

AppMode vp_mode_prev(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m > 0U) ? (AppMode)(m - 1U) : mode; // LEFT on the first mode does nothing
}

static const char* const mode_tokens[ModeCount] = {
    [ModeHybrid] = "hybrid",
    [ModeMonitorUl] = "tetra",
    [ModePmr] = "pmr",
};

const char* vp_mode_token(AppMode mode) {
    return ((uint32_t)mode < (uint32_t)ModeCount) ? mode_tokens[mode] : "?";
}

bool vp_mode_from_token(const char* token, size_t length, AppMode* out) {
    for(uint32_t mode = 0; mode < (uint32_t)ModeCount; mode++) {
        if((strlen(mode_tokens[mode]) == length) && (memcmp(mode_tokens[mode], token, length) == 0)) {
            *out = (AppMode)mode;
            return true;
        }
    }
    return false;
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

static void scheduler_fill_uplink(const FrequencyList* list, uint32_t index, ChannelPick* out) {
    out->freq = vp_frequency_list_at(list, index);
    out->kind = KindUplink;
    out->index = index;
}

// The next channel of this pass, or of the first pass after it that has one. The list may have changed since the last call (a calibration
// adds to it, Clear Uplink List empties it): a position past its end only starts the next pass. The rest of a pass and three whole ones
// (UPLINK_PASSES + 1 times the list) see every entry, so the loop always finds one.
static bool scheduler_pick_uplink(Scheduler* s, const FrequencyList* list, ChannelPick* out) {
    for(uint32_t step = 0U; step < ((UPLINK_PASSES + 1U) * list->count); step++) {
        if(s->uplink >= list->count) {
            s->uplink = 0U;
            s->pass = (s->pass + 1U) % UPLINK_PASSES;
        }
        const uint32_t index = s->uplink++;
        if((list->uplink[index] % UPLINK_PASSES) != s->pass) continue;
        scheduler_fill_uplink(list, index, out);
        return true;
    }
    return false; // an empty list
}

static void scheduler_pick_pmr(Scheduler* s, ChannelPick* out) {
    const uint32_t index = s->pmr % PMR_CHANNEL_COUNT;
    s->pmr = (index + PMR_STRIDE) % PMR_CHANNEL_COUNT;
    out->freq = vp_pmr_channel(index);
    out->kind = KindPmr;
    out->index = index;
}

// Chooses the next channel to measure. Returns false when there is nothing to
// measure in this mode (MONITOR_UL with an empty list).
bool vp_scheduler_next(Scheduler* s, AppMode mode, const FrequencyList* list, ChannelPick* out) {
    switch(mode) {
    case ModeMonitorUl:
        return scheduler_pick_uplink(s, list, out);
    case ModePmr:
        scheduler_pick_pmr(s, out);
        return true;
    case ModeHybrid:
        if((list->count == 0U) || s->hybrid_pmr_turn) {
            s->hybrid_pmr_turn = false;
            scheduler_pick_pmr(s, out);
            return true;
        }
        s->hybrid_pmr_turn = true;
        return scheduler_pick_uplink(s, list, out);
    default:
        return false;
    }
}
