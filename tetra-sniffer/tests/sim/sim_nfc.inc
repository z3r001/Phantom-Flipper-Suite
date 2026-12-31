// ============================================================================
// NFC (included by sim_impl.c): the firmware's side of a tag, and a phone that reads it. The phone is the thread of the scenario: it
// goes through the steps a phone goes through (select the application, the container, the NDEF file, read it in pieces) and takes its
// limits from the container. nfc_listener_stop() waits for an answer that is being given, as the real one joins its thread.
// ============================================================================
struct BitBuffer { size_t cap, len; uint8_t data[]; };
BitBuffer* bit_buffer_alloc(size_t cap) { BitBuffer* b = calloc(1, sizeof *b + cap); b->cap = cap; heap_charge(heap_cost(16U) + heap_cost(cap) + heap_cost(cap / 8U + 1U)); return b; }
void bit_buffer_free(BitBuffer* b) { if(!b) SIM_FAIL("bit_buffer_free(NULL)"); heap_charge(-(heap_cost(16U) + heap_cost(b->cap) + heap_cost(b->cap / 8U + 1U))); free(b); }
void bit_buffer_copy_bytes(BitBuffer* b, const uint8_t* data, size_t n) { if(n > b->cap) SIM_FAIL("bit_buffer_copy_bytes past the buffer (furi_check: the device crashes)"); memcpy(b->data, data, n); b->len = n; }
const uint8_t* bit_buffer_get_data(const BitBuffer* b) { return b->data; }
size_t bit_buffer_get_size_bytes(const BitBuffer* b) { return b->len; }

