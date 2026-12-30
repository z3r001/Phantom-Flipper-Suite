#include "ui/vp_settings_page.h"

#include <furi.h>
#include <gui/view.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_lang.h"
#include "core/vp_reader.h"
#include "core/vp_settings_nav.h"
#include "platform/vp_alert.h"
#include "platform/vp_sysinfo.h"

// The text of the accordion in `language`, from the facts read when it opened: laid out again by the GUI thread at the next
// frame. Called with the model locked (the GUI thread is not drawing then).
void vp_settings_page_fill(SettingsAccordion* accordion, VpLanguage language) {
    if(accordion->item != SettingsItemAbout) return; // a report closes before the language changes
    (void)vp_about_accordion_text(language, &accordion->info, APP_VERSION_FULL, APP_BUILD_STAMP, &accordion->content);
    accordion->language = language;
    accordion->laid_out = false;
    accordion->line_count = 0U;
}

// A text for the row `item`, empty. The heap was asked before (vp_heap_allows); Furi's malloc never returns NULL (see vp_storage.c).
static SettingsAccordion* page_alloc(SettingsItem item) {
    SettingsAccordion* accordion = malloc(sizeof(SettingsAccordion));
    memset(accordion, 0, sizeof(*accordion));
    accordion->item = item;
    return accordion;
}

// Hangs `accordion` on the model, open under its row, that row selected and at the top of the window. The model is locked.
static void page_place(SettingsModel* model, SettingsAccordion* accordion) {
    model->accordion = accordion;
    // The lines are counted by the GUI thread when it lays the text out. Until then a report counts as a short one: with none, a
    // tick in between would put the window back on the disclaimer, over the report.
    model->blocks.about = 0U;
    model->blocks.report = (accordion->item == SettingsItemReadReports) ? SETTINGS_SHORT_BLOCK_LINES : 0U;
    SettingsItem rows[SettingsItemCount];
    uint16_t y[SettingsItemCount];
    const uint32_t count = vp_settings_layout(&model->values, &model->blocks, rows, y, NULL);
    model->nav.selected = accordion->item;
    model->nav.top = (accordion->item == SettingsItemAbout) ? y[count - 1U] : y[0]; // the last row, the first row
}

// Closes the accordion (if it is open) and frees it; the window goes back to the selected row.
void vp_settings_page_close(VineApp* app) {
    SettingsModel* model = view_get_model(app->settings_view);
    SettingsAccordion* accordion = model->accordion;
    model->accordion = NULL;
    model->blocks.about = 0U;
    model->blocks.report = 0U;
    (void)vp_settings_nav_move(&model->nav, &model->values, &model->blocks, 0, false);
    view_commit_model(app->settings_view, accordion != NULL);
    free(accordion);
}

// The row a text is open under, SettingsItemCount while none is.
SettingsItem vp_settings_page_item(VineApp* app) {
    SettingsModel* model = view_get_model(app->settings_view);
    const SettingsItem item = (model->accordion != NULL) ? model->accordion->item : SettingsItemCount;
    view_commit_model(app->settings_view, false);
    return item;
}

// Opens the About accordion under its row (the last one of the list), selected, at the top of the window.
static void about_open(VineApp* app) {
    if(!vp_heap_allows(sizeof(SettingsAccordion), HEAP_NAME_ACCORDION)) return; // it stays closed (HEAP_RESERVE_BYTES)
    SettingsAccordion* accordion = page_alloc(SettingsItemAbout);
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    accordion->info.radio = app->active_radio;
    accordion->info.ext_chip_version = (app->active_radio == VpRadioExternal) ? app->ext_chip_version : 0U;
    const VpLanguage language = app->prefs.language;
    furi_mutex_release(app->state_lock);
    vp_sysinfo_read(&accordion->info); // after the allocation: the free heap it shows counts the accordion itself
    SettingsModel* model = view_get_model(app->settings_view);
    vp_settings_page_fill(accordion, language);
    page_place(model, accordion);
    view_commit_model(app->settings_view, true);
    FURI_LOG_I(TAG, "About: %lu/%lu B free, min %lu, .fap %lu", accordion->info.heap_free, accordion->info.heap_total,
               accordion->info.heap_min_free, accordion->info.fap_size);
    vp_alert_vibrate_once(app); // the owner's easter egg: one short vibration when it opens (never when it closes)
}

void vp_settings_page_about(VineApp* app) {
    const SettingsItem open = vp_settings_page_item(app);
    vp_settings_page_close(app);
    if(open != SettingsItemAbout) about_open(app);
}

// Shows the report `pick` under Read Reports: opens the text, or puts another report into the open one (at the last one nothing
// happens). The card is read here, in the main thread, outside every lock; the GUI thread still draws the old text meanwhile.
void vp_settings_page_report(VineApp* app, VpReportPick pick) {
    SettingsModel* model = view_get_model(app->settings_view);
    SettingsAccordion* accordion = model->accordion;
    view_commit_model(app->settings_view, false); // only this thread opens and closes it
    VpReportPlace place;
    memset(&place, 0, sizeof(place));
    if(pick == VpReportNewest) {
        vp_settings_page_close(app); // About may be open
        accordion = NULL;
    } else if((accordion == NULL) || (accordion->item != SettingsItemReadReports)) {
        return;
    } else {
        place = accordion->report;
    }
    if(!vp_heap_allows(((accordion == NULL) ? sizeof(SettingsAccordion) : 0U) + sizeof(VpReader), HEAP_NAME_ACCORDION)) return;
    const bool found = vp_reports_find(&place, pick);
    if(!found && (pick != VpReportNewest)) return;
    VpReader* reader = malloc(sizeof(VpReader)); // for this call only
    const bool read = found && vp_reports_read(place.name, reader);
    if(accordion == NULL) accordion = page_alloc(SettingsItemReadReports);
    model = view_get_model(app->settings_view);
    const VpLanguage language = model->values.language;
    AboutAccordionText* content = &accordion->content;
    char title[READER_TITLE_MAX];
    size_t used = 0U;
    content->count = 0U;
    if(found) { // "25.12.2026 14:32 (1/12)", inverted
        vp_reader_title(place.name, title, sizeof(title));
        used = (size_t)snprintf(content->text, sizeof(content->text), "%s (%u/%u)", title, (unsigned)place.number, (unsigned)place.count) + 1U;
        content->start[0] = 0U;
        content->kind[content->count++] = (uint8_t)AboutBlockHeading;
    }
    content->start[content->count] = (uint16_t)used;
    content->kind[content->count++] = (uint8_t)AboutBlockBody;
    if(read) {
        (void)vp_reader_text(reader, language, &content->text[used], sizeof(content->text) - used);
    } else {
        snprintf(&content->text[used], sizeof(content->text) - used, "%s", vp_str(language, VpStrReportsNone));
    }
    accordion->report = place;
    accordion->language = language;
    accordion->laid_out = false;
    accordion->line_count = 0U;
    page_place(model, accordion);
    view_commit_model(app->settings_view, true);
    free(reader);
}
