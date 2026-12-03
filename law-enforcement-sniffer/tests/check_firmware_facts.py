#!/usr/bin/env python3
"""Checks the facts about the firmware that the 1.2 screens of the app depend on: in the firmware's own sources, and by running the
firmware's own u8g2 (the same library and the same two fonts the Flipper uses).

Until 1.1 the settings were a firmware VariableItemList. 1.2 draws every screen itself: a View of the app's own (a locking model and a
draw callback on the Canvas), the shapes of u8g2, the firmware's fonts, bitmaps from images/ and the firmware's file browser. None
of that is a compile error when it is wrong: a rounded box smaller than its radius draws garbage, a text a pixel too wide runs under
its neighbour, a lock taken in the wrong order hangs the GUI, a frequency tuned without the firmware's check crashes the device. The
host simulator (tests/sim) copies the behavior it relies on from the firmware. This checker reads the firmware (a Momentum checkout)
and fails when a copy and its original differ, or when a fact the code relies on is no longer true:

  * applications/services/gui/view.c, view_i.h     a locking model is ONE recursive mutex taken by view_get_model() and given back by
                                                   view_commit_model() BEFORE its update callback; view_draw() holds it around the draw
                                                   callback (so a draw callback takes no lock of its own)
  * applications/services/gui/canvas.c             the fonts of the three FontXxx the app uses, UTF-8 drawing and measuring, the shapes
                                                   passed straight to u8g2 (no size guard), bitmaps drawn SOLID, the one way a font can
                                                   change under the app (a Momentum asset pack)
  * lib/u8g2 (compiled here and RUN)               rounded boxes and frames are exact and symmetric from 2 * (r + 1) on (u8g2's own rule;
                                                   the library is in fact exact from 2 * r), discs fill (2r + 1)^2, boxes / frames /
                                                   lines / dots cover exactly what the app assumes, the firmware's own bitmap routine =
                                                   u8g2_DrawXBM pixel for pixel, the two text fonts hold printable ASCII and nothing
                                                   more, the number font holds the digits and the point of the frequency editor, and the
                                                   ink of FontSecondary at the baseline of a control (capitals on rows 1 .. 7,
                                                   descenders to 9; only $ ( ) @ [ ] { | } rise to row 0) fits the 11 px control
  * applications/services/dialogs                  the file browser: the options struct, the defaults, the same string as result and
                                                   start path (the firmware's own apps do it)
  * targets/f7/furi_hal/furi_hal_subghz.c          every frequency the firmware calls valid is inside an RF path window after the
                                                   synthesizer's rounding (otherwise furi_hal_subghz_set_frequency_and_path() crashes)
  * furi/core/memmgr.c, targets/f7/inc/FreeRTOSConfig.h   realloc() = new block + copy + free; freed memory is wiped; malloc has no NULL
  * scripts/fbt/elfmanifest.py                     the manifest name is 32 bytes, ASCII
  * tests/sim/sim_impl.c, tests/sim/hdr/sim_api.h  the copies the simulator makes of all this are the originals
  * the app                                        the locks are balanced and held around nothing else, the draw callbacks take none,
                                                   only the fonts / bitmaps / options listed here are used, nothing tunes the radio
                                                   without the firmware's frequency check, no model holds a 64-bit value

Usage:  MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_firmware_facts.py
Exit code 0 = everything agrees.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"
SIM = ROOT / "tests" / "sim"
failures: list[str] = []
checks = 0


def check(condition: bool, message: str) -> None:
    global checks
    checks += 1
    if not condition:
        failures.append(message)


_COMMENTS = re.compile(r"(\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])*')|//[^\n]*|/\*.*?\*/", flags=re.S)


def strip_comments(text: str) -> str:
    """The text without its comments. One pass, leftmost first: a `/*` inside a `//` comment (or a `//` inside a string) is not a comment start."""
    return _COMMENTS.sub(lambda match: match.group(1) or " ", text)


def function_body(text: str, signature: str) -> str:
    """The text of the function whose definition starts with `signature` (from the signature to its closing brace)."""
    start = text.find(signature)
    if start < 0:
        return ""
    depth = 0
    for index in range(text.index("{", start), len(text)):
        depth += (text[index] == "{") - (text[index] == "}")
        if depth == 0:
            return text[start:index + 1]
    return ""


def functions(text: str) -> list[tuple[str, str]]:
    """(name, text) of every function defined at the left margin of a (comment free) C source."""
    found = []
    for match in re.finditer(r"^[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\{", text, flags=re.M):
        body = function_body(text, match.group(0))
        if body:
            found.append((match.group(1), body))
    return found


def in_order(text: str, *parts: str) -> bool:
    """Every part is in `text`, and they follow each other."""
    at = 0
    for part in parts:
        found = text.find(part, at)
        if found < 0:
            return False
        at = found + len(part)
    return True


def squash(text: str) -> str:
    return re.sub(r"\s+", " ", text).strip()


# ---------------------------------------------------------------------------------------------------------------------------------
# The host program: the firmware's own u8g2 (lib/u8g2) with the firmware's fonts, drawing on a 128 x 64 buffer exactly as Canvas does,
# and the firmware's own bitmap routine (canvas_draw_u8g2_bitmap_int, pasted from canvas.c by this script, not copied by hand).
# ---------------------------------------------------------------------------------------------------------------------------------
PROGRAM = r"""
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "u8g2.h"

extern const uint8_t u8g2_font_helvB08_tr[];
extern const uint8_t u8g2_font_haxrcorp4089_tr[];
extern const uint8_t u8g2_font_profont22_tn[];

static const u8x8_display_info_t info = {
    .chip_enable_level = 0, .chip_disable_level = 1, .post_chip_enable_wait_ns = 150, .pre_chip_disable_wait_ns = 50,
    .reset_pulse_width_ms = 1, .post_reset_wait_ms = 1, .sda_setup_time_ns = 50, .sck_pulse_width_ns = 120,
    .sck_clock_hz = 4000000UL, .spi_mode = 0, .i2c_bus_clock_100kHz = 4, .data_setup_time_ns = 40,
    .write_pulse_width_ns = 80, .tile_width = 16, .tile_height = 8, .default_x_offset = 0, .flipmode_x_offset = 4,
    .pixel_width = 128, .pixel_height = 64};
static uint8_t display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)arg_int; (void)arg_ptr;
    switch(msg) {
    case U8X8_MSG_DISPLAY_SETUP_MEMORY: u8x8_d_helper_display_setup_memory(u8x8, &info); return 1;
    case U8X8_MSG_DISPLAY_INIT: u8x8_d_helper_display_init(u8x8); return 1;
    default: return 1;
    }
}
static uint8_t null_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr; return 1; }

