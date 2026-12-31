#include "core/vp_tag.h"

#include <string.h>

#define INS_SELECT 0xA4U
#define INS_READ   0xB0U
#define FILE_CC    0xE103U
#define FILE_NDEF  0xE104U
#define CC_SIZE    15U
#define TAG_RECORD 9U // the length of the file and the head of its record, up to the payload
#define TAG_PAGE   "z3r001.github.io/Phantom-Flipper-Suite/report/#"

_Static_assert(TAG_RECORD + 1U + (sizeof(TAG_PAGE) - 1U) + 3U <= TAG_HEAD_MAX, "The head of the link has its room");

#define STATUS_OK         0x9000U
#define STATUS_NOT_FOUND  0x6A82U
#define STATUS_PARAMETERS 0x6A86U
#define STATUS_OFFSET     0x6B00U
#define STATUS_LENGTH     0x6700U
#define STATUS_COMMAND    0x6D00U
#define STATUS_CLASS      0x6E00U

static const uint8_t ndef_application[] = {0xD2, 0x76, 0x00, 0x00, 0x85, 0x01, 0x01};

static void put16(uint8_t* out, uint32_t value) {
    out[0] = (uint8_t)(value >> 8);
    out[1] = (uint8_t)value;
}

void vp_tag_wrap(VpTag* tag, char* room, uint16_t len, const char* language, bool link) {
    static const char page[] = TAG_PAGE; // without "https://", which is the 0x04 in front of it
    char lead[TAG_HEAD_MAX]; // the start of the payload
    uint32_t lead_len = 0U;
    lead[lead_len++] = link ? 0x04 : 0x02; // for a text: UTF-8, a language code of two letters
    if(link) {
        memcpy(&lead[lead_len], page, sizeof(page) - 1U);
        lead_len += sizeof(page) - 1U;
    }
    lead[lead_len++] = language[0];
    lead[lead_len++] = language[1];
    if(link) lead[lead_len++] = '~';
    uint8_t* file = (uint8_t*)&room[TAG_HEAD_MAX - lead_len - TAG_RECORD];
    put16(&file[0], (TAG_RECORD - 2U) + lead_len + len);
    file[2] = 0xC1U; // the only record, its length in four bytes, a well-known type
    file[3] = 1U; // of one letter
    put16(&file[4], 0U);
    put16(&file[6], lead_len + len);
    file[8] = link ? 'U' : 'T';
    memcpy(&file[TAG_RECORD], lead, lead_len);
    *tag = (VpTag){.file = file, .size = (uint16_t)(TAG_RECORD + lead_len + len)};
}

static size_t tag_status(uint8_t* out, size_t at, uint32_t status) {
    put16(&out[at], status);
    return at + 2U;
}

// CLA INS P1 P2 Lc data [Le]
static uint32_t tag_select(VpTag* tag, const uint8_t* command, size_t len) {
    if((len < 5U) || (len < 5U + (size_t)command[4])) return STATUS_LENGTH;
    const uint8_t* id = &command[5];
    if(command[2] == 0x04U) {
        if((command[4] != sizeof(ndef_application)) || (memcmp(id, ndef_application, sizeof(ndef_application)) != 0)) return STATUS_NOT_FOUND;
        tag->selected = TagApplication;
        return STATUS_OK;
    }
    if((command[2] != 0x00U) || (command[4] != 2U)) return STATUS_PARAMETERS;
    const uint32_t file = ((uint32_t)id[0] << 8) | id[1];
    if((tag->selected == TagNothing) || ((file != FILE_CC) && (file != FILE_NDEF))) return STATUS_NOT_FOUND;
    tag->selected = (file == FILE_CC) ? TagContainer : TagNdef;
    return STATUS_OK;
}

// CLA INS P1 P2 Le, or 00 and two bytes of Le. A length of 0 asks for as much as there is.
static size_t tag_read(VpTag* tag, const uint8_t* command, size_t len, uint8_t* out) {
    uint32_t want = 0U;
    if(len == 5U) {
        want = command[4];
    } else if((len == 7U) && (command[4] == 0U)) {
        want = ((uint32_t)command[5] << 8) | command[6];
    } else {
        return tag_status(out, 0U, STATUS_LENGTH);
    }
    if((want == 0U) || (want > TAG_READ_MAX)) want = TAG_READ_MAX;
    if((command[2] & 0x80U) != 0U) return tag_status(out, 0U, STATUS_PARAMETERS); // a file by its short name: there are none
    if(tag->selected < TagContainer) return tag_status(out, 0U, STATUS_NOT_FOUND);

    uint8_t container[CC_SIZE] = {0x00, CC_SIZE, 0x20, 0x00, TAG_READ_MAX, 0x00, TAG_READ_MAX, 0x04, 0x06, 0xE1, 0x04, 0x00, 0x00, 0x00, 0xFF}; // FF: no writing
    put16(&container[11], tag->size);
    const uint8_t* file = (tag->selected == TagContainer) ? container : tag->file;
    const uint32_t size = (tag->selected == TagContainer) ? CC_SIZE : tag->size;
    const uint32_t offset = ((uint32_t)command[2] << 8) | command[3];
    if(offset >= size) return tag_status(out, 0U, STATUS_OFFSET);
    if(want > size - offset) want = size - offset;
    memcpy(out, &file[offset], want);
    if((tag->selected == TagNdef) && (offset + want == size)) tag->read = true;
    return tag_status(out, want, STATUS_OK);
}

size_t vp_tag_answer(VpTag* tag, const uint8_t* command, size_t len, uint8_t* out, size_t cap) {
    if(cap < TAG_ANSWER_MAX) return 0U;
    if(len < 4U) return tag_status(out, 0U, STATUS_LENGTH);
    if(command[0] != 0x00U) return tag_status(out, 0U, STATUS_CLASS);
    if(command[1] == INS_SELECT) return tag_status(out, 0U, tag_select(tag, command, len));
    if(command[1] == INS_READ) return tag_read(tag, command, len, out);
    return tag_status(out, 0U, STATUS_COMMAND);
}
