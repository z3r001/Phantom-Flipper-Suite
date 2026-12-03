#!/usr/bin/env python3
"""Checks that the sources of law_enforcement_sniffer/ only call symbols that an external app (FAP) may use.

An app can link only against entries marked `+` in targets/f7/api_symbols.csv; `-` means
"present in the firmware, not exported" (furi_hal_subghz_init, fminf, fmaxf are examples).
Usage:  MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_api_symbols.py [--self-test]
Exit code 0 = every external call / variable is exported.
"""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"
# Log / helper macros: they expand to exported functions, they are not symbols themselves.
MACROS = {"FURI_LOG_I", "FURI_LOG_W", "FURI_LOG_E", "FURI_LOG_D", "FURI_LOG_T", "UNUSED", "VP_ARRAY_LEN", "APP_ASSETS_PATH", "X", "offsetof", "furi_check",
          "__atomic_load_n", "__atomic_store_n", "SET_BIT", "CLEAR_BIT"}  # 2.0: furi_check is the firmware's macro (furi/core/check.h); the two are GCC builtins
KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "_Static_assert", "defined", "else", "do"}
VARIABLE_PREFIXES = ("message_", "sequence_", "furi_hal_", "gpio_")


def load_api(momentum: Path) -> dict[str, str]:
    api: dict[str, str] = {}
    for line in (momentum / "targets" / "f7" / "api_symbols.csv").read_text().splitlines():
        parts = line.split(",")
        if len(parts) >= 3 and parts[0] in ("Function", "Variable"):
            api[parts[2]] = parts[1]
    return api


def load_inline(momentum: Path) -> set[str]:
    """`static inline` functions of the headers an app may include (`Header,+,...`): they are compiled into the app, so they need no
    export. furi_hal_gpio_read() / furi_hal_gpio_write() are the ones the radio HAL uses."""
    names: set[str] = set()
    for line in (momentum / "targets" / "f7" / "api_symbols.csv").read_text().splitlines():
        parts = line.split(",")
        if len(parts) >= 3 and parts[0] == "Header" and parts[1] == "+" and parts[2].endswith(".h"):
            header = momentum / parts[2]
            if header.is_file():
                text = re.sub(r"/\*.*?\*/", "", header.read_text(encoding="utf-8", errors="replace"), flags=re.S)
                names |= set(re.findall(r"static\s+inline\s+[^;{()]*?\b([A-Za-z_]\w*)\s*\(", text))
    # 2.1: the WAV player drives TIM16 / TIM2 / DMA1 through the vendor's LL headers, whose functions are all `__STATIC_INLINE`
    # (compiled into the app, nothing to export). Only the two headers platform/vp_wav_hal.c includes are read.
    for name in ("stm32wbxx_ll_dma.h", "stm32wbxx_ll_tim.h"):
        header = momentum / "lib" / "stm32wb_hal" / "Inc" / name
        if header.is_file():
            text = re.sub(r"/\*.*?\*/", "", header.read_text(encoding="utf-8", errors="replace"), flags=re.S)
            names |= set(re.findall(r"__STATIC_INLINE\s+[^;{()]*?\b([A-Za-z_]\w*)\s*\(", text))
    return names


def strip(source: str) -> str:
    source = re.sub(r"/\*.*?\*/", "", source, flags=re.S)
    source = re.sub(r"//[^\n]*", "", source)
    source = re.sub(r"'(\\.|[^'\\])'", "''", source)  # character literals ('"' would otherwise open a string)
    return re.sub(r'"(\\.|[^"\\])*"', '""', source)


def definitions(text: str) -> set[str]:
    """Names of the functions, macros and static tables defined in one (comment-stripped) file."""
    local = set(re.findall(
        r"^\s*(?:static\s+)?(?:const\s+)?[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\([^;{]*\)\s*\{", text, flags=re.M))
    local |= set(re.findall(r"#define\s+([A-Za-z_]\w*)", text))
    # `static Type\n    name(...) {` (clang-format wraps long return types)
    local |= set(re.findall(r"^\s*static\s+[\w\s\*]+\n\s*([A-Za-z_]\w*)\s*\(", text, flags=re.M))
    # `static Type __attribute__((noinline)) name(...) {` (2.0: a GCC attribute between the type and the name)
    local |= set(re.findall(r"^\s*static\s+[\w\s\*]*__attribute__\s*\(\([^()]*(?:\([^()]*\))?[^()]*\)\)\s*([A-Za-z_]\w*)\s*\(", text, flags=re.M))
    # locally defined static variables / tables (`static const Type name = ...` or `name[] = ...`)
    local |= set(re.findall(r"^\s*static\s+[\w\s\*]+?\b([A-Za-z_]\w*)\s*(?:\[[^\]]*\])?\s*=", text, flags=re.M))
    # callbacks given by the caller: `typedef R (*Name)(...)` and a parameter `Name callback` of such a type
    local |= set(re.findall(r"\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(", text))
    fn_types = set(re.findall(r"\(\s*\*\s*([A-Za-z_]\w*Fn)\s*\)\s*\(", text)) | set(re.findall(r"typedef[^;()]*\(\s*\*\s*([A-Za-z_]\w*)\s*\)\s*\(", text)) | {"VpMeasureFn"}
    for fn_type in fn_types:
        local |= set(re.findall(r"\b" + fn_type + r"\s+([A-Za-z_]\w*)", text))
    return local


