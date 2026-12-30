/**
 * vp_look.h - what one tuning of the radio covers, and in which order the scan tunes
 *
 * Layer: 0 (core, pure)
 * The narrowest receive filter of the CC1101 is 58 kHz wide, more than two TETRA channels. Tuned to the middle between two neighbours
 * it hears both whole (a channel fills 24.3 kHz, so the pair reaches 24.7 kHz to either side of the middle, 29 kHz fit), with the same
 * noise as on one of them. The same goes for four PMR446 channels. So the scan does not visit channels but LOOKS: neighbours in the list
 * share one, a channel without a listed neighbour has its own. Which channel of a look it was is asked only when something was heard
 * (workers/vp_radio_tx.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_config.h"

typedef struct {
    uint32_t freq; // where the radio is tuned: a channel, or the middle of the ones it covers
    ChannelKind kind;
    uint8_t first; // the lowest channel it covers (its place on the grid of the band)
    uint8_t count; // how many: 1 or 2 uplinks, PMR_LOOK_CHANNELS PMR channels
    uint8_t place; // of `first` among the channels that are watched, in ascending order (what the radar shows: "UL 3-4/12")
} VpLook;

// The channel after the first one of a look is either in the same look or not in the list, so two looks never begin on neighbours: there are
// at most half as many as channels, whatever the list.
#define UPLINK_LOOKS_MAX (CHANNEL_COUNT / 2U)
#define PMR_LOOKS        (PMR_CHANNEL_COUNT / PMR_LOOK_CHANNELS)
#define HAND_LOOKS       2U

// What the radio does next: two uplink looks in turns (one, when the list needs no more), or one look at PMR446.
typedef struct {
    VpLook look[HAND_LOOKS];
    uint32_t count;
} VpHand;

typedef struct {
    uint32_t uplink; // the place of the next uplink look in the tour
    uint32_t pmr; // the next PMR look
    bool pmr_turn; // HYBRID: PMR446 is next
} Scheduler;

// Look number `wanted` of the uplink list, in ascending order; returns how many looks the list needs (`out` untouched when `wanted` is
// not one of them).
uint32_t vp_look_uplink(const FrequencyList* list, uint32_t wanted, VpLook* out);
VpLook vp_look_pmr(uint32_t index);
// The place of the detector state of an uplink look: 0 .. UPLINK_LOOKS_MAX - 1, another one for every look of a list.
uint32_t vp_look_slot(const VpLook* look);
// Channel `offset` of a look, as a channel of its grid.
ChannelPick vp_look_channel(const VpLook* look, uint32_t offset);

// Which channel is it? The radio compares the two sides of a channel (core/vp_config.h, TX_SIDE_*) and follows the louder one, a channel at
// a time, until they are even or the scale tips over; then the better balanced of the last two is the one, because a crystal that is a
// little off tips every scale the same way.
typedef struct {
    uint32_t channel; // where the sides are to be compared next; once the search is over, the answer
    int32_t tilt; // what the comparison before said, 0 for none
    int32_t quiet; // the quieter side of that comparison
    uint32_t steps;
    bool back; // back on the channel the last step left, to ask once more
} VpSearch;
VpSearch vp_search_begin(const VpLook* look);
// `below_side`, `above_side`: the loudness of the two sides of search->channel, the one below heard first. `listed`: somebody may well be
// on that channel, because it is one of those that are watched. True: compare again, at the new search->channel.
bool vp_search_step(VpSearch* search, int32_t below_side, int32_t above_side, bool listed, uint32_t channels);

// Chooses what the radio does next. False when there is nothing to measure in this mode (TETRA with an empty list).
bool vp_scheduler_next(Scheduler* s, AppMode mode, const FrequencyList* list, VpHand* out);
