/**
 * vp_channels.h - channel grids, the uplink list, operating modes and the scan scheduler
 *
 * Layer: 0 (core, pure)
 * TETRA downlink grid (390.0125 .. 394.9875 MHz, 25 kHz), the matching uplink grid
 * (downlink - 10 MHz), the 16 PMR446 channels, the saved uplink list and the scheduler that
 * decides which channel the radio worker measures next (2.1: every uplink in turn, there is no data band any more).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_config.h"

// The operating modes, in the order of the screen (1.0): LEFT / RIGHT move along this order and STOP at both ends, there
// is no wrap. The value of a mode is its position (the settings row "Mode" uses it as its value index).
// The downlink discovery is not a mode any more: it is part of the full calibration (BACK short, "Calibrate + discover"), which
// sweeps the 200 downlink channels and saves the uplink of every carrier it confirms.
typedef enum {
    ModeHybrid = 0, // alternate: one saved uplink, one PMR channel. The mode of every start.
    ModeMonitorUl, // "Tetra": watch the saved uplinks, alert on activity
    ModePmr, // watch the 16 PMR446 channels
    ModeCount,
} AppMode;

#define MODE_AT_START ModeHybrid

typedef enum {
    KindDownlink = 0,
    KindUplink,
    KindPmr,
    KindCount,
} ChannelKind;

// What kind of signal a channel carries, decided by its kind (2.1: every TETRA channel is VOICE, there is no data band any more).
typedef enum {
    SignalVoice = 0,
    SignalPmr,
    SignalClassCount,
} SignalClass;

// 2.3: an uplink is kept as its index on the uplink grid (one byte, vp_channel_frequency(KindUplink, index) is its frequency), not
// as Hz: 204 B instead of 804 B in the app. Only grid frequencies are ever admitted (vp_frequency_list_add checks vp_uplink_is_valid),
// so nothing is lost; read an entry with vp_frequency_list_at().
typedef struct {
    uint8_t uplink[MAX_FREQUENCIES]; // grid index of each uplink, in the order they were added
    uint32_t count;
} FrequencyList;

// The list is copied and cleared as plain memory (struct assignment, memset). Adding a
// pointer or a lock to it would turn those into shallow copies: stop the build instead.
_Static_assert(
    sizeof(FrequencyList) == (MAX_FREQUENCIES + sizeof(uint32_t)),
    "FrequencyList must stay a plain byte array of grid indices plus a count");
_Static_assert(CHANNEL_COUNT <= 256UL, "a grid index must fit in a byte");

typedef struct {
    uint32_t freq;
    ChannelKind kind;
    uint32_t index; // index inside the list of that kind
} ChannelPick;

// The receive filter (58 kHz) is wider than a channel, so a transmission is also heard on the channels next to its own (+-1 TETRA
// channel, +-2 PMR channels). Visited side by side, those channels look three (five) times in a row at the same handset and then not
// again for a whole tour, and a short press falls into that gap. So neighbours are visited far apart: a tour of the uplinks takes
// UPLINK_PASSES passes over the list, each over the channels of one residue of the grid index, and the PMR channels are taken in steps
// of PMR_STRIDE. Every channel still gets exactly one window per tour: the longest time without a look at a handset drops to about a
// third for nothing.
#define UPLINK_PASSES 3U
#define PMR_STRIDE    5U
_Static_assert((PMR_STRIDE % 2U) == 1U && (PMR_CHANNEL_COUNT & (PMR_CHANNEL_COUNT - 1U)) == 0U, "An odd step visits all 16 channels before it repeats one");

typedef struct {
    uint32_t uplink; // the position in the list where the pass goes on
    uint32_t pass; // the residue of the grid index this pass visits (0 .. UPLINK_PASSES - 1)
    uint32_t pmr;
    bool hybrid_pmr_turn;
} Scheduler;

uint32_t vp_scan_channel_downlink(uint32_t index);
uint32_t vp_pmr_channel(uint32_t index);
uint32_t vp_channel_count(ChannelKind kind);
// Uplink grid index i is the downlink channel i minus the duplex offset.
uint32_t vp_channel_frequency(ChannelKind kind, uint32_t index);
bool vp_uplink_is_valid(uint32_t uplink);

SignalClass vp_signal_class(ChannelKind kind, uint32_t freq);

void vp_frequency_list_clear(FrequencyList* list);
bool vp_frequency_list_contains(const FrequencyList* list, uint32_t uplink);
// The frequency (Hz) of entry `i` (i < list->count).
uint32_t vp_frequency_list_at(const FrequencyList* list, uint32_t i);
// Appends an uplink. Returns true only when the list actually changed.
bool vp_frequency_list_add(FrequencyList* list, uint32_t uplink);

// The next / previous mode in the order of the enum. The last mode stays the last and the first stays the first (no wrap);
// a value that is not a mode gives MODE_AT_START.
AppMode vp_mode_next(AppMode mode);
AppMode vp_mode_prev(AppMode mode);
const char* vp_mode_name(AppMode mode); // the name in the logs (English, fixed); the screens name a mode in core/vp_lang.c
// 2.0: the value of a mode in settings.cfg (saved_mode=, core/vp_prefs.h): "hybrid", "tetra", "pmr"; "?" out of range.
const char* vp_mode_token(AppMode mode);
// The mode of a settings.cfg value (exact, lower case); false for anything else.
bool vp_mode_from_token(const char* token, size_t length, AppMode* out);
uint32_t vp_window_ms_for_kind(ChannelKind kind);

// Chooses the next channel to measure. Returns false when there is nothing to measure in this
// mode (MONITOR_UL with an empty list).
bool vp_scheduler_next(Scheduler* s, AppMode mode, const FrequencyList* list, ChannelPick* out);
