/**
 * vp_nfc.h - a report handed to a phone: the Flipper answers as an NFC tag that holds it
 *
 * Layer: 1 (platform)
 * Main thread: prepare, start, take, stop. The answers are given by the NFC thread of the firmware, from memory that does not change
 * while it runs (core/vp_tag.h). Nothing is sent by itself: a tag is silent until a reader within a few centimetres turns its field on.
 * The radar goes on listening. Only while a phone asks its questions the radio worker rests (NFC_REST_MS): the field would reach the
 * measurements, and the internal radio shares the SPI bus of the NFC chip.
 */
#pragma once

#include <stdbool.h>

#include "core/vp_sheet.h"
#include "platform/vp_state.h"

typedef struct VpNfc VpNfc;

// The memory of a tag, before its report is read. NULL: the heap does not give it, or another program holds the NFC chip.
VpNfc* vp_nfc_prepare(VpLanguage language);

// Where the text of the report goes while it is read (platform/vp_reports.h), when the tag is to hold the text.
VpSheet* vp_nfc_sheet(VpNfc* nfc);

// The report `name` has been read: begins to answer, with the link that carries the file, or with the plain text, which needs no
// network (app->nfc_text). False when the card does not give the file.
bool vp_nfc_start(VineApp* app, VpNfc* nfc, const VpReader* reader, const char* name);

// A phone has read the report to its end, since the last call.
bool vp_nfc_take_read(VpNfc* nfc);

// Stops answering and gives everything back. NULL is accepted.
void vp_nfc_stop(VpNfc* nfc);
