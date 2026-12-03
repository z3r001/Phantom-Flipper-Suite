/**
 * vp_text.h - UTF-8 safe text helpers for the 128 x 64 screen
 *
 * Layer: 0 (core, pure)
 * The Flipper fonts (FontPrimary / FontSecondary) hold the ASCII range only: a Romanian letter such as "ă" or
 * "ș" is not drawn at all, so a name written with diacritics would lose letters on the screen.
 * vp_ascii_fold() is the tested fallback (ă -> a, ș -> s, typographic quotes -> '"' ...). vp_wrap_text() breaks a
 * text into lines that fit a pixel width, at spaces whenever possible and never inside a multibyte character.
 * The pixel measurement comes from the caller (the canvas in the UI), so this file needs no Furi.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

// Bytes of the UTF-8 sequence that starts at `s` (at most `remaining` bytes are looked at): 1..4. An invalid or
// truncated sequence counts as ONE unit of 1 byte, so a caller that steps by this value always makes progress.
// `*codepoint` receives the code point (0xFFFD for an invalid sequence). `remaining` must be >= 1.
size_t vp_utf8_step(const char* s, size_t remaining, uint32_t* codepoint);

// Copies `utf8` to `out` with every non-ASCII character replaced by its ASCII look-alike ("?" for the unknown
// ones). Always NUL terminated when cap > 0, never writes more than `cap` bytes. Returns the length written.
size_t vp_ascii_fold(const char* utf8, char* out, size_t cap);

// Width in pixels of text[0..len).
typedef uint32_t (*VpMeasureFn)(const char* text, size_t len, void* context);

typedef struct {
    uint16_t start; // byte offset into the text
    uint16_t len; // bytes, never 0
} VpWrapLine;

// Greedy word wrap of a NUL terminated text into at most `max_lines` lines no wider than `max_px` (a single
// character wider than that still gets a line of its own). Spaces between lines are dropped, '\n' ends a line.
// A word that does not fit on a line of its own is split between two characters, never inside one.
// Returns the number of lines written.
size_t vp_wrap_text(
    const char* text,
    VpMeasureFn measure,
    void* context,
    uint32_t max_px,
    VpWrapLine* lines,
    size_t max_lines);
