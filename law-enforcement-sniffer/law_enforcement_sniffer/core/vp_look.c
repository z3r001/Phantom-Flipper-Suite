#include "core/vp_look.h"

uint32_t vp_look_uplink(const FrequencyList* list, uint32_t wanted, VpLook* out) {
    uint8_t listed[(CHANNEL_COUNT + 7U) / 8U] = {0}; // the list keeps the order in which its channels were found
    for(uint32_t i = 0U; i < list->count; i++) listed[list->uplink[i] / 8U] |= (uint8_t)(1U << (list->uplink[i] % 8U));

    uint32_t looks = 0U;
    uint32_t place = 0U;
    bool open = false; // the channel before this one began a look that has room for this one
    for(uint32_t channel = 0U; channel < CHANNEL_COUNT; channel++) {
        if((listed[channel / 8U] & (1U << (channel % 8U))) == 0U) {
            open = false;
            continue;
        }
        if(open) {
            if(looks == wanted + 1U) {
                out->count = 2U;
                out->freq += DOWNLINK_STEP / 2U;
            }
        } else {
            if(looks == wanted) {
                *out = (VpLook){.freq = vp_channel_frequency(KindUplink, channel), .kind = KindUplink,
                                .first = (uint8_t)channel, .count = 1U, .place = (uint8_t)place};
            }
            looks++;
        }
        open = !open;
        place++;
    }
    return looks;
}

VpLook vp_look_pmr(uint32_t index) {
    const uint32_t first = (index % PMR_LOOKS) * PMR_LOOK_CHANNELS;
    return (VpLook){.freq = vp_pmr_channel(first) + (((PMR_LOOK_CHANNELS - 1U) * PMR_STEP) / 2U), .kind = KindPmr,
                    .first = (uint8_t)first, .count = PMR_LOOK_CHANNELS, .place = (uint8_t)first};
}

uint32_t vp_look_slot(const VpLook* look) {
    return look->first / 2U;
}

ChannelPick vp_look_channel(const VpLook* look, uint32_t offset) {
    const uint32_t index = look->first + ((offset < look->count) ? offset : 0U);
    return (ChannelPick){.freq = vp_channel_frequency(look->kind, index), .kind = look->kind, .index = index};
}

VpSearch vp_search_begin(const VpLook* look) {
    return (VpSearch){.channel = look->first + ((look->count - 1U) / 2U), .tilt = 0, .quiet = 0, .steps = 0U, .back = false};
}

bool vp_search_step(VpSearch* search, int32_t below_side, int32_t above_side, bool listed, uint32_t channels) {
    const int32_t tilt = below_side - above_side;
    const bool below = (tilt > 0);
    if(search->back) { // is there still somebody on the channel below?
        if(tilt > TX_BALANCE) search->channel--;
        return false;
    }
    // The last step led to a channel where nobody is expected, and nobody is heard. Either a handset is there and faint: on its own channel
    // both sides hear it 9 dB weaker. Or the key was released meanwhile: the end of the last burst was heard on the side that listens
    // first and nowhere else, and the handset seemed to be a channel lower than it is. One step back the difference shows.
    if(!listed && (search->tilt > 0) && ((below ? below_side : above_side) <= search->quiet + TX_GONE)) {
        search->back = true;
        search->channel++;
        return true;
    }
    search->quiet = below ? above_side : below_side;
    if((tilt <= TX_BALANCE) && (tilt >= -TX_BALANCE)) return false; // even: this is the channel
    if((search->tilt != 0) && (below != (search->tilt > 0))) { // tipped over: it is this one or the one before
        if(((below ? tilt : -tilt) > (below ? -search->tilt : search->tilt))) search->channel += below ? -1 : 1;
        return false;
    }
    if((++search->steps >= TX_CENTER_STEPS) || (below ? (search->channel == 0U) : (search->channel + 1U >= channels))) return false;
    search->channel += below ? -1 : 1;
    search->tilt = tilt;
    return true;
}

// A strong handset is heard in the look beside its own too. So a tour takes every other look and then the ones between them: the neighbour
// gets its chance half a tour later, not at the same moment. With an odd number of looks the last one shares its frame with the first one
// of the next tour, so no turn is ever left empty.
static bool scheduler_pick_uplinks(Scheduler* s, const FrequencyList* list, VpHand* out) {
    const uint32_t looks = vp_look_uplink(list, CHANNEL_COUNT, NULL); // the number only
    if(looks == 0U) return false;
    out->count = (looks < HAND_LOOKS) ? looks : HAND_LOOKS;
    for(uint32_t i = 0U; i < out->count; i++) {
        if(s->uplink >= looks) s->uplink = 0U; // the end of the tour, or a list that has shrunk
        const uint32_t twice = 2U * s->uplink;
        (void)vp_look_uplink(list, (twice < looks) ? twice : ((twice - looks) | 1U), &out->look[i]);
        s->uplink++;
    }
    return true;
}

bool vp_scheduler_next(Scheduler* s, AppMode mode, const FrequencyList* list, VpHand* out) {
    if((uint32_t)mode >= (uint32_t)ModeCount) return false;
    const bool pmr = (mode == ModePmr) || ((mode == ModeHybrid) && (s->pmr_turn || (list->count == 0U)));
    if(!pmr) {
        s->pmr_turn = true;
        return scheduler_pick_uplinks(s, list, out);
    }
    s->pmr_turn = false;
    out->look[0] = vp_look_pmr(s->pmr);
    out->count = 1U;
    s->pmr = (s->pmr + 1U) % PMR_LOOKS;
    return true;
}
