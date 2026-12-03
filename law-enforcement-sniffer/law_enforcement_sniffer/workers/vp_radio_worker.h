/**
 * vp_radio_worker.h - the radio worker thread
 *
 * Layer: 2 (workers)
 * Stack 4096 B. Owns the CC1101, the scan scheduler, the detector states, calibration (workers/vp_calibration.c),
 * downlink discovery, every write of uplink.cfg and settings.cfg and the session log (the file work is in workers/vp_radio_files.c).
 */
#pragma once

#include <stdint.h>

int32_t vp_radio_worker(void* context);
