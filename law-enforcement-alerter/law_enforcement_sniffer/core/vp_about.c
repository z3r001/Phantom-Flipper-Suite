#include "core/vp_about.h"

#include <stdio.h>
#include <string.h>

#include "core/vp_text.h"

static const char about_email_line[] = ABOUT_EMAIL_PREFIX ABOUT_EMAIL;
static const char about_site_line[] = ABOUT_SITE_PREFIX ABOUT_SITE;

typedef struct {
    AboutAccordionText* out;
    size_t used;
    bool full; // a block did not fit: nothing after it is added either
} AboutBuilder;

// The room left for one more block (0 when the content is full: nothing more is added).
static size_t about_room(AboutBuilder* b) {
    const size_t room = ABOUT_ACCORDION_TEXT_MAX - b->used;
    if(b->full || (b->out->count >= ABOUT_ACCORDION_MAX_BLOCKS) || (room < 2U)) {
        b->full = true;
        return 0U;
    }
    return room;
}

// The text of a block, `length` bytes already at the end of the content: kept when it fit (a text of room - 1 bytes may have
// been cut, so it is not kept), otherwise the content ends before it.
static void about_commit(AboutBuilder* b, AboutBlockKind kind, size_t length, size_t room) {
    AboutAccordionText* out = b->out;
    if(length + 1U >= room) {
        out->text[b->used] = '\0';
        b->full = true;
        return;
    }
    out->start[out->count] = (uint16_t)b->used;
    out->kind[out->count] = (uint8_t)kind;
    out->count++;
    b->used += length + 1U;
}

// One block, its UTF-8 text folded to ASCII after the previous ones.
static void about_push(AboutBuilder* b, AboutBlockKind kind, const char* utf8) {
    const size_t room = about_room(b);
    if(room == 0U) return;
    about_commit(b, kind, vp_ascii_fold(utf8, &b->out->text[b->used], room), room);
}

// A block written by snprintf straight into the content (the facts are ASCII: nothing to fold, no copy on the stack).
static void about_commit_written(AboutBuilder* b, AboutBlockKind kind, int written, size_t room) {
    if(written < 0) {
        b->out->text[b->used] = '\0';
        b->full = true;
        return;
    }
    about_commit(b, kind, (size_t)written, room);
}

const char* vp_about_kilobytes(VpLanguage language, uint32_t bytes, char* out, size_t cap) {
    if(cap == 0U) return "";
    const uint32_t tenths = (uint32_t)((((uint64_t)bytes * 10U) + 512U) >> 10U); // 2.0: 32-bit from here (no 64-bit division in the image)
    const int written = snprintf(
        out, cap, "%lu%s%lu KB", (unsigned long)(tenths / 10U), vp_str(language, VpStrDecimalSeparator), (unsigned long)(tenths % 10U));
    if((written < 0) || ((size_t)written >= cap)) out[0] = '\0';
    return out;
}

// "<label>: <value>" as one contact line.
static void about_fact(AboutBuilder* b, VpLanguage language, VpStr label, const char* value) {
    const size_t room = about_room(b);
    if(room == 0U) return;
    about_commit_written(b, AboutBlockContact, snprintf(&b->out->text[b->used], room, "%s: %s", vp_str(language, label), value), room);
}

static void about_heap(AboutBuilder* b, VpLanguage language, const VpSysInfo* info) {
    char free_kb[24];
    char total_kb[24];
    const size_t room = about_room(b);
    if(room == 0U) return;
    const int written = snprintf(
        &b->out->text[b->used],
        room,
        "%s: %s %s %s %s",
        vp_str(language, VpStrInfoHeap),
        vp_about_kilobytes(language, info->heap_free, free_kb, sizeof(free_kb)),
        vp_str(language, VpStrInfoFree),
        vp_str(language, VpStrInfoOf),
        vp_about_kilobytes(language, info->heap_total, total_kb, sizeof(total_kb)));
    about_commit_written(b, AboutBlockContact, written, room);
    about_fact(b, language, VpStrInfoHeapMin, vp_about_kilobytes(language, info->heap_min_free, free_kb, sizeof(free_kb)));
}

