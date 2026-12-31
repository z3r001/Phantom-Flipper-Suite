#include "platform/vp_nfc.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_nfc.h>
#include <nfc/nfc.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_listener.h>
#include <stdlib.h>
#include <string.h>

#include "core/vp_config.h"
#include "core/vp_tag.h"
#include "platform/vp_reports.h"
#include "platform/vp_sysinfo.h"

struct VpNfc {
    VpTag tag; // the NFC thread's while it runs
    bool read; // set there, taken by the main thread (atomic)
    uint32_t* touch; // app->nfc_touch
    VpSheet sheet; // the text while the report is read
    Nfc* nfc;
    NfcListener* listener;
    BitBuffer* answer;
    char room[]; // the head and the text of the NDEF file
};

// NFC thread: one event of the reader. Nothing here waits: the phone gives up after a few hundredths of a second.
static NfcCommand nfc_answer(NfcGenericEvent event, void* context) {
    VpNfc* nfc = context;
    const Iso14443_4aListenerEvent* what = event.event_data;
    if(what->type != Iso14443_4aListenerEventTypeReceivedData) { // the phone went away: the next one begins from the start
        nfc->tag.selected = TagNothing;
        return NfcCommandContinue;
    }
    __atomic_store_n(nfc->touch, furi_get_tick() | 1U, __ATOMIC_RELEASE); // never 0: that is "none yet"
    uint8_t answer[TAG_ANSWER_MAX];
    const size_t len = vp_tag_answer(&nfc->tag, bit_buffer_get_data(what->data->buffer), bit_buffer_get_size_bytes(what->data->buffer), answer, sizeof(answer));
    bit_buffer_copy_bytes(nfc->answer, answer, len);
    const bool sent = iso14443_4a_listener_send_block(event.instance, nfc->answer) == Iso14443_4aErrorNone;
    if(sent && nfc->tag.read) __atomic_store_n(&nfc->read, true, __ATOMIC_RELEASE);
    nfc->tag.read = false;
    return NfcCommandContinue;
}

// What the chip says about itself before the first command: 7 bytes of number, new every time (a phone passes over a tag it has
// just seen), ISO 14443-4, frames of 256 bytes at 106 kbit/s, 77 ms for an answer.
static NfcListener* nfc_listener(Nfc* chip) {
    Iso14443_4aData* card = iso14443_4a_alloc();
    uint8_t uid[7] = {0x04};
    furi_hal_random_fill_buf(&uid[1], sizeof(uid) - 1U);
    (void)iso14443_4a_set_uid(card, uid, sizeof(uid));
    Iso14443_3aData* base = iso14443_4a_get_base_data(card);
    iso14443_3a_set_atqa(base, (const uint8_t[2]){0x44, 0x00});
    iso14443_3a_set_sak(base, 0x20);
    card->ats_data.tl = 5U;
    card->ats_data.t0 = 0x78U;
    card->ats_data.ta_1 = 0x80U;
    card->ats_data.tb_1 = 0x80U;
    card->ats_data.tc_1 = 0x00U;
    NfcListener* listener = nfc_listener_alloc(chip, NfcProtocolIso14443_4a, card); // keeps a copy
    iso14443_4a_free(card);
    return listener;
}

VpNfc* vp_nfc_prepare(VpLanguage language) {
    if(furi_hal_nfc_is_hal_ready() != FuriHalNfcErrorNone) return NULL; // nfc_alloc() would stop the Flipper
    // As much of the report as the heap can hold beside everything else; with less than NFC_TEXT_MIN there is no tag
    const uint32_t beside = sizeof(VpNfc) + TAG_HEAD_MAX + NFC_HEAP_OVERHEAD + NFC_HEAP_SPARE;
    const uint32_t room = vp_heap_room(beside, NFC_TEXT_MIN, NFC_TEXT_MAX);
    if(!vp_heap_allows(beside + room, "the NFC tag")) return NULL;
    VpNfc* nfc = malloc(sizeof(VpNfc) + TAG_HEAD_MAX + room);
    memset(nfc, 0, sizeof(VpNfc));
    vp_sheet_begin(&nfc->sheet, &nfc->room[TAG_HEAD_MAX], room, language);
    return nfc;
}

VpSheet* vp_nfc_sheet(VpNfc* nfc) {
    return &nfc->sheet;
}

bool vp_nfc_start(VineApp* app, VpNfc* nfc, const VpReader* reader, const char* name) {
    const uint32_t len = app->nfc_text ? vp_sheet_end(&nfc->sheet, reader, name) : vp_reports_pack(name, nfc->sheet.text, nfc->sheet.cap);
    if(len == 0U) return false;
    vp_tag_wrap(&nfc->tag, nfc->room, (uint16_t)len, vp_language_token(nfc->sheet.language), !app->nfc_text);
    nfc->touch = &app->nfc_touch;
    nfc->answer = bit_buffer_alloc(TAG_ANSWER_MAX);
    nfc->nfc = nfc_alloc();
    nfc->listener = nfc_listener(nfc->nfc);
    nfc_listener_start(nfc->listener, nfc_answer, nfc);
    FURI_LOG_I(TAG, "NFC: %s, %u bytes", name, (unsigned)nfc->tag.size);
    return true;
}

bool vp_nfc_take_read(VpNfc* nfc) {
    return __atomic_exchange_n(&nfc->read, false, __ATOMIC_ACQ_REL);
}

void vp_nfc_stop(VpNfc* nfc) {
    if(nfc == NULL) return;
    if(nfc->listener != NULL) { // it was started
        nfc_listener_stop(nfc->listener); // its thread has ended
        nfc_listener_free(nfc->listener);
        nfc_free(nfc->nfc);
        bit_buffer_free(nfc->answer);
    }
    free(nfc);
}
