/**
 * vp_radio_tx.h - one transmission = one alert: what the radio worker tells the owner about the transmissions it follows
 *
 * Layer: 2 (workers)
 * Called by the radio thread only. Feeds everything the scan hears into the tracker (core/vp_txtrack.h, the state in VineApp.tx) and acts
 * on its verdict: a new transmission is announced ONCE and at once (the banner, LED / vibration, the siren when it is due, one radar
 * event), then the radio finds out its channel; the "Alert" line follows TX_NAMED_MS later; a re-alert of its anchor is a "Still active"
 * line; a louder look moves the LAST bar and the banner; the end is one "Activity ended" line.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_look.h"
#include "core/vp_txtrack.h"
#include "platform/vp_state.h"

// What was heard in `look`, whose detector state is `state`.
void vp_radio_tx_window(VineApp* app, const VpLook* look, DetectState* state, const VpTxWindow* window);

// Once per pass of the worker: the lines of the report that are due, "Alert" and "Activity ended".
void vp_radio_tx_expire(VineApp* app);

// Clear Reports deleted the "Alert" lines of the transmissions that are still on: they get no "Activity ended" line in the new report.
void vp_radio_tx_unlog(VineApp* app);

// Another mode scans other bands. A band it leaves is closed: its transmission could never be seen to end, so it ends here, and its
// channels forget that they were active, or one that is on the air when the scan comes back would pass for the old one and raise no
// alert. What goes on in a band that `mode` scans too is not touched.
void vp_radio_tx_mode(VineApp* app, AppMode mode);

// The uplink list grew: its channels are shared out into looks anew. What was learnt about the old ones is void, and a transmission that
// waited for one of them to fall silent would never end, so it ends here.
void vp_radio_tx_new_looks(VineApp* app);

// The scan stops following the transmissions (a reset, the end of the worker): each live one gets its "Activity ended" line, then the
// tracker starts over.
void vp_radio_tx_finish(VineApp* app);

// The watchdog muted the carrier of `look`: the transmission it carried ends now (true, a copy in `ended` for the duration of the
// "Carrier muted" line); false when it carried none.
bool vp_radio_tx_muted(VineApp* app, const VpLook* look, VpTxSession* ended);
