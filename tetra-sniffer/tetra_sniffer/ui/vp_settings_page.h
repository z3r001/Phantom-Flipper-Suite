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

// True while a report is open, and not only the line that there is none.
bool vp_settings_page_has_report(VineApp* app);

// OK on an open report: the tag holds the link to its page, or the plain text, and back.
void vp_settings_page_switch(VineApp* app);

// The open report is no NFC tag any more, its text stays.
void vp_settings_page_untag(VineApp* app);

// Every tick while the settings are open: a phone that has read the report is felt, and seen in the bar.
void vp_settings_page_tick(VineApp* app);

// Opens About, or closes it.
void vp_settings_page_about(VineApp* app);

// Shows the report `pick`: the newest opens the text, the older and the newer one take its place (nothing happens at the last one).
// With no report open yet, it is the newest whatever was asked. The report on the screen is also an NFC tag (platform/vp_nfc.h).
void vp_settings_page_report(VineApp* app, VpReportPick pick);

// Closes whichever is open and gives its memory back.
void vp_settings_page_close(VineApp* app);

// The open About text in another language. Called with the settings model locked (the GUI thread is not drawing then).
void vp_settings_page_fill(SettingsAccordion* accordion, VpLanguage language);
