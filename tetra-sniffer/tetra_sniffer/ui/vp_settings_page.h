/**
 * vp_settings_page.h - the texts that open under a row of the settings: About, and a report under Read Reports
 *
 * Layer: 3 (ui)
 * Main thread only. One of the two is open at a time. It lives on the heap while it is open: the main thread builds it (the facts of
 * the Flipper and the card are read first, outside every lock) and hangs it on the model, the GUI thread lays it out when it draws.
 */
#pragma once

#include "platform/vp_reports.h"
#include "platform/vp_state.h"
#include "ui/vp_settings_draw.h"

// The row a text is open under, SettingsItemCount while none is.
SettingsItem vp_settings_page_item(VineApp* app);

// Opens About, or closes it.
void vp_settings_page_about(VineApp* app);

// Shows the report `pick`: the newest opens the text, the older and the newer one take its place (nothing happens at the last one).
void vp_settings_page_report(VineApp* app, VpReportPick pick);

// Closes whichever is open and gives its memory back.
void vp_settings_page_close(VineApp* app);

// The open About text in another language. Called with the settings model locked (the GUI thread is not drawing then).
void vp_settings_page_fill(SettingsAccordion* accordion, VpLanguage language);
