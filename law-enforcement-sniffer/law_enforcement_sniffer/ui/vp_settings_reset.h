/**
 * vp_settings_reset.h - the Reset Settings row (2.1): every choice of the settings screen goes back to its default
 *
 * Layer: 3 (ui, the main thread)
 */
#pragma once

#include "platform/vp_state.h"

// Puts every choice back to its default, each one through the setter its own row uses (so the radar, the GPS, the debug trace
// and the stealth mode follow exactly as if the owner had changed the rows by hand): Mode Hybrid, Auto Scan Off, Threshold
// Auto, Sensitivity +6 dB, Manual Level -80 dBm, Mute Off, Stealth Off, Siren Volume Medium, CSV Log On, GPS Off, Debug Trace Off.
// The language is applied by the caller first (it swaps the pack of the settings view). Then it queues the deletion of
// settings.cfg (the radio worker deletes it) and gives a short confirmation beep unless the alerts were muted or the stealth mode
// was on. uplink.cfg stays.
void vp_settings_reset_defaults(VineApp* app);
