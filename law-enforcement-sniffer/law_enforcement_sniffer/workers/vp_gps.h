/**
 * vp_gps.h - the GPS module on the USART of the GPIO header (2.0): its position in the session log
 *
 * Layer: 2 (workers)
 * Runs only while Settings -> GPS is On (gps=on in settings.cfg, Off by default): the main thread's tick starts it when the switch
 * turns on and stops it when it turns off (app/vp_app.c), so a Flipper without a GPS module gives it no RAM, no thread and no
 * USART. "Works only with an external dev board": the module is wired to the header (pin 13 = TX of the Flipper to the module's
 * RX, pin 14 = RX of the Flipper from the module's TX, GND, 3V3 on pin 9 or 5 V on pin 1).
 *
 * vp_gps_start(), in this order: the 5 V of the header switched on through the power service when it was off (and only then
 * switched off again), the expansion service disabled (it listens on the same USART for expansion modules), the USART acquired
 * (another program may hold it: then everything is given back at once and NULL returned: the row says "Busy"), set to
 * GPS_BAUD, a stream buffer of GPS_RX_BUFFER bytes, the GPS thread ("LesGps", GPS_THREAD_STACK) and last the receive interrupt,
 * which only moves each byte into the stream buffer. The thread reads the bytes, assembles the sentences (core/vp_nmea.c) and
 * publishes every GGA / RMC into the shared state (state_lock), with the tick of the sentence; nothing else.
 * vp_gps_stop(), the other way round: the interrupt first (no byte arrives any more), the thread asked to end and joined, the
 * USART set back and released, the expansion service enabled, the stream buffer freed, the 5 V switched off when this app
 * switched it on, the position forgotten (the log's columns are empty from then on).
 */
#pragma once

#include <stdbool.h>

#include "platform/vp_state.h"

typedef struct VpGps VpGps;

// Main thread. NULL when the USART is held by another program (everything taken is given back, state: gps_busy).
VpGps* vp_gps_start(VineApp* app);

// Main thread: stops and frees everything vp_gps_start() took. NULL is accepted (nothing to stop).
void vp_gps_stop(VineApp* app, VpGps* gps);
