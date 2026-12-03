/**
 * vp_safemode.h - "which risky operation was running when the last run died" and what to switch off because of it
 *
 * Layer: 0 (core, pure)
 * A BusFault reboots the Flipper without leaving anything behind that the app could read. The app therefore keeps a tiny
 * breadcrumb on the SD card: the set of risky operations that are running right now (hardware probes, the siren, the
 * writes of the session log, the start and the exit). An operation is entered before it starts and left when it is over. At the next start,
 * a set that is not empty means the previous run died inside those operations: they are recorded as the last crash and the
 * features behind them are switched off (quarantine) until the file is deleted. This module is only the text format and the
 * decision; the file is read and written by platform/vp_diag.c.
 *
 * File: one line, `VP1 a=<hex2> q=<hex2> l=<hex2> c=<dec>`  (a = active operations, q = quarantined features,
 * l = operations of the last crash, c = number of crashes seen, at most VP_CRASH_COUNT_MAX).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    VpOpBoot = 1U << 0, // from the start of the app until the dispatcher runs
    VpOpRadioProbe = 1U << 1, // vp_radio_hal_init: the probe of the external CC1101 (SPI, GPIO, EXTI)
    // 1U << 2 was the probe of the accelerometer (removed in 2.0): never written again, ignored when read
    VpOpSiren = 1U << 3, // the siren (and its preview) on the speaker
    VpOpLog = 1U << 4, // 2.0: a write of the session log (the Storage writes; 1.x: the same bit was the report export)
    VpOpExit = 1U << 5, // the teardown
} VpOp;

#define VP_OP_ALL ((uint8_t)(VpOpBoot | VpOpRadioProbe | VpOpSiren | VpOpLog | VpOpExit))
// The bit of the removed accelerometer probe: a lastrun.txt of an earlier version may carry it; it is dropped when the file is read.
#define VP_OP_RETIRED ((uint8_t)(1U << 2))
// The operations whose feature can be switched off. A crash in Boot or Exit is only recorded.
#define VP_OP_QUARANTINABLE ((uint8_t)(VpOpRadioProbe | VpOpSiren | VpOpLog))
#define VP_CRASH_COUNT_MAX  99U

typedef struct {
    uint8_t active; // operations that were entered and not left
    uint8_t quarantine; // features switched off (subset of VP_OP_QUARANTINABLE)
    uint8_t last_crash; // the `active` set of the last crash that was detected
    uint8_t crashes; // crashes detected so far, saturating at VP_CRASH_COUNT_MAX
} VpBreadcrumb;

// The longest line vp_breadcrumb_format can write, with the NUL: "VP1 a=3F q=1E l=3F c=99\n".
#define VP_BREADCRUMB_LINE_MAX 32U

// Strict parser: exactly the format above, nothing after the newline except an optional NUL. False (and *out untouched)
// for anything else: a truncated file, another version, garbage, bits outside VP_OP_ALL, a count above the maximum.
bool vp_breadcrumb_parse(const char* text, size_t length, VpBreadcrumb* out);

// Writes the line with its newline and a NUL. Returns the number of characters without the NUL, 0 when `capacity` is too small.
size_t vp_breadcrumb_format(const VpBreadcrumb* crumb, char* out, size_t capacity);

// What the start of a run makes of what the previous run left. A non-empty `active` is a crash: it becomes `last_crash`, its
// quarantinable operations join `quarantine`, the count grows, and `active` starts again empty. An empty `active` changes nothing.
VpBreadcrumb vp_breadcrumb_recover(VpBreadcrumb previous);

// The settings row "Safe mode" (1.1): what deleting lastrun.txt by hand did, without leaving the app. The switched-off features,
// the last crash and the crash count are cleared; `active` stays, so a crash in the rest of this run is still attributed.
VpBreadcrumb vp_breadcrumb_cleared(VpBreadcrumb crumb);

// Set / clear one operation (no-op for a value that is not exactly one VpOp bit).
VpBreadcrumb vp_breadcrumb_enter(VpBreadcrumb crumb, VpOp op);
VpBreadcrumb vp_breadcrumb_leave(VpBreadcrumb crumb, VpOp op);

// True when the feature behind `op` is switched off.
bool vp_quarantined(const VpBreadcrumb* crumb, VpOp op);

// Short English name of one operation ("radio probe"), "none" for 0, "?" for anything that is not exactly one VpOp bit.
const char* vp_op_name(uint8_t op);

// "radio probe, siren" for a set of operations (names joined by ", "); "none" for the empty set. Always NUL-terminated and
// truncated cleanly when `capacity` is too small. Returns the length without the NUL.
size_t vp_ops_text(uint8_t ops, char* out, size_t capacity);
