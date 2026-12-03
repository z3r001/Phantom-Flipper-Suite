/**
 * vp_power.h - the 5 V of the GPIO header (pin 1), shared by the parts of this app that need it (2.0): the external CC1101 and the GPS
 *
 * Layer: 1 (platform)
 * Many modules are fed from pin 1 through the regulator of their board, and one board may carry both a CC1101 and a GPS. The
 * firmware's own Sub-GHz app switches the 5 V on before it looks for an external CC1101 and keeps it on while it uses one; this
 * app does the same for both of its users, through ONE count: the first user switches the rail on when it was off (through the
 * power service, as the firmware's apps do: it re-enables the rail after a USB cable is pulled and the GPIO app shows it), the
 * last one switches it off, and only when this app was the one that switched it on. A rail that was on before (the owner's
 * "5V on GPIO", another app, a program that called the HAL directly) is never switched off. The count has its own lock: the radio
 * worker and the main thread call it.
 */
#pragma once

#include <furi.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    FuriMutex* lock;
    uint8_t users; // the parts of the app that use the rail now
    bool ours; // this app switched the rail on: the last user switches it off
} VpPower5v;

// Main thread, before any user exists / after every user is gone.
void vp_power_5v_init(VpPower5v* power);
void vp_power_5v_deinit(VpPower5v* power);

// One more user. True when this call switched the rail on (the caller lets the regulator of its module settle).
bool vp_power_5v_acquire(VpPower5v* power);
// One user less; the last one switches off a rail this app switched on.
void vp_power_5v_release(VpPower5v* power);
