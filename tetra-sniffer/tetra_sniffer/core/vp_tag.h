/**
 * vp_tag.h - the NFC Forum Type 4 tag that hands a report to a phone: its files and its answers
 *
 * Layer: 0 (core, pure)
 * Type 4, because a chip of the NTAG family ends at 888 bytes and a report does not. The phone selects the NDEF application, reads the
 * capability container (which files there are, how much one read may ask for) and then the NDEF file: two bytes of length and one record.
 * It is a text (core/vp_sheet.h), or a link: the page behind it (docs/report/ of the project) shows the report and saves its file. The
 * file is the part of the link after "#" (core/vp_pack.h), which a browser never sends to the site. Read only: a write is refused. What a reader asks is never trusted: a read past the end or longer than
 * the frame gets what there is or a status, never a byte outside the file.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TAG_READ_MAX   240U // bytes of one answer, announced to the reader: with its status and the frame around it, it stays under 256
#define TAG_ANSWER_MAX (TAG_READ_MAX + 2U)
#define TAG_HEAD_MAX   72U // room in front of the text: the length of the file, the head of the record, the language or the link

typedef enum {
    TagNothing = 0,
    TagApplication,
    TagContainer,
    TagNdef,
} TagSelected;

typedef struct {
    const uint8_t* file; // the NDEF file (vp_tag_wrap)
    uint16_t size;
    TagSelected selected;
    bool read; // its last byte went out: the phone has the whole of it
} VpTag;

// Makes the file of a tag from the `len` bytes at `room[TAG_HEAD_MAX]`: the head of the record goes right in front of them. `link`: they
// are the packed report, otherwise its text. `language`: "en".
void vp_tag_wrap(VpTag* tag, char* room, uint16_t len, const char* language, bool link);

// The answer to one command of the reader, its two status bytes included. `cap` is TAG_ANSWER_MAX at least.
size_t vp_tag_answer(VpTag* tag, const uint8_t* command, size_t len, uint8_t* out, size_t cap);
