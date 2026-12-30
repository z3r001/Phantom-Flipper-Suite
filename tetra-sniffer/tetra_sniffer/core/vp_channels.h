/**
 * vp_channels.h - channel grids, the uplink list and the operating modes
 *
 * Layer: 0 (core, pure)
 * TETRA downlink grid (390.0125 .. 394.9875 MHz, 25 kHz), the matching uplink grid (downlink - 10 MHz), the 16 PMR446 channels
 * and the saved uplink list. How the radio visits them is in core/vp_look.h.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_config.h"

// The operating modes, in the order of the screen: UP / DOWN of the radar move along this order and STOP at both ends, there
// is no wrap. The value of a mode is its position (the settings row "Mode" uses it as its value index). The discovery of the
// stations is no mode: it is part of the full calibration, which sweeps the 200 downlink channels and saves the uplink of every
// carrier it confirms.
typedef enum {
    ModeHybrid = 0, // the saved uplinks and PMR446 in turns. The mode of the first start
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

// What kind of signal a channel carries, decided by its kind: every TETRA channel is VOICE.
typedef enum {
    SignalVoice = 0,
    SignalPmr,
    SignalClassCount,
} SignalClass;

// An uplink is kept as its index on the uplink grid (one byte, vp_channel_frequency(KindUplink, index) is its frequency), not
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
    uint32_t index; // its place on the grid of its band
} ChannelPick;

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
uint32_t vp_window_ms_for_kind(ChannelKind kind);