/* u8g2_buffer.c refers to the capture routines of u8x8_capture.c, which the firmware does not ship (Momentum has no such file in lib/u8g2); nothing here calls them */
uint8_t u8x8_capture_get_pixel_1(uint16_t x, uint16_t y, uint8_t* dest_ptr, uint8_t tile_width) { (void)x; (void)y; (void)dest_ptr; (void)tile_width; return 0; }
uint8_t u8x8_capture_get_pixel_2(uint16_t x, uint16_t y, uint8_t* dest_ptr, uint8_t tile_width) { (void)x; (void)y; (void)dest_ptr; (void)tile_width; return 0; }
void u8x8_capture_write_pbm_pre(uint8_t a, uint8_t b, void (*out)(const char* s)) { (void)a; (void)b; (void)out; }
void u8x8_capture_write_pbm_buffer(uint8_t* buffer, uint8_t a, uint8_t b, uint8_t (*gp)(uint16_t, uint16_t, uint8_t*, uint8_t), void (*out)(const char* s)) { (void)buffer; (void)a; (void)b; (void)gp; (void)out; }
void u8x8_capture_write_xbm_pre(uint8_t a, uint8_t b, void (*out)(const char* s)) { (void)a; (void)b; (void)out; }
void u8x8_capture_write_xbm_buffer(uint8_t* buffer, uint8_t a, uint8_t b, uint8_t (*gp)(uint16_t, uint16_t, uint8_t*, uint8_t), void (*out)(const char* s)) { (void)buffer; (void)a; (void)b; (void)gp; (void)out; }
/* the same for the kerning of u8g2_DrawExtendedUTF8 (u8g2_kerning.c is not part of this copy of u8g2); Canvas never draws kerned text */
uint8_t u8g2_GetKerning(u8g2_t* u8g2, u8g2_kerning_t* kt, uint16_t e1, uint16_t e2) { (void)u8g2; (void)kt; (void)e1; (void)e2; return 0; }
uint8_t u8g2_GetKerningByTable(u8g2_t* u8g2, const uint16_t* kt, uint16_t e1, uint16_t e2) { (void)u8g2; (void)kt; (void)e1; (void)e2; return 0; }

@BITMAP_FN@

static u8g2_t u;
static uint8_t* pixels(void) { return u8g2_GetBufferPtr(&u); }
static void fresh(void) { u8g2_ClearBuffer(&u); u8g2_SetDrawColor(&u, 1); }
static int ink(int x, int y) {
    if(x < 0 || y < 0 || x >= 128 || y >= 64) return 0;
    return (pixels()[(y / 8) * 128 + x] >> (y % 8)) & 1;
}
typedef struct { int x0, y0, x1, y1, n, lr, tb; } Box;
static Box measure(void) {
    Box b = {128, 64, -1, -1, 0, 1, 1};
    for(int y = 0; y < 64; y++) for(int x = 0; x < 128; x++) if(ink(x, y)) {
        if(x < b.x0) b.x0 = x; if(x > b.x1) b.x1 = x; if(y < b.y0) b.y0 = y; if(y > b.y1) b.y1 = y; b.n++;
    }
    if(b.n == 0) { b.x0 = b.y0 = b.x1 = b.y1 = -1; return b; }
    for(int y = b.y0; y <= b.y1; y++) for(int x = b.x0; x <= b.x1; x++) {
        if(ink(x, y) != ink(b.x0 + b.x1 - x, y)) b.lr = 0;
        if(ink(x, y) != ink(x, b.y0 + b.y1 - y)) b.tb = 0;
    }
    return b;
}
static void print_box(const char* head, const Box* b) {
    printf("%s x0=%d y0=%d x1=%d y1=%d lr=%d tb=%d n=%d\n", head, b->x0, b->y0, b->x1, b->y1, b->lr, b->tb, b->n);
}

static void shapes(void) {
    char head[96];
    for(int r = 1; r <= 5; r++) for(int w = 3; w <= 2 * r + 10; w++) for(int h = 3; h <= 2 * r + 10; h++) {
        fresh(); u8g2_DrawRBox(&u, 10, 10, (u8g2_uint_t)w, (u8g2_uint_t)h, (u8g2_uint_t)r);
        Box a = measure(); snprintf(head, sizeof head, "shape rbox r=%d w=%d h=%d", r, w, h); print_box(head, &a);
        fresh(); u8g2_DrawRFrame(&u, 10, 10, (u8g2_uint_t)w, (u8g2_uint_t)h, (u8g2_uint_t)r);
        Box f = measure(); snprintf(head, sizeof head, "shape rframe r=%d w=%d h=%d", r, w, h); print_box(head, &f);
    }
    for(int r = 1; r <= 6; r++) {
        fresh(); u8g2_DrawDisc(&u, 20, 20, (u8g2_uint_t)r, U8G2_DRAW_ALL);
        Box d = measure(); snprintf(head, sizeof head, "shape disc r=%d cx=20 cy=20", r); print_box(head, &d);
    }
    for(int w = 1; w <= 8; w++) for(int h = 1; h <= 8; h++) {
        fresh(); u8g2_DrawBox(&u, 10, 10, (u8g2_uint_t)w, (u8g2_uint_t)h);
        Box a = measure(); snprintf(head, sizeof head, "shape box w=%d h=%d", w, h); print_box(head, &a);
        fresh(); u8g2_DrawFrame(&u, 10, 10, (u8g2_uint_t)w, (u8g2_uint_t)h);
        Box f = measure(); snprintf(head, sizeof head, "shape frame w=%d h=%d", w, h); print_box(head, &f);
    }
    fresh(); u8g2_DrawLine(&u, 10, 10, 20, 10);
    printf("line kind=h ends=%d n=%d\n", ink(10, 10) && ink(20, 10), measure().n);
    fresh(); u8g2_DrawLine(&u, 10, 10, 10, 20);
    printf("line kind=v ends=%d n=%d\n", ink(10, 10) && ink(10, 20), measure().n);
    fresh(); u8g2_DrawLine(&u, 10, 10, 16, 14);
    printf("line kind=d ends=%d n=%d\n", ink(10, 10) && ink(16, 14), measure().n);
    fresh(); u8g2_DrawPixel(&u, 7, 9);
    printf("dot n=%d at=%d\n", measure().n, ink(7, 9));
}

static void font_report(const char* name, const uint8_t* font) {
    int latin = 0;
    u8g2_SetFont(&u, font); u8g2_SetFontMode(&u, 1);
    for(int c = 33; c < 127; c++) {
        char s[2] = {(char)c, 0};
        fresh(); u8g2_DrawUTF8(&u, 20, 30, s);
        Box b = measure();
        if(b.n == 0) continue;
        printf("glyph font=%s c=%d top=%d bottom=%d\n", name, c, b.y0 - 30, b.y1 - 30);
    }
    static const uint16_t beyond[] = {0xE9, 0xE2, 0xEE, 0x103, 0x219, 0x21B, 0x2192, 0x20AC};
    for(size_t i = 0; i < sizeof beyond / sizeof beyond[0]; i++) {
        fresh(); u8g2_DrawGlyph(&u, 20, 30, beyond[i]);
        if(measure().n > 0) latin++;
    }
    printf("font name=%s beyond_ascii=%d\n", name, latin);
}

