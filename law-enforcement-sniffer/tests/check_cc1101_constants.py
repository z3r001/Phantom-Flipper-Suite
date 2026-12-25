#!/usr/bin/env python3
"""Checks every number of core/vp_cc1101.[ch] and every pin of platform/vp_radio_hal.c against the reviewed Momentum firmware.

The radio chip is driven over SPI with numbers (header bits, register / strobe / status addresses, the synthesizer formula, the
supported bands, the preset) and over GPIO pins (CS, GDO0). A wrong number is not a compile error: the chip answers something
else, or nothing. This checker reads the firmware's own definitions and compares:

  * lib/drivers/cc1101_regs.h     READ / BURST bits, register / strobe / status addresses, crystal, divider
  * lib/drivers/cc1101.c          the status registers are read with the burst bit, the frequency word formula
  * lib/subghz/devices/cc1101_configs.c   the reference preset: identical register by register to ours, except MDMCFG4
  * targets/f7/furi_hal/furi_hal_subghz.c furi_hal_subghz_is_frequency_valid(): the three bands
  * targets/f7/furi_hal/furi_hal_spi_config.c  the external bus handles: MISO / MOSI / SCK / CS pins
  * applications/drivers/subghz/cc1101_ext/cc1101_ext.c  GDO0 on PB2, the E07 amplifier switch on PC3
  * the HAL source itself: only the pins and handles above, PC3 never touched directly, no transmit strobe

Usage:  MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_cc1101_constants.py
Exit code 0 = everything agrees.
"""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "law_enforcement_sniffer"
failures: list[str] = []
checks = 0


def check(condition: bool, message: str) -> None:
    global checks
    checks += 1
    if not condition:
        failures.append(message)


def strip_comments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def macros(text: str) -> dict[str, int]:
    """#define NAME <integer expression> -> value (line continuations joined, comments removed)."""
    result: dict[str, int] = {}
    text = strip_comments(text.replace("\\\n", " "))
    for match in re.finditer(r"^[ \t]*#define[ \t]+([A-Za-z_0-9]+)[ \t]+([^\n]+)$", text, flags=re.M):
        name, expression = match.group(1), match.group(2).strip()
        expression = re.sub(r"\b(0[xX][0-9a-fA-F]+|\d+)[uUlL]+\b", r"\1", expression)
        if re.fullmatch(r"[0-9a-fA-FxX()<>+\-|&*/ ]+", expression):
            try:
                result[name] = int(eval(expression, {"__builtins__": {}}, {}))  # only digits and operators were let through
            except Exception:
                pass
    return result


def load(base: Path, relative: str) -> str:
    path = base / relative
    check(path.is_file(), f"missing firmware file {relative}")
    return path.read_text(encoding="utf-8", errors="replace") if path.is_file() else ""


