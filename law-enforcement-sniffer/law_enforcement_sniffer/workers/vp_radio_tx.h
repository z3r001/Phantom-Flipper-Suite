/**
 * vp_radio_tx.h - one transmission = one alert: what the radio worker tells the owner about the transmissions it follows
 *
 * Layer: 2 (workers)
 * Called by the radio thread only. Feeds every measured window into the tracker (core/vp_txtrack.h, the state in VineApp.tx) and acts
 * on its verdict: a new transmission is centred on its strongest grid neighbour (measured at once, a whole TETRA frame each) and then
 * announced ONCE (the banner, LED / vibration, the siren when it is due, one radar event, one "Alert" line); a re-alert of its anchor is
 * a "Still active" line; a stronger channel moves the LAST bar and the banner; the end is one "Activity ended" line.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_channels.h"
#include "core/vp_txtrack.h"
#include "platform/vp_state.h"

// One window of `pick`: `high` is the threshold it was judged against.
void vp_radio_tx_window(VineApp* app, const ChannelPick* pick, const VpTxWindow* window, int32_t high);

// Once per pass of the worker: the transmissions that ended get their "Activity ended" line.
void vp_radio_tx_expire(VineApp* app);

// Clear Reports deleted the "Alert" lines of the transmissions that are still on: they get no "Activity ended" line in the new report.
void vp_radio_tx_unlog(VineApp* app);

// Another mode scans other bands. A band it leaves is closed: its transmission could never be seen to end, so it ends here, and its
// channels forget that they were active, or one that is on the air when the scan comes back would pass for the old one and raise no
// alert. What goes on in a band that `mode` scans too is not touched.
void vp_radio_tx_mode(VineApp* app, AppMode mode);

// The scan stops following the transmissions (a reset, the end of the worker): each live one gets its "Activity ended" line, then the
// tracker starts over.
void vp_radio_tx_finish(VineApp* app);

// The watchdog muted `pick`: the transmission it carried ends now (true, a copy in `ended` for the duration of the "Carrier muted"
// line); false when it carried none.
bool vp_radio_tx_muted(VineApp* app, const ChannelPick* pick, VpTxSession* ended);