static void about_firmware(AboutBuilder* b, VpLanguage language, const VpSysInfo* info) {
    const size_t room = about_room(b);
    if(room == 0U) return;
    const char* label = vp_str(language, VpStrInfoFirmware);
    const char* firmware = (info->firmware[0] != '\0') ? info->firmware : vp_str(language, VpStrInfoUnknown);
    char* at = &b->out->text[b->used];
    const int written = (info->api_major > 0U) ?
                            snprintf(at, room, "%s: %.23s, API %u.%u", label, firmware, (unsigned)info->api_major, (unsigned)info->api_minor) :
                            snprintf(at, room, "%s: %.23s", label, firmware);
    about_commit_written(b, AboutBlockContact, written, room);
}

static void about_radio(AboutBuilder* b, VpLanguage language, const VpSysInfo* info) {
    const size_t room = about_room(b);
    if(room == 0U) return;
    const char* label = vp_str(language, VpStrInfoRadio);
    char* at = &b->out->text[b->used];
    int written;
    if((info->radio == VpRadioExternal) && (info->ext_chip_version != 0U)) {
        written = snprintf(at, room, "%s: %s (0x%02X)", label, vp_str(language, VpStrInfoRadioExternal), (unsigned)info->ext_chip_version);
    } else {
        written = snprintf(at, room, "%s: %s", label, vp_str(language, (info->radio == VpRadioExternal) ? VpStrInfoRadioExternal : VpStrInfoRadioInternal));
    }
    about_commit_written(b, AboutBlockContact, written, room);
}

static void about_facts(AboutBuilder* b, VpLanguage language, const VpSysInfo* info, const char* version, const char* stamp) {
    char size_kb[24];
    about_fact(b, language, VpStrInfoVersion, version);
    const size_t room = about_room(b);
    if(room > 0U) about_commit(b, AboutBlockBody, strlen(vp_lang_build_text(language, stamp, &b->out->text[b->used], room)), room);
    about_fact(
        b,
        language,
        VpStrInfoAppFile,
        (info->fap_size > 0U) ? vp_about_kilobytes(language, info->fap_size, size_kb, sizeof(size_kb)) : vp_str(language, VpStrInfoUnknown));
    if(info->heap_total > 0U) {
        about_heap(b, language, info);
    } else {
        about_fact(b, language, VpStrInfoHeap, vp_str(language, VpStrInfoUnknown));
    }
    about_firmware(b, language, info);
    about_radio(b, language, info);
}

// 2.0: one page in every language, the author's own Romanian text (folded to ASCII by about_push like every block).
static void about_author(AboutBuilder* b) {
    if(ABOUT_AUTHOR_NAME[0] != '\0') about_push(b, AboutBlockContact, ABOUT_AUTHOR_NAME);
    if(ABOUT_EMAIL[0] != '\0') about_push(b, AboutBlockContact, about_email_line);
    if(ABOUT_SITE[0] != '\0') about_push(b, AboutBlockContact, about_site_line);
    about_push(b, AboutBlockRule, "");
    about_push(b, AboutBlockHeading, ABOUT_BIO_HEADING);
    about_push(b, AboutBlockBody, ABOUT_BIO);
    about_push(b, AboutBlockHeading, ABOUT_STATUS_HEADING);
    about_push(b, AboutBlockBody, ABOUT_STATUS);
    about_push(b, AboutBlockRule, "");
    about_push(b, AboutBlockQuote, ABOUT_QUOTE);
    about_push(b, AboutBlockSource, ABOUT_QUOTE_SOURCE);
}

size_t vp_about_accordion_text(
    VpLanguage language, const VpSysInfo* info, const char* version, const char* stamp, AboutAccordionText* out) {
    AboutBuilder b = {.out = out, .used = 0U, .full = false};
    out->count = 0U;
    out->text[0] = '\0';
    about_facts(&b, language, info, version, stamp); // 2.0: the disclaimer is the head of the settings list now (ui/vp_settings_draw.c)
    about_push(&b, AboutBlockRule, "");
    about_author(&b);
    return out->count;
}