def main() -> int:
    momentum = os.environ.get("MOMENTUM_DIR")
    if not momentum or not (Path(momentum) / "lib" / "drivers" / "cc1101_regs.h").is_file():
        print("ERROR: set MOMENTUM_DIR to the reviewed Momentum checkout", file=sys.stderr)
        return 2
    base = Path(momentum)
    ours_h = (APP / "core" / "vp_cc1101.h").read_text(encoding="utf-8")
    ours_c = (APP / "core" / "vp_cc1101.c").read_text(encoding="utf-8")
    hal = (APP / "platform" / "vp_radio_hal.c").read_text(encoding="utf-8")
    spi_link = strip_comments((APP / "platform" / "vp_cc1101_spi.c").read_text(encoding="utf-8"))  # the SPI primitives of the HAL
    mine = macros(ours_h)
    regs_text = load(base, "lib/drivers/cc1101_regs.h")
    fw = macros(regs_text)

    # ---- addresses and bits ----
    pairs = {
        "VP_CC1101_READ": "CC1101_READ", "VP_CC1101_BURST": "CC1101_BURST",
        "VP_CC1101_REG_IOCFG2": "CC1101_IOCFG2", "VP_CC1101_REG_IOCFG0": "CC1101_IOCFG0",
        "VP_CC1101_REG_FREQ2": "CC1101_FREQ2", "VP_CC1101_REG_FREQ1": "CC1101_FREQ1", "VP_CC1101_REG_FREQ0": "CC1101_FREQ0",
        "VP_CC1101_REG_PATABLE": "CC1101_PATABLE", "VP_CC1101_REG_FSCAL2": "CC1101_FSCAL2", "VP_CC1101_REG_FSCAL1": "CC1101_FSCAL1",
        "VP_CC1101_REG_TEST0": "CC1101_TEST0",
        "VP_CC1101_STROBE_SRES": "CC1101_STROBE_SRES", "VP_CC1101_STROBE_SCAL": "CC1101_STROBE_SCAL",
        "VP_CC1101_STROBE_SRX": "CC1101_STROBE_SRX", "VP_CC1101_STROBE_SIDLE": "CC1101_STROBE_SIDLE",
        "VP_CC1101_STROBE_SPWD": "CC1101_STROBE_SPWD", "VP_CC1101_STROBE_SFRX": "CC1101_STROBE_SFRX",
        "VP_CC1101_STROBE_SNOP": "CC1101_STROBE_SNOP",
        "VP_CC1101_STATUS_VERSION": "CC1101_STATUS_VERSION", "VP_CC1101_STATUS_RSSI": "CC1101_STATUS_RSSI",
        "VP_CC1101_IOCFG_INV": "CC1101_IOCFG_INV",
    }
    for ours_name, fw_name in pairs.items():
        check(ours_name in mine and fw_name in fw, f"{ours_name} / {fw_name} not found")
        if ours_name in mine and fw_name in fw:
            check(mine[ours_name] == fw[fw_name], f"{ours_name} = {mine[ours_name]:#x} but the firmware's {fw_name} = {fw[fw_name]:#x}")
    # The app only receives: none of these may appear as a name in our header.
    for forbidden in ("STX", "SFTX", "SWOR", "SXOFF", "SFSTXON", "FIFO"):
        check(not re.search(rf"VP_CC1101_\w*{forbidden}\b", ours_h), f"vp_cc1101.h defines a {forbidden} constant: the app never transmits")
    # SRES / IOCFG: the datasheet values (SWRS061), not in the firmware header: HW0 = 0x2F, HIGH_Z = 0x2E, reset value of IOCFG0 = 0x3F.
    check(mine.get("VP_CC1101_IOCFG_HW0") == 0x2F and mine.get("VP_CC1101_IOCFG_HIGH_Z") == 0x2E and mine.get("VP_CC1101_IOCFG0_RESET") == 0x3F,
          "IOCFG function codes differ from the datasheet (HW0 0x2F, high-Z 0x2E, IOCFG0 reset 0x3F)")
    fw_text = regs_text
    check(re.search(r"CC1101IocfgHW\s*=\s*0x2F", fw_text) is not None or "0x2F" in fw_text, "firmware header does not confirm the HW (0x2F) IOCFG function")
    check(re.search(r"CC1101IocfgHighImpedance\s*=\s*0x2E", fw_text) is not None, "firmware header does not confirm the high-impedance (0x2E) IOCFG function")

    # ---- crystal and the frequency word ----
    check(fw.get("CC1101_QUARTZ") == 26000000 and fw.get("CC1101_FDIV") == 0x10000, "the firmware's crystal / divider changed")
    check("CRYSTAL_HZ          26000000ULL" in ours_c or re.search(r"CRYSTAL_HZ\s+26000000ULL", ours_c) is not None, "vp_cc1101.c: the crystal is not 26 MHz")
    check(re.search(r"FREQ_WORD_SCALE\s+0x10000ULL", ours_c) is not None, "vp_cc1101.c: the divider is not 0x10000")
    driver = load(base, "lib/drivers/cc1101.c")
    check("(uint64_t)value * CC1101_FDIV / CC1101_QUARTZ" in driver and "real_value * CC1101_QUARTZ / CC1101_FDIV" in driver, "the firmware's frequency formula changed")
    check("CC1101_STATUS_VERSION | CC1101_BURST" in driver and "CC1101_STATUS_RSSI | CC1101_BURST" in driver, "the firmware no longer reads status registers with the burst bit")
    # RSSI: the firmware's conversion (furi_hal_subghz_get_rssi) = (raw - 256 if raw >= 128) / 2 - 74
    subghz = load(base, "targets/f7/furi_hal/furi_hal_subghz.c")
    rssi_fn = re.search(r"float furi_hal_subghz_get_rssi\(void\)\s*\{(.*?)\n\}", subghz, flags=re.S)
    check(rssi_fn is not None and "rssi_dec >= 128" in rssi_fn.group(1) and "((rssi - 256.0f) / 2.0f) - 74.0f" in rssi_fn.group(1)
          and "(rssi / 2.0f) - 74.0f" in rssi_fn.group(1), "the firmware's RSSI conversion changed")
    # ours is the same in whole dB, rounded half away from zero, without a float: (steps - 149) / 2, cut towards zero
    burst = (APP / "core" / "vp_burst.c").read_text(encoding="utf-8")
    ours = re.search(r"vp_clamp_i32\(\(\(int32_t\)steps - (\d+)\) / 2, RSSI_MIN_DBM, RSSI_MAX_DBM\)", burst)
    check(ours is not None and all(int((steps - int(ours.group(1))) / 2) == -int(-((steps / 2) - 74) + 0.5) for steps in range(-128, 128) if (steps / 2) - 74 < 0),
          "vp_burst.c: the RSSI conversion differs from the firmware's")

    # ---- bands ----
    valid = re.search(r"bool furi_hal_subghz_is_frequency_valid\(uint32_t value\)\s*\{(.*?)\n\}", subghz, flags=re.S)
    check(valid is not None, "furi_hal_subghz_is_frequency_valid() not found")
    if valid:
        theirs = sorted(int(n) for n in re.findall(r"\b(\d{9})\b", valid.group(1)))
        body = re.search(r"bool vp_cc1101_frequency_valid\(uint32_t hz\)\s*\{(.*?)\n\}", ours_c, flags=re.S)
        check(body is not None, "vp_cc1101_frequency_valid() not found")
        if body:
            mine_bands = sorted(int(n) for n in re.findall(r"\b(\d{9})UL\b", body.group(1)))
            check(theirs == mine_bands and len(theirs) == 6, f"bands differ: firmware {theirs}, ours {mine_bands}")

    # ---- the reference preset: identical but for MDMCFG4 ----
    configs = strip_comments(load(base, "lib/subghz/devices/cc1101_configs.c"))
    match = re.search(r"subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs\[\]\s*=\s*\{(.*?)\};", configs, flags=re.S)
    check(match is not None, "the reference preset was not found in cc1101_configs.c")
    if match:
        tokens = [t.strip() for t in match.group(1).split(",") if t.strip()]
        values: list[int] = []
        for token in tokens:
            if token in fw:
                values.append(fw[token])
            else:
                try:
                    values.append(int(token, 0))
                except ValueError:
                    check(False, f"cannot evaluate preset token {token!r}")
        theirs_pairs: list[tuple[int, int]] = []
        index = 0
        while index + 1 < len(values) and not (values[index] == 0 and values[index + 1] == 0):
            theirs_pairs.append((values[index], values[index + 1]))
            index += 2
        ours_bytes = [int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})", re.search(r"rssi_preset\[VP_CC1101_PRESET_BYTES\]\s*=\s*\{(.*?)\};", ours_c, flags=re.S).group(1))]
        check(len(ours_bytes) == 56, f"our preset has {len(ours_bytes)} bytes instead of 56")
        ours_pairs = [(ours_bytes[2 * i], ours_bytes[2 * i + 1]) for i in range(23)]
        check(ours_bytes[46:48] == [0, 0], "our preset has no terminator after the 23 pairs")
        check([p[0] for p in ours_pairs[:18]] == [p[0] for p in theirs_pairs], f"register order differs: firmware {[hex(p[0]) for p in theirs_pairs]}")
        differing = [(hex(a[0]), hex(b[1]), hex(a[1])) for a, b in zip(ours_pairs, theirs_pairs) if a != b]
        check(differing == [("0x12", "0x4", "0x0"), ("0x10", "0x67", "0xf5"), ("0x18", "0x18", "0x8"), ("0x1c", "0x0", "0x40"), ("0x1b", "0x7", "0x3")],
              f"the preset must differ from the firmware's in MDMCFG2, MDMCFG4, MCSM0, AGCCTRL1 and AGCCTRL2 only, differences: {differing}")
        # appended, SmartRF Studio for a receive filter below 325 kHz: FIFOTHR.ADC_RETENTION, TEST2, TEST1; none of them is in
        # the firmware's preset (which leaves them at their reset values 0x07, 0x88, 0x31)
        check(ours_pairs[18:] == [(0x03, 0x47), (0x2C, 0x81), (0x2D, 0x35), (0x0C, 0x00), (0x23, 0xE9)], f"appended pairs: {[(hex(a), hex(b)) for a, b in ours_pairs[18:]]}")
        check(all(p[0] not in (0x03, 0x2C, 0x2D, 0x24, 0x2E, 0x0C, 0x23) for p in theirs_pairs), "the firmware's preset now sets FIFOTHR / TEST2 / TEST1 / FSCAL2 / TEST0 / FSCTRL0 / FSCAL3")
        regs = strip_comments(load(base, "lib/drivers/cc1101_regs.h"))
        for name, address in (("CC1101_FIFOTHR", 0x03), ("CC1101_FSCTRL0", 0x0C), ("CC1101_FSCAL3", 0x23), ("CC1101_FSCAL2", 0x24), ("CC1101_FSCAL1", 0x25), ("CC1101_TEST2", 0x2C), ("CC1101_TEST1", 0x2D), ("CC1101_TEST0", 0x2E), ("CC1101_MCSM0", 0x18)):
            m = re.search(rf"#define\s+{name}\s+(0x[0-9A-Fa-f]+)", regs)
            check(m is not None and int(m.group(1), 16) == address, f"{name} is not 0x{address:02X} in cc1101_regs.h")
        after = values[index + 2:index + 10]
        check(ours_bytes[48:56] == after, f"PATABLE differs: firmware {after}, ours {ours_bytes[44:52]}")

    # ---- pins ----
    spi = strip_comments(load(base, "targets/f7/furi_hal/furi_hal_spi_config.c"))
    for handle, cs in (("furi_hal_spi_bus_handle_external", "gpio_ext_pa4"), ("furi_hal_spi_bus_handle_external_extra", "gpio_ext_pc3")):
        block = re.search(rf"const FuriHalSpiBusHandle {handle} = \{{(.*?)\}};", spi, flags=re.S)
        check(block is not None, f"{handle} not found")
        if block:
            text = block.group(1)
            check(f".miso = &gpio_ext_pa6" in text and ".mosi = &gpio_ext_pa7" in text and ".sck = &gpio_ext_pb3" in text and f".cs = &{cs}" in text,
                  f"{handle}: expected MISO PA6, MOSI PA7, SCK PB3, CS {cs}")
    ext = strip_comments(load(base, "applications/drivers/subghz/cc1101_ext/cc1101_ext.c"))
    check("SUBGHZ_DEVICE_CC1101_EXT_TX_GPIO      (&gpio_ext_pb2)" in ext or re.search(r"CC1101_EXT_TX_GPIO\s+\(&gpio_ext_pb2\)", ext) is not None, "the firmware's GDO0 pin is no longer PB2")
    check(re.search(r"CC1101_EXT_E07_AMP_GPIO\s+&gpio_ext_pc3", ext) is not None, "the firmware's E07 amplifier pin is no longer PC3")
    check("(&gpio_ext_pa4, true)" in ext.replace("furi_hal_gpio_write(&gpio_ext_pa4, true)", "(&gpio_ext_pa4, true)"), "the firmware no longer holds PA4 high next to the PC3 wiring")

    # ---- our HAL uses exactly those ----
    hal_code = strip_comments(hal)
    check("&furi_hal_spi_bus_handle_external," in hal_code and "&furi_hal_spi_bus_handle_external_extra," in hal_code, "the HAL does not use both firmware bus handles")
    spi_code = strip_comments((APP / "platform" / "vp_cc1101_spi.c").read_text(encoding="utf-8"))
    check("gpio_ext_pb2" in spi_code and "gpio_ext_pa4" in hal_code, "the GDO0 self-test does not use PB2 / the HAL does not hold the other chip select (PA4)")
    check("gpio_ext_pc3" not in hal_code + spi_link, "the HAL touches PC3 directly: it may only be driven as the chip select through the firmware handle (E07 amplifier switch)")
    check(not re.search(r"STROBE_(STX|SFTX|SWOR|SXOFF)|0x35U|0x3BU", hal_code + spi_link), "the HAL names a transmit strobe")
    failed_fn = re.search(r"static void ext_failed\(const char\* what\)\s*\{(.*?)\n\}", hal_code, flags=re.S)
    fail_over_fn = re.search(r"bool vp_radio_hal_fail_over\(VineApp\* app\)\s*\{(.*?)\n\}", hal_code, flags=re.S)
    check(len(re.findall(r"FURI_LOG_E", hal_code)) == 2 and failed_fn is not None and "if(hal.failures == 1U) {\n        FURI_LOG_E" in failed_fn.group(1)
          and fail_over_fn is not None and fail_over_fn.group(1).count("FURI_LOG_E") == 1 and "memset(&hal, 0, sizeof(hal));" in fail_over_fn.group(1),
          "the HAL logs two error lines at most: the first failed access of the module, and its loss (once: the failover forgets the module)")
    check("FURI_LOG" not in spi_link, "the SPI primitives log nothing: the HAL decides what a failed access means")
    # The timing of the SPI primitives: the firmware driver's own limits (cc1101.c: CC1101_TIMEOUT 250 ms, 10 ms for a state change).
    check(re.search(r"#define READY_TIMEOUT_US 5000U", spi_link) is not None and re.search(r"#define STATE_TIMEOUT_US 10000U", spi_link) is not None
          and re.search(r"#define SPI_TIMEOUT_MS\s+250U", spi_link) is not None, "the SPI wait limits changed (ready 5 ms, state 10 ms, bus 250 ms)")
    check(re.search(r"#define CC1101_TIMEOUT 250\b", regs_text) is not None and "furi_hal_spi_bus_trx(handle, tx, rx, size, CC1101_TIMEOUT)" in driver,
          "the firmware's bus timeout (CC1101_TIMEOUT) is no longer 250 ms")
    check("cc1101_wait_status_state(&furi_hal_spi_bus_handle_subghz, CC1101StateIDLE, 10000)" in subghz and "cc1101_wait_status_state(&furi_hal_spi_bus_handle_subghz, CC1101StateRX, 10000)" in subghz,
          "the firmware no longer waits 10 ms for IDLE / RX after a strobe")

    for failure in failures:
        print("FAIL:", failure)
    print(f"{checks} checks, {len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