static unsigned lcg = 12345U;
static uint8_t rnd(void) { lcg = lcg * 1103515245U + 12345U; return (uint8_t)(lcg >> 16); }

static void bitmaps(void) {
    static const int sizes[][2] = {{1, 1}, {3, 5}, {7, 7}, {8, 8}, {9, 5}, {11, 11}, {16, 9}, {22, 11}, {17, 13}};
    int cases = 0, mismatches = 0;
    const size_t total = 8U * (size_t)u8g2_GetBufferTileHeight(&u) * (size_t)u8g2_GetBufferTileWidth(&u);
    uint8_t* base = malloc(total); uint8_t* first = malloc(total);
    for(size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) for(int color = 0; color <= 1; color++) for(int round = 0; round < 8; round++) {
        const int w = sizes[s][0], h = sizes[s][1], row_bytes = (w + 7) / 8;
        uint8_t bits[64];
        for(int i = 0; i < row_bytes * h; i++) bits[i] = rnd();
        fresh(); for(int i = 0; i < 300; i++) u8g2_DrawPixel(&u, rnd() % 128, rnd() % 64);
        memcpy(base, pixels(), total);
        u8g2_SetDrawColor(&u, (uint8_t)color);
        canvas_draw_u8g2_bitmap_int(&u, 5, 5, (u8g2_uint_t)w, (u8g2_uint_t)h, false, false, bits);
        memcpy(first, pixels(), total);
        memcpy(pixels(), base, total);
        u8g2_SetDrawColor(&u, (uint8_t)color);
        u8g2_DrawXBM(&u, 5, 5, (u8g2_uint_t)w, (u8g2_uint_t)h, bits);
        cases++;
        if(memcmp(first, pixels(), total) != 0) mismatches++;
    }
    free(base); free(first);
    printf("bitmap cases=%d mismatches=%d transparency=%d\n", cases, mismatches, (int)u.bitmap_transparency);
}

