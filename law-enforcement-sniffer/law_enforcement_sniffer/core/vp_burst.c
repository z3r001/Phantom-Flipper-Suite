#include "core/vp_burst.h"

#include "core/vp_util.h"

#define LEVELS_IN_TURNS (TURNS * TURN_SAMPLES)

// The chip counts from -74 dBm in half dB (datasheet, section 17.3): dBm = steps / 2 - 74 = (steps - 148) / 2.
int32_t vp_level_dbm(int8_t steps) {
    return vp_clamp_i32(((int32_t)steps - 149) / 2, RSSI_MIN_DBM, RSSI_MAX_DBM); // one more than 148: the division cuts towards zero
}

// The last step that is not above `high_dbm`, so that a level is compared without converting it.
static int32_t level_limit(int32_t high_dbm) {
    return (2 * high_dbm) + 149;
}

int32_t vp_level_peak(const int8_t* level, uint32_t count) {
    int8_t peak = INT8_MIN;
    for(uint32_t i = 0U; i < count; i++) {
        if(level[i] > peak) peak = level[i];
    }
    return vp_level_dbm(peak);
}

uint32_t vp_level_hits(const int8_t* level, uint32_t count, int32_t high_dbm) {
    const int32_t limit = level_limit(high_dbm);
    uint32_t hits = 0U;
    for(uint32_t i = 0U; i < count; i++) {
        if(level[i] > limit) hits++;
    }
    return hits;
}

int32_t vp_burst_margin(bool manual, uint8_t sensitivity) {
    if(manual) return 0;
    const int32_t margin = MARGIN_MAX_DB - (int32_t)sensitivity;
    return 2 * ((margin > FAINT_MARGIN_MIN_DB) ? margin : FAINT_MARGIN_MIN_DB);
}

VpBurst vp_burst_in_turns(const int8_t* level, int32_t high_dbm, int32_t margin) {
    if(vp_level_hits(level, LEVELS_IN_TURNS, high_dbm) >= MIN_HITS) return VpBurstClear;
    if(margin == 0) return VpBurstNone;
    // A burst fills one turn or the edges of two, so the two quietest turns are its silence.
    int32_t low = INT32_MAX;
    int32_t next = INT32_MAX;
    for(uint32_t turn = 0U; turn < TURNS; turn++) {
        int32_t sum = 0;
        for(uint32_t i = 0U; i < TURN_SAMPLES; i++) sum += level[(turn * TURN_SAMPLES) + i];
        if(sum < low) {
            next = low;
            low = sum;
        } else if(sum < next) {
            next = sum;
        }
    }
    // What stands out by more than SUSPECT_OVER adds up, what does not takes away. One loud level is enough, or several that are not.
    const int32_t quiet = low + next; // of two turns
    const int32_t scale = 2 * (int32_t)TURN_SAMPLES;
    int32_t sum = 0;
    for(uint32_t i = 0U; i < (2U * LEVELS_IN_TURNS); i++) { // twice round: the burst may begin in the last turn
        sum += (scale * ((int32_t)level[i % LEVELS_IN_TURNS] - SUSPECT_OVER)) - quiet;
        if(sum < 0) sum = 0;
        if(sum >= scale * SUSPECT_SUM) return VpBurstFaint;
    }
    return VpBurstNone;
}

VpBurst vp_burst_in_frame(const int8_t* level, int32_t high_dbm, int32_t margin, uint32_t* at) {
    // The run of BURST_RUN levels with the largest sum.
    int32_t total = 0;
    int32_t run = 0;
    for(uint32_t i = 0U; i < FRAME_SAMPLES; i++) {
        total += level[i];
        if(i < BURST_RUN) run += level[i];
    }
    int32_t best = run;
    uint32_t start = 0U;
    for(uint32_t i = 1U; i < FRAME_SAMPLES; i++) {
        run += level[(i + BURST_RUN - 1U) % FRAME_SAMPLES] - level[i - 1U];
        if(run > best) {
            best = run;
            start = i;
        }
    }
    // Its silence is the rest of the frame without the BURST_SLOPE levels at either end of the run: the burst is longer than the run.
    int32_t rest = total - best;
    for(uint32_t i = 1U; i <= BURST_SLOPE; i++) {
        rest -= level[(start + FRAME_SAMPLES - i) % FRAME_SAMPLES] + level[(start + BURST_RUN - 1U + i) % FRAME_SAMPLES];
    }
    const int32_t rest_count = (int32_t)(FRAME_SAMPLES - BURST_RUN - (2U * BURST_SLOPE));
    const int32_t contrast = (best * rest_count) - (rest * (int32_t)BURST_RUN); // of the two means, in steps times `unit`
    const int32_t unit = (int32_t)BURST_RUN * rest_count;
    *at = (contrast >= 2 * FAINT_MARGIN_MIN_DB * unit) ? start : BURST_STEADY;

    // A click of a motor or a switch may be far louder than a handset, but it does not last. So loudness does not buy anything: a level
    // counts at most a quarter more than the margin, and eight of the ten have to agree to make the mean of the run.
    const int32_t limit = level_limit(high_dbm);
    const int32_t most = (margin * rest_count * 5) / 4;
    uint32_t over = 0U; // over the threshold
    int32_t out = 0; // out of the silence, in steps times `rest_count`
    for(uint32_t i = 0U; i < BURST_RUN; i++) {
        const int32_t one = level[(start + i) % FRAME_SAMPLES];
        const int32_t excess = (one * rest_count) - rest;
        if(one > limit) over++;
        out += (excess < most) ? excess : most;
    }
    if(over >= BURST_SOLID) return VpBurstClear;
    return ((margin != 0) && (out >= margin * unit)) ? VpBurstFaint : VpBurstNone;
}

// A frame is 170 thirds of a millisecond long, so counted in thirds nothing is rounded however many frames lie between the two.
bool vp_burst_same_slot(uint32_t before, uint32_t now) {
    const uint32_t off = (3U * (now - before)) % 170U;
    return (off <= 3U * BURST_JITTER_MS) || (off >= 170U - (3U * BURST_JITTER_MS));
}

int32_t vp_burst_loudness(const int8_t* level, uint32_t count) {
    int32_t best = 2 * INT8_MIN;
    for(uint32_t i = 0U; i < count; i++) {
        const int32_t pair = level[i] + level[(i + 1U) % count];
        if(pair > best) best = pair;
    }
    return best;
}
