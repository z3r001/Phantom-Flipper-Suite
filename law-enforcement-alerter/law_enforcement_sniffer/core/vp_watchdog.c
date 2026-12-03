#include "core/vp_watchdog.h"

#include <string.h>

// Ticks since `then`: unsigned arithmetic modulo 2^32, so it stays right when the tick counter wraps.
static uint32_t watchdog_age(uint32_t now, uint32_t then) {
    return now - then;
}

static FreqWatchdogEntry* watchdog_find(FreqWatchdog* watchdog, uint32_t frequency) {
    for(uint32_t i = 0U; i < WATCHDOG_ENTRIES; i++) {
        if(watchdog->entry[i].frequency == frequency) return &watchdog->entry[i];
    }
    return NULL;
}

// The entry that makes room for a new frequency: a free one; else the one of no use (a run that an absence has ended, a muted
// carrier that is released by now) that has waited longest; else the oldest run that is still going. A muted carrier that is
// still there is never given up: NULL when the whole table is made of those.
static FreqWatchdogEntry*
    watchdog_victim(FreqWatchdog* watchdog, uint32_t now, const FreqWatchdogSpans* spans) {
    FreqWatchdogEntry* victim = NULL;
    bool victim_of_no_use = false;
    uint32_t victim_age = 0U;
    for(uint32_t i = 0U; i < WATCHDOG_ENTRIES; i++) {
        FreqWatchdogEntry* entry = &watchdog->entry[i];
        if(entry->frequency == 0U) return entry;
        const uint32_t age = watchdog_age(now, entry->last_seen_tick);
        const bool muted_and_there = entry->is_muted && (age <= spans->release_ticks);
        if(muted_and_there) continue;
        const bool of_no_use = entry->is_muted || (age >= spans->continuity_ticks);
        const bool better = (victim == NULL) || (of_no_use && !victim_of_no_use) ||
                            ((of_no_use == victim_of_no_use) && (age > victim_age));
        if(better) {
            victim = entry;
            victim_of_no_use = of_no_use;
            victim_age = age;
        }
    }
    return victim;
}

void vp_watchdog_reset(FreqWatchdog* watchdog) {
    memset(watchdog, 0, sizeof(*watchdog));
}

WatchdogVerdict vp_watchdog_visit(
    FreqWatchdog* watchdog,
    uint32_t frequency,
    bool above,
    uint32_t now,
    const FreqWatchdogSpans* spans) {
    WatchdogVerdict verdict = {.muted = false, .event = WatchdogEventNone};

    // No window of any frequency for longer than the release span: nothing was seen above a threshold for that long, so every
    // entry is released (a calibration, a report written to the card, any stop of the scan).
    if(watchdog_age(now, watchdog->last_visit_tick) > spans->release_ticks) {
        memset(watchdog->entry, 0, sizeof(watchdog->entry));
    }
    watchdog->last_visit_tick = now;
    if(frequency == 0U) return verdict;

    FreqWatchdogEntry* entry = watchdog_find(watchdog, frequency);

    if(!above) {
        // A window that found the carrier absent: this is where an absence is judged (see the header).
        if(entry == NULL) return verdict;
        const uint32_t absent = watchdog_age(now, entry->last_seen_tick);
        if(!entry->is_muted) {
            if(absent >= spans->continuity_ticks) memset(entry, 0, sizeof(*entry)); // the run is over
        } else if(absent > spans->release_ticks) {
            memset(entry, 0, sizeof(*entry));
            verdict.event = WatchdogEventReleased;
        } else {
            verdict.muted = true; // gone for less than the release span: still the muted carrier
        }
        return verdict;
    }

    if(entry == NULL) {
        entry = watchdog_victim(watchdog, now, spans);
        if(entry != NULL) {
            entry->frequency = frequency;
            entry->first_seen_tick = now;
            entry->last_seen_tick = now;
            entry->is_muted = false;
        }
        return verdict;
    }

    entry->last_seen_tick = now;
    if(!entry->is_muted && (watchdog_age(now, entry->first_seen_tick) > spans->mute_after_ticks)) {
        entry->is_muted = true;
        verdict.event = WatchdogEventMuted;
    }
    verdict.muted = entry->is_muted;
    return verdict;
}

bool vp_watchdog_is_muted(FreqWatchdog* watchdog, uint32_t frequency) {
    const FreqWatchdogEntry* entry = (frequency != 0U) ? watchdog_find(watchdog, frequency) : NULL;
    return (entry != NULL) && entry->is_muted;
}