int main(void) {
    uint8_t tile_h;
    u8g2_SetupDisplay(&u, display_cb, u8x8_cad_001, null_cb, null_cb);
    (void)u8g2_m_16_8_f(&tile_h);
    uint8_t* buffer = calloc(16U * 8U * tile_h, 1);
    u8g2_SetupBuffer(&u, buffer, tile_h, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8x8_InitDisplay(u8g2_GetU8x8(&u));
    shapes();
    font_report("secondary", u8g2_font_haxrcorp4089_tr);
    font_report("primary", u8g2_font_helvB08_tr);
    font_report("bignumbers", u8g2_font_profont22_tn);
    bitmaps();
    return 0;
}
"""

FONT_NAMES = ("u8g2_font_helvB08_tr", "u8g2_font_haxrcorp4089_tr", "u8g2_font_profont22_tn")


def extract_fonts(fonts_c: str) -> str | None:
    """The three fonts the Canvas maps FontPrimary / FontSecondary / FontBigNumbers to, cut out of the 30 MB u8g2_fonts.c."""
    parts = ['#include "u8g2.h"']
    for name in FONT_NAMES:
        match = re.search(r"^const uint8_t " + name + r"\[(\d+)\] U8G2_FONT_SECTION\(\"" + name + r"\"\) =\n(.*?\";)\n", fonts_c, flags=re.S | re.M)
        if match is None:
            return None
        parts.append(f'const uint8_t {name}[{match.group(1)}] U8G2_FONT_SECTION("{name}") =\n{match.group(2)}')
    return "\n".join(parts) + "\n"


def run_program(momentum: Path, bitmap_fn: str) -> list[str]:
    """Compiles the firmware's u8g2 and PROGRAM, runs it, returns its output lines (empty after a recorded failure)."""
    compiler = shutil.which("gcc") or shutil.which("cc")
    if compiler is None:
        check(False, "no C compiler on the host: u8g2 cannot be measured")
        return []
    u8g2_dir = momentum / "lib" / "u8g2"
    fonts_c = (u8g2_dir / "u8g2_fonts.c").read_text(encoding="utf-8", errors="replace")
    fonts = extract_fonts(fonts_c)
    check(fonts is not None, "u8g2_fonts.c no longer defines helvB08_tr, haxrcorp4089_tr and profont22_tn the way this checker cuts them out")
    if fonts is None:
        return []
    with tempfile.TemporaryDirectory(prefix="vp-fwfacts-") as folder:
        work = Path(folder)
        (work / "fonts.c").write_text(fonts, encoding="utf-8")
        (work / "probe.c").write_text(PROGRAM.replace("@BITMAP_FN@", bitmap_fn), encoding="utf-8")
        sources = [path for path in sorted(u8g2_dir.glob("*.c")) if path.name not in ("u8g2_fonts.c", "u8g2_glue.c")]
        sources += [work / "fonts.c", work / "probe.c"]

        def compile_one(source: Path) -> tuple[Path, subprocess.CompletedProcess[str]]:
            target = work / (source.stem + ".o")
            command = [compiler, "-std=gnu11", "-O1", "-w", f"-I{u8g2_dir}", "-c", str(source), "-o", str(target)]
            return target, subprocess.run(command, capture_output=True, text=True, check=False)

        with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as pool:
            results = list(pool.map(compile_one, sources))
        for target, done in results:
            if done.returncode != 0:
                check(False, f"{target.stem}.c does not compile on the host: {done.stderr.strip()[:300]}")
                return []
        binary = work / "probe"
        link = subprocess.run([compiler, "-o", str(binary), *[str(target) for target, _ in results], "-lm"], capture_output=True, text=True, check=False)
        check(link.returncode == 0, "the host program does not link: " + link.stderr.strip()[:300])
        if link.returncode != 0:
            return []
        run = subprocess.run([str(binary)], capture_output=True, text=True, check=False)
        check(run.returncode == 0, f"the host program failed: {run.stderr.strip()[:300]}")
        return run.stdout.splitlines() if run.returncode == 0 else []


# The glyphs that FontSecondary draws one row above its capitals (measured: top -8 against -7). A control's text never holds them:
# in a control they would touch the edge row of its box (a white pixel in the top edge of a black readout).
TALL_GLYPHS = frozenset("$()@[]{|}")


def check_measurements(lines: list[str], base_line: int, control_h: int) -> set[str]:
    """The output of PROGRAM against what the app's drawing code assumes. Returns the glyphs of FontSecondary that reach the top edge row."""
    shapes: dict[tuple[str, tuple[int, ...]], tuple[int, ...]] = {}
    for line in lines:
        match = re.match(r"shape (\w+) ((?:\w+=\d+ ?)+) x0=(-?\d+) y0=(-?\d+) x1=(-?\d+) y1=(-?\d+) lr=(\d) tb=(\d) n=(\d+)", line)
        if match:
            keys = tuple(int(value) for value in re.findall(r"=(\d+)", match.group(2)))
            shapes[(match.group(1), keys)] = tuple(int(group) for group in match.groups()[2:])
    check(len(shapes) > 1000, f"the host program measured {len(shapes)} shapes, not the whole grid")

    # Rounded boxes and frames: u8g2 documents "width and height at least 2 * (r + 1)"; the app (and the simulator's canvas) keep that.
    rule_shapes = rule_exact = inexact = 0
    worst = {r: 2 for r in range(1, 6)}  # r -> the largest short side of an inexact shape (the grid starts at 3)
    for (kind, keys), (x0, y0, x1, y1, lr, tb, _n) in shapes.items():
        if kind not in ("rbox", "rframe"):
            continue
        r, w, h = keys
        exact = (x0, y0, x1, y1) == (10, 10, 10 + w - 1, 10 + h - 1) and lr == 1 and tb == 1
        if w >= 2 * (r + 1) and h >= 2 * (r + 1):
            rule_shapes += 1
            rule_exact += exact
            check(exact, f"u8g2 {kind} r={r} {w}x{h} (at least 2 * (r + 1)) is not exact and symmetric: bbox {(x0, y0, x1, y1)} lr={lr} tb={tb}")
        if not exact:
            inexact += 1
            worst[r] = max(worst[r], min(w, h))
    smallest_exact = {r: side + 1 for r, side in worst.items()}  # every shape with both sides >= this is exact
    print(f"u8g2, measured: {rule_shapes} rounded shapes at or above 2 * (r + 1) are exact and symmetric ({rule_exact}); "
          f"the library is exact from {', '.join(f'r={r}: {side}' for r, side in sorted(smallest_exact.items()))} px on; {inexact} smaller ones are not")
    check(rule_shapes > 0 and rule_exact == rule_shapes, "a rounded box or frame of at least 2 * (r + 1) is not exact in the firmware's u8g2")
    check(inexact > 0, "u8g2 now draws every rounded shape correctly: the size rule of the simulator's canvas and of ui/vp_widgets.h is obsolete, review it")
    for (kind, keys), (x0, y0, x1, y1, lr, tb, _n) in shapes.items():
        if kind == "disc":
            r, cx, cy = keys
            check((x0, y0, x1, y1) == (cx - r, cy - r, cx + r, cy + r) and lr == 1 and tb == 1, f"u8g2 disc r={r} does not fill (2r + 1)^2 symmetric: {(x0, y0, x1, y1)}")
        elif kind in ("box", "frame"):
            w, h = keys
            check((x0, y0, x1, y1) == (10, 10, 10 + w - 1, 10 + h - 1), f"u8g2 {kind} {w}x{h} does not cover exactly x 10..{9 + w}, y 10..{9 + h}: {(x0, y0, x1, y1)}")

    lines_ok = {match.group(1): match.group(2) for line in lines if (match := re.match(r"line kind=(\w) ends=(\d) ", line))}
    check(lines_ok == {"h": "1", "v": "1", "d": "1"}, f"canvas_draw_line() no longer draws both end points of a line: {lines_ok}")
    check(any(re.fullmatch(r"dot n=1 at=1", line) for line in lines), "canvas_draw_dot() no longer draws exactly the pixel it is given")

    glyphs: dict[str, dict[str, tuple[int, int]]] = {}
    for line in lines:
        match = re.match(r"glyph font=(\w+) c=(\d+) top=(-?\d+) bottom=(-?\d+)", line)
        if match:
            glyphs.setdefault(match.group(1), {})[chr(int(match.group(2)))] = (int(match.group(3)), int(match.group(4)))
    check(set(glyphs) == {"secondary", "primary", "bignumbers"}, f"the host program did not measure the three fonts: {sorted(glyphs)}")
    beyond = {match.group(1): int(match.group(2)) for line in lines if (match := re.match(r"font name=(\w+) beyond_ascii=(\d+)", line))}
    printable = set(chr(code) for code in range(33, 127))

    tall: set[str] = set()
    secondary = glyphs.get("secondary", {})
    if secondary:
        check(set(secondary) == printable, f"FontSecondary lacks printable ASCII glyphs: {sorted(printable - set(secondary))}")
        body = (base_line + secondary["H"][0], base_line + secondary["H"][1])  # a capital's body; the tail of Q is no body
        descenders = base_line + max(secondary[c][1] for c in "gjpqy")
        every = (base_line + min(top for top, _ in secondary.values()), base_line + max(bottom for _, bottom in secondary.values()))
        tall = {c for c, (top, _) in secondary.items() if base_line + top <= 0}
        print(f"FontSecondary at a baseline of {base_line} px: capitals on rows {body[0]} .. {body[1]}, descenders to row {descenders}, "
              f"every printable glyph on {every[0]} .. {every[1]} of {control_h}; the glyphs on row 0: {''.join(sorted(tall))}")
        check(body == (1, 7), f"FontSecondary at the baseline of a control no longer draws its capitals on rows 1 .. 7: {body}")
        check(descenders <= control_h - 2, f"the descenders of FontSecondary reach row {descenders}: the bottom edge row {control_h - 1} of a control")
        check(every[0] >= 0 and every[1] <= control_h - 2, f"the ink of FontSecondary leaves the control: rows {every} of {control_h}")
        check(tall == TALL_GLYPHS, f"the glyphs of FontSecondary that reach the top row of a control are now {''.join(sorted(tall))}, not {''.join(sorted(TALL_GLYPHS))}: update TALL_GLYPHS and the comment in ui/vp_widgets.c")
    primary = glyphs.get("primary", {})
    if primary:
        check(set(primary) == printable, f"FontPrimary lacks printable ASCII glyphs: {sorted(printable - set(primary))}")
        header = (10 + min(top for top, _ in primary.values()), 10 + max(bottom for _, bottom in primary.values()))
        capitals = (10 + primary["H"][0], 10 + primary["H"][1])
        print(f"FontPrimary at the baseline of the header (10 px): capitals on rows {capitals[0]} .. {capitals[1]}, every printable glyph on rows {header[0]} .. {header[1]} of the 12 px bar")
        check(header[0] >= 0 and header[1] <= 11, f"FontPrimary does not fit the 12 px header bar at baseline 10: rows {header}")
        check(capitals == (2, 9), f"the capitals of FontPrimary at the baseline of the header are not centred on rows 2 .. 9 any more: {capitals}")
    numbers = glyphs.get("bignumbers", {})
    if numbers:
        need = set("0123456789.")  # what the frequency editor draws ("DDD.DDDDD", core/vp_settings_rows.c vp_settings_frequency_text)
        check(need <= set(numbers), f"the number font lacks glyphs the frequency editor draws: {sorted(need - set(numbers))}")
        digits = [numbers[c] for c in "0123456789"]
        check(len(set(digits)) == 1, f"the digits of the number font no longer share one top and bottom row: {digits}")
    for name, count in beyond.items():
        check(count == 0, f"the {name} font now has glyphs beyond ASCII: vp_ascii_fold() and the simulator's ASCII rule may be relaxed, review them")
    check(set(beyond) == {"secondary", "primary", "bignumbers"}, f"the host program did not test the three fonts for glyphs beyond ASCII: {sorted(beyond)}")
    bitmap = next((dict(re.findall(r"(\w+)=(-?\d+)", line.split(" ", 1)[1])) for line in lines if line.startswith("bitmap ")), {})
    check(bitmap.get("cases") == "144" and bitmap.get("mismatches") == "0",
          f"the firmware's bitmap routine and u8g2_DrawXBM (what the simulator uses) differ: {bitmap}")
    check(bitmap.get("transparency") == "0", "a fresh u8g2 no longer draws bitmaps solid (bitmap_transparency is not 0)")
    return tall


# The files whose string literals reach the text of a control (the value words, the numbers, the language names, the counts). The radar's
# own lines ("--- (no uplinks)") are plain text on the page, not in a control, and may hold parentheses.
CONTROL_TEXT_FILES = ("core/vp_lang.c", "core/vp_settings_rows.c", "core/vp_telemetry.c", "ui/vp_settings_draw.c")


def check_control_text(tall: set[str]) -> None:
    """No string literal that can end up in a control holds a glyph that rises to the top edge row of the control."""
    literals = 0
    for relative in CONTROL_TEXT_FILES:
        text = strip_comments((APP / relative).read_text(encoding="utf-8"))
        text = re.sub(r"^\s*#\s*include[^\n]*$", "", text, flags=re.M)
        text = re.sub(r"'(?:[^'\\\n]|\\.)+'", " ", text)  # a character literal such as '"' is no string delimiter
        for literal in re.findall(r'"((?:[^"\\\n]|\\.)*)"', text):
            literals += 1
            risen = sorted(set(literal) & tall)
            check(not risen, f"{relative}: the string \"{literal}\" holds {''.join(risen)}, which FontSecondary draws on the top edge row of a control (ui/vp_widgets.c)")
    check(literals > 100, f"only {literals} string literals were scanned for the tall glyphs: CONTROL_TEXT_FILES no longer covers the texts")
    print(f"{literals} string literals of the text tables and value words hold none of {''.join(sorted(tall))}")


def main() -> int:
    momentum_env = os.environ.get("MOMENTUM_DIR")
    if not momentum_env or not (Path(momentum_env) / "applications" / "services" / "gui" / "view.c").is_file():
        print("ERROR: set MOMENTUM_DIR to the Momentum checkout (its sources are the reference of this check)", file=sys.stderr)
        return 2
    momentum = Path(momentum_env)

    def firmware(relative: str, comments: bool = False) -> str:
        text = (momentum / relative).read_text(encoding="utf-8", errors="replace")
        return text if comments else strip_comments(text)

    # ---- 1. View: the locking model ----
    view = firmware("applications/services/gui/view.c")
    view_i = firmware("applications/services/gui/view_i.h")
    check(re.search(r"typedef struct \{\s*FuriMutex\* mutex;\s*uint8_t data\[\];\s*\} ViewModelLocking;", view_i) is not None,
          "ViewModelLocking is no longer {mutex, data[]}: the layout of a locking model changed")
    alloc = function_body(view, "void view_allocate_model(")
    check(all(part in alloc for part in ("furi_check(size > 0);", "furi_check(view->model_type == ViewModelTypeNone);", "furi_check(view->model == NULL);",
                                          "malloc(sizeof(ViewModelLocking) + size)", "model->mutex = furi_mutex_alloc(FuriMutexTypeRecursive);", "furi_crash();")),
          "view_allocate_model() changed: size > 0, one model per view, a RECURSIVE mutex for a locking model, a crash for an unknown type")
    get_model = function_body(view, "void* view_get_model(")
    check(in_order(get_model, "ViewModelTypeLocking", "furi_check(furi_mutex_acquire(model->mutex, FuriWaitForever) == FuriStatusOk);", "return model->data;", "return view->model;"),
          "view_get_model() no longer takes the model's mutex (waiting forever) and returns the data")
    commit = function_body(view, "void view_commit_model(View* view, bool update) {")
    check(in_order(commit, "view_unlock_model(view);", "if(update && view->update_callback) {", "view->update_callback(view, view->update_callback_context);"),
          "view_commit_model() no longer unlocks the model BEFORE it calls the update callback (and only when `update`)")
    check("furi_check(furi_mutex_release(model->mutex) == FuriStatusOk);" in function_body(view, "void view_unlock_model("),
          "view_unlock_model() no longer ends in furi_check(furi_mutex_release()): a release by a thread that does not hold the lock no longer crashes")
    check(in_order(function_body(view, "void view_draw("), "void* data = view_get_model(view);", "view->draw_callback(canvas, data);", "view_unlock_model(view);"),
          "view_draw() no longer holds the model lock around the draw callback (a draw callback would have to lock the model itself)")
    check("return view->input_callback(event, view->context);" in function_body(view, "bool view_input("), "view_input() no longer passes the view's context to the input callback")

    # ---- 2. Canvas ----
    canvas_raw = firmware("applications/services/gui/canvas.c", comments=True)
    canvas = strip_comments(canvas_raw)
    set_font = function_body(canvas, "void canvas_set_font(Canvas* canvas, Font font)")
    mapping = dict(re.findall(r"case (Font\w+):\s*u8g2_SetFont\(&canvas->fb, (\w+)\);", set_font))
    check(mapping.get("FontPrimary") == "u8g2_font_helvB08_tr" and mapping.get("FontSecondary") == "u8g2_font_haxrcorp4089_tr" and mapping.get("FontBigNumbers") == "u8g2_font_profont22_tn",
          f"canvas_set_font() no longer maps FontPrimary / FontSecondary / FontBigNumbers to helvB08 / haxrcorp4089 / profont22_tn: {mapping}")
    check("u8g2_SetFontMode(&canvas->fb, 1);" in set_font, "canvas_set_font() no longer selects the transparent font mode")
    check("asset_packs->fonts[font]" in set_font, "an asset pack can no longer replace the fonts: the caveat in the documents (text widths measured with the stock fonts) is obsolete")
    check("u8g2_DrawUTF8(&canvas->fb, x, y, str);" in function_body(canvas, "void canvas_draw_str(Canvas* canvas"), "canvas_draw_str() is no longer u8g2_DrawUTF8()")
    check("return u8g2_GetUTF8Width(&canvas->fb, str);" in function_body(canvas, "uint16_t canvas_string_width("), "canvas_string_width() is no longer u8g2_GetUTF8Width()")
    for name, call in (("canvas_draw_rbox(", "u8g2_DrawRBox(&canvas->fb, x, y, width, height, radius);"), ("canvas_draw_rframe(", "u8g2_DrawRFrame(&canvas->fb, x, y, width, height, radius);"),
                       ("canvas_draw_disc(", "u8g2_DrawDisc(&canvas->fb, x, y, radius, U8G2_DRAW_ALL);"), ("canvas_draw_box(", "u8g2_DrawBox(&canvas->fb, x, y, width, height);"),
                       ("canvas_draw_frame(", "u8g2_DrawFrame(&canvas->fb, x, y, width, height);"), ("canvas_draw_line(", "u8g2_DrawLine(&canvas->fb, x1, y1, x2, y2);"),
                       ("canvas_draw_dot(", "u8g2_DrawPixel(&canvas->fb, x, y);")):
        body = function_body(canvas, "void " + name)
        check(call in body and "furi_check(width" not in body and "furi_check(radius" not in body, f"{name[:-1]}() is no longer a direct call of u8g2 ({call}) without a size guard")
    bitmap_fn = re.search(r"static void canvas_draw_u8g2_bitmap_int\(.*?\n\}\n", canvas_raw, flags=re.S)
    check(bitmap_fn is not None, "canvas_draw_u8g2_bitmap_int() was not found in the firmware's canvas.c")
    check(len(re.findall(r"u8g2_SetBitmapMode\(", canvas)) == 1 and "u8g2_SetBitmapMode(&canvas->fb, alpha ? 1 : 0);" in function_body(canvas, "void canvas_set_bitmap_mode("),
          "something besides canvas_set_bitmap_mode() changes the bitmap mode of the canvas: icons may no longer be drawn solid")
    icon = function_body(canvas, "void canvas_draw_icon(Canvas* canvas")
    check(in_order(icon, "asset_packs_swap_icon(icon)", "canvas_draw_u8g2_bitmap(", "IconRotation0"), "canvas_draw_icon() no longer draws the icon bitmap with rotation 0 after the asset pack's swap")
    swap = function_body(strip_comments((momentum / "lib/momentum/asset_packs.c").read_text(encoding="utf-8", errors="replace")), "const Icon* asset_packs_swap_icon(")
    check("FLASH_BASE" in swap and "icon_swap->original == requested" in swap, "asset_packs_swap_icon() no longer leaves icons outside the flash (the app's own, in RAM) alone")

    # ---- 3. u8g2, measured ----
    measured = run_program(momentum, bitmap_fn.group(0) if bitmap_fn else "")
    widgets = strip_comments((APP / "ui/vp_widgets.c").read_text(encoding="utf-8"))
    widgets_h = strip_comments((APP / "ui/vp_widgets.h").read_text(encoding="utf-8"))
    baseline = re.search(r"#define CONTROL_BASELINE\s+(\d+)", widgets)
    control_h = re.search(r"#define VP_CONTROL_H\s+(\d+)", widgets_h)
    check(baseline is not None and control_h is not None, "CONTROL_BASELINE / VP_CONTROL_H were not found in ui/vp_widgets.[ch]")
    if measured and baseline and control_h:
        tall = check_measurements(measured, int(baseline.group(1)), int(control_h.group(1)))
        check_control_text(tall)

    # ---- 4. the file browser ----
    dialogs_h = firmware("applications/services/dialogs/dialogs.h")
    options = re.search(r"typedef struct \{([^{}]*)\} DialogsFileBrowserOptions;", dialogs_h)
    fields = re.findall(r"(\w+);", options.group(1)) if options else []
    check(fields[:9] == ["extension", "base_path", "skip_assets", "hide_dot_files", "icon", "hide_ext", "item_loader_callback", "item_loader_context", "select_right"],
          f"DialogsFileBrowserOptions changed: {fields}")
    sim_api = strip_comments((SIM / "hdr/sim_api.h").read_text(encoding="utf-8"))
    sim_options = re.search(r"typedef struct \{([^{}]*)\} DialogsFileBrowserOptions;", sim_api)
    check(sim_options is not None and re.findall(r"(\w+);", sim_options.group(1)) == fields, "the simulator's DialogsFileBrowserOptions is not the firmware's (same fields, same order)")
    dialogs_c = firmware("applications/services/dialogs/dialogs.c")
    basic = function_body(dialogs_c, "void dialog_file_browser_set_basic_options(")
    assignments = sorted(squash(item) for item in re.findall(r"options->\w+ = [^;]+;", basic))
    sim_impl = strip_comments((SIM / "sim_impl.c").read_text(encoding="utf-8"))
    sim_basic = function_body(sim_impl, "void dialog_file_browser_set_basic_options(")
    check(len(assignments) == 9 and assignments == sorted(squash(item) for item in re.findall(r"options->\w+ = [^;]+;", sim_basic)),
          "dialog_file_browser_set_basic_options() of the simulator does not set the same defaults as the firmware's")
    show = function_body(firmware("applications/services/dialogs/dialogs_api.c"), "bool dialog_file_browser_show(")
    check(all(part in show for part in (".result_path = result_path,", ".preselected_filename = path,", ".hide_ext = options ? options->hide_ext : true,",
                                        ".extension = options ? options->extension : \"\",", "furi_string_get_cstr(base_path)",
                                        "storage_common_resolve_path_and_ensure_app_directory(storage, base_path);")),
          "dialog_file_browser_show() changed: result path, start path, extension, hide_ext or base path are no longer handled the way the app uses them")
    same_string = sum(1 for path in (momentum / "applications/main").rglob("*.c")
                      if re.search(r"dialog_file_browser_show\(\s*[\w>.-]+,\s*([\w>.-]+),\s*\1,", path.read_text(encoding="utf-8", errors="replace")))
    check(same_string >= 2, "no firmware application passes ONE string as the result and the start path of dialog_file_browser_show() any more (the app does)")

    # ---- 5. SubGHz: valid frequencies and the RF path windows ----
    subghz = firmware("targets/f7/furi_hal/furi_hal_subghz.c")
    valid = function_body(subghz, "bool furi_hal_subghz_is_frequency_valid(")
    bands = [(int(a), int(b)) for a, b in re.findall(r"value >= (\d+) && value <= (\d+)", valid)]
    path_body = function_body(subghz, "uint32_t furi_hal_subghz_set_frequency_and_path(")
    windows = [(int(a), int(b)) for a, b in re.findall(r"value >= (\d+) && value <= (\d+)", path_body)]
    check(len(bands) == 3 and len(windows) == 3 and "furi_crash(" in path_body, f"the bands ({bands}) or the RF path windows ({windows}) of the firmware changed")
    regs = firmware("lib/drivers/cc1101_regs.h")
    quartz, divider = re.search(r"#define CC1101_QUARTZ\s+(\d+)", regs), re.search(r"#define CC1101_FDIV\s+(0x[0-9A-Fa-f]+|\d+)", regs)
    check(quartz is not None and divider is not None, "the CC1101 crystal / divider were not found")
    if quartz and divider and len(bands) == 3 and len(windows) == 3:
        crystal, fdiv = int(quartz.group(1)), int(divider.group(1), 0)

        def synth(value: int) -> int:  # cc1101_set_frequency(): word = value * FDIV / QUARTZ, real = word * QUARTZ / FDIV (integer arithmetic)
            return (value * fdiv // crystal) * crystal // fdiv

        stray = [value for low, high in bands for value in list(range(low, high + 1, 1000)) + [low, high]
                 if not any(a <= synth(value) <= b for a, b in windows)]
        check(not stray, f"{len(stray)} frequencies that furi_hal_subghz_is_frequency_valid() accepts fall outside every RF path window after the synthesizer's rounding (the device would crash), e.g. {stray[:3]}")
        sim_valid = re.findall(r"f >= (\d+)U? && f <= (\d+)U?", function_body(sim_impl, "static bool freq_valid(") or sim_impl[sim_impl.find("freq_valid"):sim_impl.find("freq_valid") + 400])
        check([(int(a), int(b)) for a, b in sim_valid] == bands, f"the simulator's frequency check ({sim_valid}) is not the firmware's ({bands})")

    # ---- 5b. 2.0: what the VCO choice and the lock check of the internal chip rely on (platform/vp_radio_hal.c) ----
    set_freq = function_body(subghz, "uint32_t furi_hal_subghz_set_frequency(uint32_t value)")
    check(in_order(set_freq, "furi_hal_spi_acquire(&furi_hal_spi_bus_handle_subghz)", "cc1101_set_frequency(", "cc1101_calibrate(",
                   "cc1101_wait_status_state(&furi_hal_spi_bus_handle_subghz, CC1101StateIDLE", "furi_hal_spi_release(&furi_hal_spi_bus_handle_subghz)"),
          "furi_hal_subghz_set_frequency() no longer writes FREQ, calibrates and waits for IDLE inside one bus acquire (FSCAL1 is read right after it)")
    check("TEST0" not in strip_comments(subghz) and "FSCAL2" not in strip_comments(subghz) and "TEST0" not in strip_comments(firmware("lib/drivers/cc1101.c")),
          "the firmware now writes TEST0 / FSCAL2 itself: the app's choice of the VCO core would be overwritten")
    preset_load = function_body(subghz, "void furi_hal_subghz_load_custom_preset(const uint8_t* preset_data)")
    check(preset_load.index("furi_hal_subghz_reset()") < preset_load.index("cc1101_write_reg("),
          "furi_hal_subghz_load_custom_preset() no longer resets the chip first (the app takes TEST0 / FSCAL2 at their reset values after it)")
    check("furi_hal_subghz_reset();" in function_body(subghz, "void furi_hal_subghz_load_registers(const uint8_t* data)"),
          "furi_hal_subghz_load_registers() no longer resets the chip (the app does not use it for the VCO core because of that reset)")
    spi_cfg = strip_comments(firmware("targets/f7/furi_hal/furi_hal_spi_config.c"))
    sub_handle = re.search(r"const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz = \{(.*?)\};", spi_cfg, flags=re.S)
    check(sub_handle is not None and ".miso = &gpio_spi_r_miso" in sub_handle.group(1) and ".cs = &gpio_subghz_cs" in sub_handle.group(1),
          "furi_hal_spi_bus_handle_subghz is no longer the r bus with its MISO pin and the CC1101's chip select (the app waits on that MISO)")
    driver = strip_comments(firmware("lib/drivers/cc1101.c"))
    check("while(furi_hal_gpio_read(handle->miso))" in driver, "the firmware's CC1101 driver no longer waits for MISO to fall after CS (the app's SPI link does the same)")
    check(re.search(r"Variable,\+,furi_hal_spi_bus_handle_subghz,", firmware("targets/f7/api_symbols.csv")) is not None,
          "furi_hal_spi_bus_handle_subghz is no longer exported to applications")

    # ---- 6. the allocator ----
    memmgr = firmware("furi/core/memmgr.c")
    realloc = function_body(memmgr, "void* realloc(void* ptr, size_t size)")
    check("void* p = pvPortMalloc(size);" in realloc and "vPortFree(ptr);" in realloc and realloc.index("pvPortMalloc(size)") < realloc.rindex("vPortFree(ptr)"),
          "Furi's realloc() no longer allocates a new block before it frees the old one")
    check(re.search(r"#define\s+configHEAP_CLEAR_MEMORY_ON_FREE\s+1\b", firmware("targets/f7/inc/FreeRTOSConfig.h")) is not None, "configHEAP_CLEAR_MEMORY_ON_FREE is no longer 1 (freed memory would keep its old contents)")
    check('furi_check(pvReturn, xWantedSize ? "out of memory" : "malloc(0)");' in firmware("furi/core/memmgr_heap.c"),
          "pvPortMalloc() no longer ends in furi_check() when the heap is exhausted (the app's malloc() calls have no NULL check on purpose)")

    # ---- 7. the manifest ----
    elf = firmware("scripts/fbt/elfmanifest.py")
    check('"<hI32s?32s"' in elf and "bytes(self.name.encode(\"ascii\"))" in elf, "the manifest's name is no longer 32 bytes of ASCII (scripts/fbt/elfmanifest.py)")
    fam = (APP / "application.fam").read_text(encoding="utf-8")
    name = re.search(r'^\s*name="([^"]*)",', fam, flags=re.M)
    check(name is not None and len(name.group(1)) <= 31 and name.group(1).isascii(), f"the name in application.fam is not 31 ASCII characters at most: {name.group(1) if name else None}")

    # ---- 8. the simulator's copies of the View code ----
    check("PTHREAD_MUTEX_RECURSIVE" in sim_impl and "model_locking" in sim_impl, "the simulator's locking model is no longer a recursive mutex")
    sim_commit = function_body(sim_impl, "void view_commit_model(View* v, bool update)")
    check(in_order(sim_commit, 'view_model_unlock(v, "view_commit_model()");', "if(update && v->vd)", "request_redraw("), "the simulator's view_commit_model() does not unlock before the redraw, as the firmware's does")
    check(in_order(function_body(sim_impl, "static void* gui_thread(void* p)"), "view_model_lock(v);", "v->draw(vd->canvas", 'view_model_unlock(v, "view_draw()")'),
          "the simulator's GUI thread does not hold the model lock around the draw callback")
    sim_font = function_body(sim_impl, "void canvas_set_font(Canvas* c, Font font)")
    check(all(part in sim_font for part in ("FontPrimary) u8g2_SetFont(&c->fb, u8g2_font_helvB08_tr)", "FontSecondary) u8g2_SetFont(&c->fb, u8g2_font_haxrcorp4089_tr)",
                                            "FontBigNumbers) u8g2_SetFont(&c->fb, u8g2_font_profont22_tn)", "u8g2_SetFontMode(&c->fb, 1)")),
          "the simulator's fonts are not the firmware's mapping")

    # ---- 9. the app ----
    sources = {path: strip_comments(path.read_text(encoding="utf-8")) for path in sorted(APP.rglob("*.[ch]"))}
    every = "\n".join(sources.values())
    rel = {str(path.relative_to(APP)): text for path, text in sources.items()}
    check("variable_item_list" not in every and "VariableItem" not in every, "the app still uses the firmware's VariableItemList (1.2 draws its settings itself)")
    locking = [name for name, text in rel.items() if name.endswith(".c") and "ViewModelTypeLocking" in text]
    check(sorted(locking) == ["ui/vp_view_radar.c", "ui/vp_view_settings.c"], f"the views with a locking model are not the two this checker knows: {locking}")
    forbidden = ("vp_state_", "state_lock", "furi_mutex_", "vp_alert_", "vp_diag_", "view_dispatcher_", "storage_", "dialog_", "furi_delay", "furi_thread_", "furi_record_", "notification_", "furi_hal_")
    for name in locking:
        for function, body in functions(rel[name]):
            gets = [match.start() for match in re.finditer(r"\bview_get_model\(", body)]
            commits = [match.start() for match in re.finditer(r"\bview_commit_model\(", body)]
            check(len(gets) == len(commits), f"{name}: {function}() takes the model lock {len(gets)} times and gives it back {len(commits)} times")
            for opened, closed in zip(gets, commits):
                held = body[opened:closed]
                check(closed > opened, f"{name}: {function}() commits the model before it gets it")
                check(not any(word in held for word in forbidden) and "return" not in held,
                      f"{name}: {function}() holds the model lock around something else than the model (state, alerts, storage, dialogs, a return): the state is read or written first, the model after")
    draw_callbacks = ("ui/vp_settings_draw.c", "ui/vp_radar_draw.c")
    check(all(not re.search(r"view_get_model|furi_mutex_|state_lock|vp_state_", rel[name]) for name in draw_callbacks),
          "a draw callback takes a lock or reads the shared state (the firmware holds the model lock around it already)")
    check(set(re.findall(r"canvas_set_font\(\w+, (\w+)\)", every)) <= {"FontPrimary", "FontSecondary", "FontBigNumbers"}, "the app uses a font that the simulator and this checker do not know")
    check(not re.search(r"canvas_set_bitmap_mode|canvas_draw_bitmap|canvas_draw_icon_ex|canvas_draw_icon_animation|canvas_set_custom_u8g2_font|canvas_set_orientation|canvas_draw_xbm", every),
          "the app draws bitmaps in a way other than canvas_draw_icon() (solid): the simulator's icons would differ")
    browser = [name for name, text in rel.items() if "dialog_file_browser_show(" in text]
    check(browser == [], f"2.1: the app opens no file browser any more (the CSV and WAV pickers are gone): {browser}")
    radio = rel["platform/vp_radio.c"]
    check(radio.count("vp_radio_hal_set_frequency(") == 1 and radio.find("if(!vp_radio_hal_is_frequency_valid(app, freq)) return result;") != -1
          and radio.find("if(!vp_radio_hal_is_frequency_valid(app, freq)) return result;") < radio.find("vp_radio_hal_set_frequency("),
          "platform/vp_radio.c tunes the radio before the firmware's frequency check (a bad frequency crashes the device)")
    callers = [name for name, text in rel.items() if name.endswith(".c") and "vp_radio_hal_set_frequency(" in text and name != "platform/vp_radio_hal.c"]
    check(callers == ["platform/vp_radio.c"], f"vp_radio_hal_set_frequency() is called from {callers}: one guarded call site is the rule")
    structs = {tag: body for text in rel.values() for body, tag in re.findall(r"typedef struct \w*\s*\{([^{}]*)\}\s*(\w+);", text)}
    models = re.findall(r"view_allocate_model\([^;]*sizeof\((\w+)\)\)", every)
    check(sorted(models) == ["RadarModel", "SettingsModel"] and all(model in structs for model in models),
          f"the types of the view models ({models}) were not all found as typedef structs without nested braces")
    reach: set[str] = set()
    pending = [model for model in models if model in structs]
    while pending:
        current = pending.pop()
        if current not in reach:
            reach.add(current)
            pending += [word for word in re.findall(r"\b([A-Za-z_]\w*)\b", structs[current]) if word in structs]
    wide = sorted(tag for tag in reach if re.search(r"\b(uint64_t|int64_t|double|long long)\b", structs[tag]))
    check(not wide, f"a view model holds a 64-bit member ({wide}): the data of a locking model starts 4 bytes into the allocation, 64-bit members would be misaligned")
    print(f"the view models and everything they hold: {', '.join(sorted(reach))}")

    # ---- 2.0: the sound without a thread (platform/vp_sound.c): what the timer service and the speaker HAL guarantee ----
    timer = firmware("furi/core/timer.c")
    rtos = firmware("targets/f7/inc/FreeRTOSConfig.h")
    speaker = firmware("targets/f7/furi_hal/furi_hal_speaker.c")
    check(re.search(r"#define\s+configTIMER_TASK_STACK_DEPTH\s+256\b", rtos) is not None,
          "the timer service no longer has 256 words (1 KB) of stack: the limit of the sound callback in tests/check_stack_frames.py is stale")
    check(in_order(function_body(timer, "void furi_timer_flush("), "xTimerPendFunctionCall(furi_timer_flush_epilogue", "xEventGroupWaitBits("),
          "furi_timer_flush() no longer waits until the timer service has run a function queued behind every command (the sound's reap relies on it)")
    check("xTimerChangePeriod(hTimer, ticks, portMAX_DELAY)" in function_body(timer, "FuriStatus furi_timer_start("),
          "furi_timer_start() no longer (re)starts the timer through xTimerChangePeriod()")
    check(re.search(r"furi_mutex_get_owner\(furi_hal_speaker_mutex\)\s*==\s*furi_thread_get_current_id\(\)", function_body(speaker, "bool furi_hal_speaker_is_mine(")) is not None,
          "furi_hal_speaker_is_mine() no longer compares the owner of the speaker with the calling thread (the sound acquires and drives it from one thread)")
    check(all("furi_check(furi_hal_speaker_is_mine());" in function_body(speaker, sig) for sig in
              ("void furi_hal_speaker_start(", "void furi_hal_speaker_set_volume(", "void furi_hal_speaker_stop(", "void furi_hal_speaker_release(")),
          "a speaker call no longer checks that the caller owns the speaker")
    check("furi_mutex_acquire(furi_hal_speaker_mutex, timeout) == FuriStatusOk" in function_body(speaker, "bool furi_hal_speaker_acquire("),
          "furi_hal_speaker_acquire() no longer takes the speaker with the caller's timeout (the sound uses 0: never waits)")
    sound = rel["platform/vp_sound.c"]
    callback = function_body(sound, "static void sound_timer_callback(")
    check("furi_hal_speaker_acquire(0U)" in callback and "FURI_LOG" not in callback and "FuriWaitForever" not in sound.split("static bool sound_start(")[0],
          "the sound's timer callback (or a function before sound_start) waits, logs, or takes the speaker with a timeout")

    for failure in failures:
        print("FAIL:", failure)
    print(f"{checks} checks, {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
