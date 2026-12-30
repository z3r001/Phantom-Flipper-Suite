#!/usr/bin/env python3
"""Decodes the registers of a Cortex-M4 fault (the STM32WB55 of the Flipper Zero) captured with SWD, and prints the addr2line commands.

Why: finding VP-AUD-001 (a BusFault at start-up whose cause is not confirmed) can only be closed with the registers of the crash
(README section 9.5). This tool turns the raw numbers into words, so that nobody has to look the bits up under pressure.

Usage:
  python3 tests/decode_fault.py --cfsr 0x00008200 --hfsr 0x40000000 --bfar 0x20001234 --pc 0x0800ABCD --lr 0x0800ABCD [--elf app.elf]
  python3 tests/decode_fault.py --self-test

The bit layout is the one of the Arm v7-M Architecture Reference Manual (CFSR = MMFSR | BFSR << 8 | UFSR << 16; HFSR; the
fault-address registers). Nothing here depends on the app. A flash address (0x08......) is the firmware; an address in RAM (0x2000....)
may be the loaded app: an external app is relocated into RAM at load time, so subtract the address at which the loader mapped the app
before resolving it against the app's own ELF (the tool prints the generic command only; it cannot know the load address).
"""
from __future__ import annotations

import argparse
import sys

MMFSR = {0: "IACCVIOL (instruction access violation)", 1: "DACCVIOL (data access violation)", 3: "MUNSTKERR (unstacking for a return)",
         4: "MSTKERR (stacking for an exception)", 5: "MLSPERR (lazy FP state preservation)", 7: "MMARVALID (MMFAR holds the faulting address)"}
BFSR = {0: "IBUSERR (instruction bus error)", 1: "PRECISERR (precise data bus error: BFAR is the address when BFARVALID)",
        2: "IMPRECISERR (imprecise data bus error: asynchronous, BFAR is NOT valid, PC is only near the cause)",
        3: "UNSTKERR (bus error while unstacking)", 4: "STKERR (bus error while stacking: usually a stack overflow)",
        5: "LSPERR (bus error during lazy FP state preservation)", 7: "BFARVALID (BFAR holds the faulting address)"}
UFSR = {0: "UNDEFINSTR (undefined instruction)", 1: "INVSTATE (invalid EPSR state, e.g. a jump to an even address)",
        2: "INVPC (invalid EXC_RETURN)", 3: "NOCP (coprocessor not available / FPU off)", 8: "UNALIGNED (unaligned access trap)",
        9: "DIVBYZERO (division by zero trap)"}
HFSR = {1: "VECTTBL (bus error on a vector fetch)", 30: "FORCED (a fault that could not be handled: see CFSR)", 31: "DEBUGEVT"}


def bits(value: int, table: dict[int, str]) -> list[str]:
    return [text for bit, text in sorted(table.items()) if value >> bit & 1]


def region(address: int) -> str:
    if address < 0x00100000:
        return "NULL page / the first 1 MB (a null-pointer dereference lives here)"
    if 0x08000000 <= address < 0x08100000:
        return "flash (the firmware)"
    if 0x20000000 <= address < 0x20030000:
        return "SRAM1/2a (heap, stacks, loaded apps)"
    if 0x20030000 <= address < 0x20040000:
        return "SRAM2 (the radio coprocessor shares it)"
    if 0x40000000 <= address < 0x60000000:
        return "peripherals (a bus fault here points at a peripheral register or a clock that is off)"
    if 0xE0000000 <= address:
        return "system / private peripheral bus"
    return "unmapped or reserved"