struct Nfc { int listeners; };
struct NfcListener { Nfc* nfc; Iso14443_3aData card; Iso14443_4aAtsData ats; bool running; NfcGenericCallback callback; void* context; };
struct Iso14443_4aListener { uint8_t sent[256]; size_t len; int blocks; };
volatile bool sim_nfc_busy = false;
static pthread_mutex_t nfc_lock = PTHREAD_MUTEX_INITIALIZER;
static bool nfc_taken = false;
static NfcListener* nfc_on = NULL;
static int nfc_starts = 0;
#define NFC_COST (fw_thread_cost("NfcWorker", 8192U) + heap_cost(640U))
FuriHalNfcError furi_hal_nfc_is_hal_ready(void) { return (sim_nfc_busy || nfc_taken) ? FuriHalNfcErrorBusy : FuriHalNfcErrorNone; }
Nfc* nfc_alloc(void) {
    if(sim_nfc_busy || nfc_taken) SIM_FAIL("nfc_alloc while the chip is taken (furi_check: the device crashes)");
    nfc_taken = true; heap_charge(NFC_COST); return calloc(1, sizeof(Nfc));
}
void nfc_free(Nfc* n) { if(n->listeners) SIM_FAIL("nfc_free with a listener"); nfc_taken = false; heap_charge(-NFC_COST); free(n); }
Iso14443_4aData* iso14443_4a_alloc(void) { Iso14443_4aData* d = calloc(1, sizeof *d); d->iso14443_3a_data = calloc(1, sizeof(Iso14443_3aData)); return d; }
void iso14443_4a_free(Iso14443_4aData* d) { free(d->iso14443_3a_data); free(d); }
bool iso14443_4a_set_uid(Iso14443_4aData* d, const uint8_t* uid, size_t n) { if(n != 4 && n != 7 && n != 10) return false; memcpy(d->iso14443_3a_data->uid, uid, n); d->iso14443_3a_data->uid_len = (uint8_t)n; return true; }
Iso14443_3aData* iso14443_4a_get_base_data(const Iso14443_4aData* d) { return d->iso14443_3a_data; }
void iso14443_3a_set_atqa(Iso14443_3aData* d, const uint8_t atqa[2]) { memcpy(d->atqa, atqa, 2); }
void iso14443_3a_set_sak(Iso14443_3aData* d, uint8_t sak) { d->sak = sak; }
void furi_hal_random_fill_buf(uint8_t* buf, uint32_t len) { for(uint32_t i = 0; i < len; i++) buf[i] = (uint8_t)furi_hal_random_get(); }
#define LISTENER_COST (4L * heap_cost(256U) + 8L * heap_cost(48U))
NfcListener* nfc_listener_alloc(Nfc* nfc, NfcProtocol protocol, const void* data) {
    if(protocol != NfcProtocolIso14443_4a) SIM_FAIL("only a 4A tag is known here");
    const Iso14443_4aData* d = data;
    NfcListener* l = calloc(1, sizeof *l); l->nfc = nfc; nfc->listeners++; l->card = *d->iso14443_3a_data; l->ats = d->ats_data; heap_charge(LISTENER_COST); return l;
}
void nfc_listener_free(NfcListener* l) { if(l->running) SIM_FAIL("nfc_listener_free while it runs"); l->nfc->listeners--; heap_charge(-LISTENER_COST); free(l); }
void nfc_listener_start(NfcListener* l, NfcGenericCallback cb, void* context) { pthread_mutex_lock(&nfc_lock); l->callback = cb; l->context = context; l->running = true; nfc_on = l; nfc_starts++; pthread_mutex_unlock(&nfc_lock); }
void nfc_listener_stop(NfcListener* l) { pthread_mutex_lock(&nfc_lock); if(!l->running) SIM_FAIL("nfc_listener_stop without a start"); l->running = false; nfc_on = NULL; pthread_mutex_unlock(&nfc_lock); }
Iso14443_4aError iso14443_4a_listener_send_block(Iso14443_4aListener* l, const BitBuffer* tx) {
    if(tx->len + 3U > 256U) SIM_FAIL("a block of %zu bytes does not fit the frame", tx->len); // one byte in front, two of checksum
    memcpy(l->sent, tx->data, tx->len); l->len = tx->len; l->blocks++;
    return Iso14443_4aErrorNone;
}
bool sim_nfc_on(void) { pthread_mutex_lock(&nfc_lock); const bool on = nfc_on != NULL; pthread_mutex_unlock(&nfc_lock); return on; }
int sim_nfc_starts(void) { pthread_mutex_lock(&nfc_lock); const int n = nfc_starts; pthread_mutex_unlock(&nfc_lock); return n; }
// One command of the phone; the answer without its status, which is returned (0: no tag, or no answer).
static unsigned nfc_ask(const uint8_t* command, size_t len, uint8_t* out, size_t* out_len) {
    struct Iso14443_4aListener line = {0};
    BitBuffer* rx = calloc(1, sizeof *rx + 256U); rx->cap = 256U; memcpy(rx->data, command, len); rx->len = len;
    Iso14443_4aListenerEventData data = {rx}; Iso14443_4aListenerEvent what = {Iso14443_4aListenerEventTypeReceivedData, &data};
    pthread_mutex_lock(&nfc_lock);
    if(nfc_on) (void)nfc_on->callback((NfcGenericEvent){NfcProtocolIso14443_4a, &line, &what}, nfc_on->context);
    pthread_mutex_unlock(&nfc_lock);
    free(rx);
    if(line.blocks != 1 || line.len < 2U) return 0U;
    *out_len = line.len - 2U; memcpy(out, line.sent, *out_len);
    return ((unsigned)line.sent[line.len - 2U] << 8) | line.sent[line.len - 1U];
}
static void nfc_field_off(void) {
    Iso14443_4aListenerEvent what = {Iso14443_4aListenerEventTypeFieldOff, NULL};
    pthread_mutex_lock(&nfc_lock);
    if(nfc_on) (void)nfc_on->callback((NfcGenericEvent){NfcProtocolIso14443_4a, NULL, &what}, nfc_on->context);
    pthread_mutex_unlock(&nfc_lock);
}
int sim_phone_reads(char* out, size_t cap, int stop_after) {
    static const uint8_t app[] = {0x00, 0xA4, 0x04, 0x00, 0x07, 0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01, 0x00}, cc[] = {0x00, 0xA4, 0x00, 0x0C, 0x02, 0xE1, 0x03};
    uint8_t got[256]; size_t n = 0, have = 0;
    pthread_mutex_lock(&nfc_lock);
    const bool card = nfc_on && nfc_on->card.uid_len == 7 && nfc_on->card.sak == 0x20 && nfc_on->ats.tl == 5 && (nfc_on->ats.t0 & 0x0F) == 8;
    pthread_mutex_unlock(&nfc_lock);
    if(!card) return -1;
    if(nfc_ask(app, sizeof app, got, &n) != 0x9000U || nfc_ask(cc, sizeof cc, got, &n) != 0x9000U) return -2;
    if(nfc_ask((const uint8_t[]){0x00, 0xB0, 0x00, 0x00, 0x0F}, 5, got, &n) != 0x9000U || n != 15 || got[7] != 4) return -3;
    const size_t piece = ((size_t)got[3] << 8) | got[4], size = ((size_t)got[11] << 8) | got[12];
    if(piece > 255U || size > cap || nfc_ask((const uint8_t[]){0x00, 0xA4, 0x00, 0x0C, 0x02, got[9], got[10]}, 7, got, &n) != 0x9000U) return -4;
    if(nfc_ask((const uint8_t[]){0x00, 0xB0, 0x00, 0x00, 0x02}, 5, got, &n) != 0x9000U || n != 2) return -5;
    const size_t len = ((size_t)got[0] << 8) | got[1];
    if(len + 2U > size) return -6;
    while(have < len && (stop_after < 0 || (int)have < stop_after)) {
        const size_t at = have + 2U, want = (len - have < piece) ? (len - have) : piece;
        if(nfc_ask((const uint8_t[]){0x00, 0xB0, (uint8_t)(at >> 8), (uint8_t)at, (uint8_t)want}, 5, got, &n) != 0x9000U || n != want) return -7;
        memcpy(&out[have], got, n); have += n; usleep(12000);
    }
    nfc_field_off();
    return (int)have;
}
