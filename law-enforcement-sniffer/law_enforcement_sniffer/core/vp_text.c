#include "core/vp_text.h"

size_t vp_utf8_step(const char* s, size_t remaining, uint32_t* codepoint) {
    const uint8_t lead = (uint8_t)s[0];
    size_t need = 0;
    uint32_t value = 0;
    uint32_t minimum = 0;

    if(lead < 0x80U) {
        *codepoint = lead;
        return 1;
    } else if((lead & 0xE0U) == 0xC0U) {
        need = 2;
        value = lead & 0x1FU;
        minimum = 0x80U;
    } else if((lead & 0xF0U) == 0xE0U) {
        need = 3;
        value = lead & 0x0FU;
        minimum = 0x800U;
    } else if((lead & 0xF8U) == 0xF0U) {
        need = 4;
        value = lead & 0x07U;
        minimum = 0x10000U;
    } else {
        *codepoint = 0xFFFDU;
        return 1;
    }
    if(remaining < need) {
        *codepoint = 0xFFFDU;
        return 1;
    }
    for(size_t i = 1; i < need; i++) {
        const uint8_t next = (uint8_t)s[i];
        if((next & 0xC0U) != 0x80U) {
            *codepoint = 0xFFFDU;
            return 1;
        }
        value = (value << 6) | (next & 0x3FU);
    }
    if((value < minimum) || (value > 0x10FFFFU) || ((value >= 0xD800U) && (value <= 0xDFFFU))) {
        *codepoint = 0xFFFDU;
        return 1; // overlong, out of range or a surrogate
    }
    *codepoint = value;
    return need;
}

static char fold_codepoint(uint32_t cp) {
    switch(cp) {
    case 0x0103: // ă
    case 0x00E2: // â
        return 'a';
    case 0x0102: // Ă
    case 0x00C2: // Â
        return 'A';
    case 0x00EE: // î
        return 'i';
    case 0x00CE: // Î
        return 'I';
    case 0x0219: // ș
    case 0x015F: // ş (cedilla, the old Romanian code point)
        return 's';
    case 0x0218: // Ș
    case 0x015E: // Ş
        return 'S';
    case 0x021B: // ț
    case 0x0163: // ţ
        return 't';
    case 0x021A: // Ț
    case 0x0162: // Ţ
        return 'T';
    case 0x201E: // „
    case 0x201C: // “
    case 0x201D: // ”
    case 0x00AB: // «
    case 0x00BB: // »
        return '"';
    case 0x2018: // ‘
    case 0x2019: // ’
        return '\'';
    case 0x2010: // ‐
    case 0x2013: // –
    case 0x2014: // —
        return '-';
    case 0x00A0: // no-break space
        return ' ';
    default:
        return '?';
    }
}

size_t vp_ascii_fold(const char* utf8, char* out, size_t cap) {
    if(cap == 0U) return 0;
    size_t written = 0;
    size_t pos = 0;
    while((utf8[pos] != '\0') && (written + 1U < cap)) {
        uint32_t cp = 0;
        // The text is NUL terminated, so up to 4 bytes can be inspected unless the NUL comes first.
        size_t remaining = 0;
        while((remaining < 4U) && (utf8[pos + remaining] != '\0')) remaining++;
        const size_t step = vp_utf8_step(&utf8[pos], remaining, &cp);
        out[written++] = (cp < 0x80U) ? (char)cp : fold_codepoint(cp);
        pos += step;
    }
    out[written] = '\0';
    return written;
}

static size_t text_bytes_left(const char* text, size_t pos) {
    size_t left = 0;
    while((left < 4U) && (text[pos + left] != '\0')) left++;
    return left;
}

static size_t char_step(const char* text, size_t pos) {
    uint32_t cp = 0;
    return vp_utf8_step(&text[pos], text_bytes_left(text, pos), &cp);
}

size_t vp_wrap_text(
    const char* text,
    VpMeasureFn measure,
    void* context,
    uint32_t max_px,
    VpWrapLine* lines,
    size_t max_lines) {
    size_t count = 0;
    size_t pos = 0;

    while((text[pos] != '\0') && (count < max_lines)) {
        if(text[pos] == '\n') {
            pos++;
            continue;
        }
        if(text[pos] == ' ') {
            pos++;
            continue;
        }

        const size_t line_start = pos;
        size_t line_end = pos; // end of the last word that fits
        size_t cursor = pos;
        while((text[cursor] != '\0') && (text[cursor] != '\n')) {
            while(text[cursor] == ' ') cursor++;
            if((text[cursor] == '\0') || (text[cursor] == '\n')) break;

            size_t word_end = cursor;
            while((text[word_end] != '\0') && (text[word_end] != ' ') && (text[word_end] != '\n')) {
                word_end += char_step(text, word_end);
            }
            if(measure(&text[line_start], word_end - line_start, context) <= max_px) {
                line_end = word_end;
                cursor = word_end;
                continue;
            }
            if(line_end == line_start) {
                // The word alone is wider than the line: take as many whole characters as fit (at least one).
                size_t piece = line_start;
                piece += char_step(text, piece);
                while((piece < word_end) &&
                      (measure(&text[line_start], piece + char_step(text, piece) - line_start, context) <= max_px)) {
                    piece += char_step(text, piece);
                }
                line_end = piece;
            }
            break;
        }

        lines[count].start = (uint16_t)line_start;
        lines[count].len = (uint16_t)(line_end - line_start);
        count++;
        pos = line_end;
    }
    return count;
}