def decode(cfsr: int, hfsr: int, bfar: int | None, pc: int | None, lr: int | None, elf: str | None) -> list[str]:
    out: list[str] = []
    mm, bf, uf = cfsr & 0xFF, (cfsr >> 8) & 0xFF, (cfsr >> 16) & 0xFFFF
    out.append("CFSR = 0x%08X  (MMFSR 0x%02X, BFSR 0x%02X, UFSR 0x%04X)" % (cfsr, mm, bf, uf))
    for part, table, name in ((mm, MMFSR, "MemManage"), (bf << 8, {b + 8: t for b, t in BFSR.items()}, "BusFault"), (uf << 16, {b + 16: t for b, t in UFSR.items()}, "UsageFault")):
        for text in bits(cfsr, table):
            out.append("  %s: %s" % (name, text))
    out.append("HFSR = 0x%08X" % hfsr)
    for text in bits(hfsr, HFSR):
        out.append("  HardFault: " + text)
    if bf & 0x80 and bfar is not None:
        out.append("BFAR = 0x%08X: %s" % (bfar, region(bfar)))
    elif bfar is not None:
        out.append("BFAR = 0x%08X is NOT valid (BFARVALID is clear): do not use it" % bfar)
    if bf & 0x04:
        out.append("Note: an imprecise bus error is reported after the instruction that caused it; the PC is only near the cause. Make the write buffer synchronous (ACTLR.DISDEFWBUF) or place DSB barriers to pin it down.")
    if bf & 0x10:
        out.append("Note: STKERR means that the stack pointer pointed into an invalid area while the exception was entered: a stack overflow or a corrupted SP; compare the STACK watermark lines of the log.")
    for name, value in (("PC", pc), ("LR", lr)):
        if value is not None:
            line = "%s = 0x%08X: %s" % (name, value, region(value))
            if elf:
                line += "\n    arm-none-eabi-addr2line -f -C -e %s 0x%X" % (elf, value & ~1)
            out.append(line)
    return out


def parse(text: str) -> int:
    return int(text, 0)


def self_test() -> int:
    failures = 0

    def check(ok: bool, what: str) -> None:
        nonlocal failures
        print(("PASS: " if ok else "FAIL: ") + what)
        failures += 0 if ok else 1

    lines = decode(0x00008200, 0x40000000, 0x40021000, 0x0800ABCD, 0x0800AB01, "app.elf")
    text = "\n".join(lines)
    check("PRECISERR" in text and "BFARVALID" in text and "FORCED" in text, "0x8200 / 0x40000000: a precise bus fault with a valid address, forced")
    check("peripherals" in text and "0x40021000" in text, "BFAR in the peripheral space is named as such")
    check("addr2line -f -C -e app.elf 0x800ABCC" in text and "addr2line -f -C -e app.elf 0x800AB00" in text, "the Thumb bit is cleared in the addr2line commands")
    text = "\n".join(decode(0x00000400, 0x40000000, 0x1234, None, None, None))
    check("IMPRECISERR" in text and "NOT valid" in text and "do not use it" in text, "0x400: imprecise, BFAR refused")
    text = "\n".join(decode(0x00001000, 0x40000000, None, None, None, None))
    check("STKERR" in text and "stack overflow" in text, "0x1000: STKERR points at the stack")
    text = "\n".join(decode(0x02000000, 0x40000000, None, None, None, None))
    check("DIVBYZERO" in text, "UFSR bit 9 (CFSR bit 25) is a division by zero")
    text = "\n".join(decode(0x00008200, 0x40000000, 0x00000010, None, None, None))
    check("NULL page" in text, "BFAR near zero is a null-pointer dereference")
    check(decode(0, 0, None, None, None, None)[0].startswith("CFSR = 0x00000000"), "an all-zero CFSR decodes without a bit")
    print("PASS: decode_fault.py self-test" if failures == 0 else "FAIL: %d self-test check(s) failed" % failures)
    return 1 if failures else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--cfsr", type=parse)
    ap.add_argument("--hfsr", type=parse, default=0)
    ap.add_argument("--bfar", type=parse)
    ap.add_argument("--pc", type=parse)
    ap.add_argument("--lr", type=parse)
    ap.add_argument("--elf")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if args.cfsr is None:
        ap.error("--cfsr is required (or --self-test)")
    print("\n".join(decode(args.cfsr, args.hfsr, args.bfar, args.pc, args.lr, args.elf)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
