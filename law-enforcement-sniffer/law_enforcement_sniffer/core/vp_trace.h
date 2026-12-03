/**
 * vp_trace.h - the lines of the run trace ("flight recorder") that the app keeps on the SD card
 *
 * Layer: 0 (core, pure)
 * WHY. A BusFault reboots the Flipper and the firmware shows only the word "BusFault": the registers and the log go to the USB
 * serial port and nowhere else. The app therefore writes, before every start-up stage, one line to a file on the SD card and
 * flushes it (platform/vp_diag.c). After a crash the LAST line of that file is the last point the run reached, and the fault
 * is in the code between that line and the next stage. This module is only the text of one line and the limit of the file;
 * the file itself is written by the platform layer.
 *
 * Line: `[<tick> ms, heap <free> B] <text>\n`   (tick = the Flipper's millisecond counter, free = bytes of free heap)
 * The text is trusted program text (a stage name), never user data; a control character in it is still replaced, so one call
 * always produces exactly one line.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

// The longest line with its newline and the NUL. The header is at most 36 characters, so the text keeps at least 120.
#define VP_TRACE_LINE_MAX 160U
// A trace stops growing after this many lines (the last one says so): a run that goes on for days must not fill the card.
#define VP_TRACE_MAX_LINES 400U

typedef struct {
    uint16_t lines; // lines produced so far, at most VP_TRACE_MAX_LINES
} VpTrace;

// Formats the next line into `out`: the header, then `text` (NULL is written as "(null)"), then '\n', then a NUL.
// A text that does not fit is cut and ends with '~'. The line number VP_TRACE_MAX_LINES is replaced by a fixed notice
// "trace full: no more lines are written"; after it every call returns 0.
// Returns the length without the NUL; 0 when the trace is full or when `capacity` is below VP_TRACE_LINE_MAX.
size_t vp_trace_next_line(VpTrace* trace, uint32_t tick_ms, uint32_t heap_free, const char* text, char* out, size_t capacity);