def problems(source: str, api: dict[str, str], extra_local: frozenset[str] = frozenset(), inline: frozenset[str] = frozenset()) -> list[tuple[str, str]]:
    """`extra_local`: names defined in the other files of the project (module functions)."""
    text = strip(source)
    local = set(extra_local) | definitions(text)
    return_types = set(re.findall(r"\b([A-Za-z_]\w*)\s*\(\s*\*", text))  # `bool (*Name)(..)`: the return type of a function pointer, not a call
    calls = {n for n in re.findall(r"\b([A-Za-z_]\w*)\s*\(", text) if not n.endswith("_t")} - KEYWORDS - MACROS - return_types
    refs = {n for n in re.findall(r"&\s*([A-Za-z_]\w*)", text) if n.startswith(VARIABLE_PREFIXES)}
    bad = []
    for name in sorted(calls | refs):
        if name in local or name in inline:
            continue
        status = api.get(name)
        if status != "+":
            bad.append((name, {"-": "NOT EXPORTED"}.get(status or "", "unknown")))
    return bad


def main() -> int:
    momentum = os.environ.get("MOMENTUM_DIR")
    if not momentum or not (Path(momentum) / "targets" / "f7" / "api_symbols.csv").is_file():
        print("ERROR: set MOMENTUM_DIR to a Momentum checkout", file=sys.stderr)
        return 2
    api = load_api(Path(momentum))
    inline = frozenset(load_inline(Path(momentum)))

    if "--self-test" in sys.argv:
        sample = "void f(void){ furi_hal_subghz_init(); float x = fminf(1.0f, 2.0f); furi_hal_subghz_idle(); }"
        found = {name for name, _ in problems(sample, api)}
        ok = found == {"furi_hal_subghz_init", "fminf"}
        print(("PASS" if ok else "FAIL") + f": the checker flags the two non-exported calls ({sorted(found)})")
        callback = "typedef uint32_t (*VpMeasureFn)(const char* t, size_t n, void* c);\nstatic uint32_t g(VpMeasureFn measure) { return measure(\"a\", 1, 0); }"
        cb_found = {name for name, _ in problems(callback, api)}
        cb_ok = not cb_found
        print(("PASS" if cb_ok else "FAIL") + f": a callback parameter and a function pointer typedef are not API symbols ({sorted(cb_found)})")
        gpio = "void h(void){ furi_hal_gpio_write(&gpio_ext_pa4, true); (void)furi_hal_gpio_read(&gpio_ext_pb2); furi_hal_gpio_init_simple(&gpio_ext_pc3, 0); }"
        gpio_found = {name for name, _ in problems(gpio, api, inline=inline)}
        gpio_ok = not gpio_found and {"furi_hal_gpio_read", "furi_hal_gpio_write"} <= inline
        print(("PASS" if gpio_ok else "FAIL") + f": header-inline GPIO calls and the exported pin variables are accepted ({sorted(gpio_found)})")
        wrong = "void h(void){ furi_hal_gpio_write(&gpio_ext_nonexistent, true); }"
        wrong_found = {name for name, _ in problems(wrong, api, inline=inline)}
        wrong_ok = wrong_found == {"gpio_ext_nonexistent"}
        print(("PASS" if wrong_ok else "FAIL") + f": a pin variable that does not exist is flagged ({sorted(wrong_found)})")
        return 0 if ok and cb_ok and gpio_ok and wrong_ok else 1

    files = sorted(list(APP.rglob("*.c")) + list(APP.rglob("*.h")))
    texts = {f: f.read_text(encoding="utf-8") for f in files}
    # Every function / macro / table defined anywhere in the project counts as local.
    defined = frozenset(n for t in texts.values() for n in definitions(strip(t)))
    total = 0
    for f, text in texts.items():
        for name, why in problems(text, api, defined, inline):
            print(f"{why:13s} {name:36s} {f.relative_to(ROOT)}")
            total += 1
    print(f"checked {len(files)} files")
    print("PASS: every external call and variable is exported (+)" if not total else f"FAIL: {total} problem(s)")
    return 1 if total else 0


if __name__ == "__main__":
    raise SystemExit(main())
