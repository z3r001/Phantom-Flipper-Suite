/**
 * vp_diag.h - run diagnostics: staged log lines, stack watermarks, the crash breadcrumb and the run trace on the SD card
 *
 * Layer: 1 (platform)
 * WHY. A BusFault reboots the Flipper and leaves nothing behind that the app can read (no registers, no log of the dead run).
 * Two cheap tools make the next run informative:
 *   1. Staged log lines ("BOOT A: ...", "RADIO 01: ...", "STACK ...: free watermark=N B") go to the serial / CLI log in order,
 *      so the last line that appeared before a reboot names the stage that died, and the watermark numbers show how close a
 *      thread is to its stack limit.
 *   2. The breadcrumb /ext/apps_data/law_enforcement_sniffer/lastrun.txt records which risky operations are running (core/vp_safemode.h).
 *      An operation is entered before it starts and left when it is over. When the next run finds an operation still entered,
 *      the previous run died inside it: the count and the operation are kept, and the feature behind a hardware or storage
 *      operation stays switched off ("safe mode") until the owner clears it (Settings, Safe Mode) or deletes the file.
 *
 *   3. The run trace /ext/apps_data/law_enforcement_sniffer/trace.txt repeats every staged line (and every operation that starts or
 *      ends) as one line that is written AND flushed to the card before the code goes on. The serial log is of no use to
 *      someone without a cable and a PC; the trace is read from the card. A run that ends cleanly renames it to
 *      last_trace.txt; a trace.txt found at the next start belongs to a run that died and becomes crash_trace.txt, whose
 *      LAST line is the last point that run reached (core/vp_trace.h has the line format).
 *
 * THREADS AND LOCKS. The state is one static struct with ONE private mutex, `lock`. It is a leaf: nothing else is acquired while
 * it is held, and it is never taken while state_lock or freq_list_lock is held. It IS held across the (short, best-effort) write
 * of the breadcrumb file and of one trace line, which is what keeps two threads from writing stale lines over each other. So the
 * questions that are asked all the time (vp_diag_quarantined, vp_diag_safe_mode, vp_diag_trace_enabled) never take it: they read an
 * atomic copy and never wait for the card. Every storage error is
 * ignored: diagnostics must never be the reason for a failure. After vp_diag_close() every call is a no-op.
 *
 * Calls: vp_diag_open() / vp_diag_close() from the main thread only (before the workers start / after they were joined);
 * vp_diag_enter(), vp_diag_leave() and the three questions from any thread.
 */
#pragma once

#include <furi.h>

#include "core/vp_config.h"
#include "core/vp_safemode.h"

// The stage lines are short codes: descriptive texts would cost 2 KB of the image, which lives in RAM. `text` stays in the
// source, next to the code, as its documentation: it is not compiled into the image. The codes:
//   B00 B01 B99 B100 B101   the entry point: entry, before / after vp_app_alloc, the dispatcher returned, the app freed
//   BA .. BV                vp_app_alloc(), one letter per step (app/vp_app.c)
//   R00 R01 R02             the radio worker: entry, the radio decided, the external CC1101 lost (the internal one measures)
//   RP0 .. RP9, RPE         the probe of the external CC1101 (platform/vp_radio_hal.c): 5 V, SPI handle, chip select, first
//                           read, reset strobe, preset, GDO0 self-test, the internal chip's preset; RPE: the probe starts
//   G01 G02                 the GPS started / stopped
//   S00 S01 S10 S11 S12     the stack watermark (free bytes follow): main entry / after alloc, radio entry / before / after
//                           the radio HAL init
//   OP+ <op> / OP- <op>     a recorded operation starts / ends (core/vp_safemode.c names the operations)
//   TRACE ON / TRACE OFF    the debug trace switched in the settings; SAFE 0: safe mode cleared; PREV CRASH: the previous run
//                           died (its trace is crash_trace.txt); END: a clean end
#define VP_BOOT(stage, text) vp_diag_stage("B" stage)
#define VP_STAGE(code, text) vp_diag_stage(code)
#define VP_STACK(code, text) vp_diag_log_stack(code)

// One stage line, to the serial log AND, flushed, to the run trace (the trace part is a no-op before vp_diag_open(), after
// vp_diag_close(), when the trace could not be opened and after a failed write: the trace is then off for the rest of the run).
// `text` is a string literal or a char* that is not a format string. Any thread.
void vp_diag_stage(const char* text);

// "<code> <N>": the minimum free stack (bytes) the CURRENT thread has had so far, to the log and to the trace. `place` is a string
// literal or a char* (VP_STACK: a code of the table above). Any thread.
void vp_diag_log_stack(const char* place);

// The "Debug trace" row of the settings (kept in settings.cfg, off by default). On: trace.txt is opened (a new one) and every
// stage line is written to it. Off: the trace is closed like a clean end (last_trace.txt) and its file freed; the serial log and
// the breadcrumb lastrun.txt are not affected (safe mode keeps working without the trace).
void vp_diag_set_trace_enabled(bool enabled);
bool vp_diag_trace_enabled(void);

// Reads the breadcrumb of the previous run, turns an unfinished run into a recorded crash (and a switched-off feature), keeps
// the trace of an unfinished run as crash_trace.txt and marks this run's start (the start is an operation in flight from here).
// Call once, FIRST in the entry point: a crash before it is recorded nowhere.
void vp_diag_open(void);

// The run trace of this run, when the debug trace is switched on (settings.cfg, read after vp_diag_open(): its read is
// already inside the recorded start): trace.txt is opened and gets its first lines. Nothing when `on` is false. Main thread,
// once, right after the preferences were read.
void vp_diag_start_trace(bool on);

// Marks a clean end (no operation in flight), closes the trace as last_trace.txt and releases the state. Call last in the
// teardown, after the workers were joined.
void vp_diag_close(void);

// Operation `op` starts / ends. Idempotent; the file is written only when the set of operations really changes.
void vp_diag_enter(VpOp op);
void vp_diag_leave(VpOp op);

// True when the feature behind `op` was switched off by a crash in an earlier run.
bool vp_diag_quarantined(VpOp op);

// Safe mode: a crash of an earlier run switched at least one feature off.
bool vp_diag_safe_mode(void);

// The settings row "Safe mode": clears the switched-off features and the crash history (vp_breadcrumb_cleared) and writes
// the breadcrumb at once. The siren and the session log work again at once; the probes of the start come back at the next start.
void vp_diag_clear_safe_mode(void);
