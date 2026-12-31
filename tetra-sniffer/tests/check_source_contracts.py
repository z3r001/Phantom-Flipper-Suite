#!/usr/bin/env python3
"""Text-level guard rails for the sources of tetra_sniffer/, application.fam and the pictures.

These checks only look at the source text. They catch the regressions that were actually
made in the past (calls the FAP API does not export, an app that is not started with the
manifest version, a worker freed before it was joined...) and encode the design rules of the
start-up, the sound and the diagnostics. They do NOT prove that the code is correct: the logic test, the simulation and a
real `./fbt fap_tetra_sniffer` build are separate steps. The module structure itself (layers,
prefixes, exports) is checked by tests/check_architecture.py.
"""
from __future__ import annotations

import ast
import importlib.util
import os
import re
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "tetra_sniffer"
FILES = {str(p.relative_to(APP)): p.read_text(encoding="utf-8") for p in sorted(APP.rglob("*")) if p.suffix in (".c", ".h")}
ALL = "\n".join(FILES.values())
MANIFEST = (APP / "application.fam").read_text(encoding="utf-8")


def require(condition: bool, message: str) -> None:
    if not condition:
        print(f"FAIL: {message}", file=sys.stderr)
        if os.environ.get("CONTRACTS_CONTINUE"):  # a debugging aid: list every broken contract instead of stopping at the first
            return
        raise SystemExit(1)
    print(f"PASS: {message}")


def function_body(name: str, signature: str) -> str:
    """Text of the function whose definition starts with `signature` in file `name`."""
    source = FILES[name]
    left = source.index(signature)
    brace = source.index("{", left)
    depth = 0
    for i in range(brace, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                return source[left : i + 1]
    raise AssertionError(f"unterminated function: {signature}")


def define(name: str) -> int:
    match = re.search(rf"#define\s+{name}\s+\(?(-?\d+)U?L?\)?", FILES["core/vp_config.h"])
    require(match is not None, f"{name} is defined in core/vp_config.h")
    return int(match.group(1))


def png_info(path: Path) -> tuple[int, int, int, int]:
    data = path.read_bytes()
    require(data[:8] == b"\x89PNG\r\n\x1a\n", f"{path.relative_to(APP)} is a PNG")
    return struct.unpack(">IIBB", data[16:26])


def main() -> int:
    # ---- project folder: compile inputs only ------------------------------------------
    allowed = {".c", ".h", ".fam", ".png"}
    stray = [str(p.relative_to(APP)) for p in APP.rglob("*") if p.is_file() and p.suffix not in allowed
             and not (p.suffix == ".lng" and p.parent == APP / "assets" / "lang")
             and p not in (APP / "assets" / "report" / "note.txt", APP / "assets" / "sounds" / "custom_melody.csv")]
    require(not stray, f"tetra_sniffer/ holds compile inputs only (.c .h .fam .png; 2.0: assets/lang/*.lng; 2.3: the two text assets){': ' + ', '.join(stray) if stray else ''}")
    require('sources=["*.c", "!assets"]' in (APP / "application.fam").read_text(encoding="utf-8"),
            "2.3: the sources are C files outside assets/ (the default mask *.c* would compile assets/sounds/custom_melody.csv)")
    # the twelve language packs: one per language that is not built in, each a valid pack (core/vp_lang_pack.h) that gives
    # every key it knows once, in printable ASCII, within LANG_PACK_VALUE_MAX, and the same keys in every pack
    pack_keys = re.findall(r'\[VpStr\w+\] = "(\w+)"', FILES["core/vp_lang_pack.c"])
    packs = sorted(p.stem for p in (APP / "assets" / "lang").glob("*.lng"))
    require(packs == ["da", "de", "es", "fi", "fr", "hu", "it", "nl", "no", "pl", "pt", "sv"], f"2.0: a pack for each of the twelve languages that are not built in ({packs})")
    key_sets = []
    for name in packs:
        raw = (APP / "assets" / "lang" / f"{name}.lng").read_bytes()
        lines = raw.decode("ascii").split("\n")
        seen = []
        ok = lines[0] == "VPT1" and len(raw) <= 8192
        for line in lines[1:]:
            if not line or line.startswith("#"):
                continue
            key, _, text = line.partition("=")
            ok = ok and key in pack_keys and key not in seen and 1 <= len(text) <= 120 and text == text.strip() and all(32 <= ord(c) <= 126 for c in text)
            seen.append(key)
        key_sets.append(sorted(seen))
        require(ok, f"2.0: assets/lang/{name}.lng is a valid pack (VPT1, known keys once, printable ASCII texts of 1 .. 120 characters)")
    require(len(set(map(tuple, key_sets))) == 1 and len(key_sets[0]) >= 50, "2.0: every pack gives the same keys")
    require(set(FILES) >= {"tetra_sniffer.c"} and len(list(APP.glob("*.c"))) == 1,
            "the folder root has exactly one source file, the entry point tetra_sniffer.c")

    # ---- manifest -------------------------------------------------------------------
    version = re.search(r'#define APP_VERSION "([^"]+)"', FILES["core/vp_config.h"])
    require(version is not None, "APP_VERSION is defined in core/vp_config.h")
    require(f'fap_version="{version.group(1)}"' in MANIFEST, "manifest version matches APP_VERSION")
    call = next(
        node.value
        for node in ast.parse(MANIFEST).body
        if isinstance(node, ast.Expr) and isinstance(node.value, ast.Call)
    )
    args = {k.arg: k.value for k in call.keywords if k.arg}
    require(ast.literal_eval(args["appid"]) == "tetra_sniffer", "appid is tetra_sniffer")
    require(ast.literal_eval(args["entry_point"]) == "tetra_sniffer_app", "entry point is tetra_sniffer_app")
    require("int32_t tetra_sniffer_app(void* p)" in FILES["tetra_sniffer.c"], "the entry point is defined in tetra_sniffer.c")
    require(ast.literal_eval(args["targets"]) == ["f7"], "FAP is limited to the F7 (Flipper Zero) target")
    # the manifest name is TETRA Sniffer, the name the launcher shows. fbt packs it as ASCII into 32 bytes with the NUL (scripts/fbt/elfmanifest.py, "32s";
    # tests/check_firmware_facts.py reads that rule in the firmware): 31 ASCII characters at most
    app_name = ast.literal_eval(args["name"])
    require(app_name == "TETRA Sniffer" and app_name.isascii() and len(app_name) <= 31,
            f"the app's name is the official UI name, ASCII and fits the manifest's 31 characters ({app_name!r}, {len(app_name)})")
    # the name is TETRA Sniffer (no PRO); the Romanian session log and screens keep the name of 1.x, with its t-comma
    config_h = FILES["core/vp_config.h"]
    require('#define APP_NAME          "TETRA Sniffer"' in config_h and '#define APP_NAME_ASCII    "TETRA Sniffer"' in config_h
            and '#define APP_NAME_RO       "Vine Poli\\u021Bia PRO"' in config_h and "APP_SHORT_NAME" not in config_h,
            "APP_NAME / APP_NAME_ASCII are TETRA Sniffer, APP_NAME_RO the Romanian name of 1.x (t-comma), the one the Romanian session log prints")
    # the About texts are 7-bit ASCII source (universal character names for the Romanian letters): no editor, viewer or archive
    # tool that misreads UTF-8 can damage them again
    for name in ("core/vp_about.h", "core/vp_about.c"):
        raw = (APP / name).read_bytes()
        require(all(b < 0x80 for b in raw), f"{name} is 7-bit ASCII (the Romanian letters are written as \\u escapes)")
    require("\\u0103" in FILES["core/vp_about.h"] and "\\u021B" in FILES["core/vp_about.h"], "the About page keeps its Romanian letters, as universal character names")
    # the build stamp of the version is computed by the manifest (YYYYMMDDHHMM, VP_BUILD_STAMP from the environment wins) and
    # reaches the code as one define; the code shows the release with it (APP_VERSION_FULL), never the release alone
    require(isinstance(args.get("cdefines"), ast.List) and ast.unparse(args["cdefines"]) == "[('VP_BUILD_STAMP', _vp_stamp)]"
            and '_vp_os.environ.get("VP_BUILD_STAMP") or _vp_time.strftime("%Y%m%d%H%M")' in MANIFEST and 'fullmatch(r"20[0-9]{10}", _vp_stamp)' in MANIFEST,
            "the manifest stamps the build: YYYYMMDDHHMM of the build, or VP_BUILD_STAMP, checked, passed as the define VP_BUILD_STAMP")
    require('#define APP_VERSION_FULL  APP_VERSION "." APP_BUILD_STAMP' in FILES["core/vp_config.h"] and "#ifndef VP_BUILD_STAMP" in FILES["core/vp_config.h"],
            "APP_VERSION_FULL is the release, a dot and the build stamp")
    shown = [n for n, t in FILES.items() if re.search(r"\bAPP_VERSION\b(?!_FULL)", re.sub(r"//[^\n]*", "", t)) and n != "core/vp_config.h"]
    require(not shown and all("APP_VERSION_FULL" in FILES[n] for n in ("ui/vp_settings_page.c", "app/vp_app.c", "platform/vp_diag.c")),
            f"the About accordion, the start log and the trace show the stamped version, nothing shows the release alone ({shown})")
    # the report names neither the app nor the firmware API (the owner's choice): its first line is the note
    require(all(w not in FILES["workers/vp_radio_log.c"] for w in ("APP_VERSION_FULL", "REPORT_FIRMWARE_API", "APP_NAME")),
            "2.2: the session log names neither the app, its version nor the firmware API")
    icon_name = ast.literal_eval(args["fap_icon"])
    width, height, depth, color_type = png_info(APP / icon_name)
    require((width, height, depth, color_type) == (10, 10, 1, 0), "icon is 10x10, 1-bit grayscale")
    require(ast.literal_eval(args["fap_icon_assets"]) == "images", "fap_icon_assets points at images/")
    # the icons drawn by tools/make_icons.py, nothing else (tests/check_icons.py compares their pixels; 2.0: no splash picture)
    spec = importlib.util.spec_from_file_location("vp_make_icons", ROOT / "tools" / "make_icons.py")
    make_icons = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(make_icons)
    assets = sorted(p.name for p in (APP / "images").iterdir())
    expected_assets = sorted(f"{name}.png" for name in make_icons.ICONS)
    require(assets == expected_assets, f"images/ holds the {len(make_icons.ICONS)} icons of tools/make_icons.py, nothing else")

    # ---- API usage ------------------------------------------------------------------
    for forbidden in (
        "furi_hal_subghz_init(",  # not exported to FAPs ('-' in api_symbols.csv)
        "furi_hal_subghz_override_region",
        "fminf(",
        "fmaxf(",
        "furi_alloc(",
        "message_delay_200",
        "furi_thread_exit(",
        "furi_hal_subghz_tx(",  # receive-only application
        "furi_hal_subghz_start_async_tx(",
        "message_delay_60",  # not in the SDK: the siren uses only the delays the firmware exports
        "message_delay_120",
        "notification_message_block(",  # the siren must not block the radio worker for 1.2 s
    ):
        require(forbidden not in ALL, f"sources do not use {forbidden}")

    # ---- threading / lifetime --------------------------------------------------------
    free_fn = function_body("app/vp_app.c", "void vp_app_free(VineApp* app)")
    order = [
        "app_running = false",
        "furi_thread_join(app->radio_thread)",
        "furi_thread_free(app->radio_thread)",
        "vp_gps_stop(app, app->gps);",  # the GPS thread (when it runs)
        "vp_sound_deinit(app);",  # the sound timer (no buzzer thread)
        "view_dispatcher_remove_view(app->view_dispatcher, ViewIdRadar)",
        "view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings)",
        "view_dispatcher_free",
        "furi_record_close(RECORD_GUI)",
        "vp_radar_free(app->radar_view)",
        "vp_settings_free(app)",
        "furi_record_close(RECORD_NOTIFICATION)",
        "furi_mutex_free(app->state_lock)",
        "\n    free(app);",  # a statement of its own (vp_settings_free(app) also contains "free(app)")
    ]
    positions = []
    for item in order:
        require(item in free_fn, f"teardown contains {item.strip()}")
        positions.append(free_fn.index(item))
    require(
        positions[0] < positions[1] < positions[2] < positions[3] < positions[4],
        "the stop request comes first, the radio worker is joined before it is freed, then the GPS and the sound stop",
    )
    require(
        positions[4] < positions[5] < positions[6] < positions[7] < positions[8],
        "the GPS and the sound stop after the radio worker, then the two views are removed, the dispatcher freed, the GUI record closed",
    )
    require(positions[8] < positions[9] < positions[10], "the views are freed after the dispatcher and the GUI record")
    require(
        positions[10] < positions[11] < positions[12] < positions[13],
        "records, locks and the app are released last, in this order",
    )
    # every view added to the dispatcher is removed, and the other way round
    alloc_text = function_body("app/vp_app.c", "VineApp* vp_app_alloc(const VpPrefs* prefs)")
    added = sorted(re.findall(r"view_dispatcher_add_view\(app->view_dispatcher, (ViewId\w+),", alloc_text))
    removed = re.findall(r"view_dispatcher_remove_view\(app->view_dispatcher, (ViewId\w+)\)", free_fn)
    require(sorted(added) == sorted(removed) and len(added) == 2, f"the two views added at the start (radar, settings) are the ones removed at the end ({added})")

    for name, signature in (
        ("ui/vp_view_radar.c", "static bool radar_input_callback"),
        ("ui/vp_view_settings.c", "static bool settings_input_callback"),
        ("ui/vp_view_settings.c", "static bool settings_run"),
    ):
        body = function_body(name, signature)
        short = signature.split()[-1]
        require("storage_" not in body, f"{short} does no storage I/O")
        require("furi_hal_subghz_" not in body, f"{short} does not touch the radio")

    all_code = re.sub(r"//[^\n]*", "", re.sub(r"/\*.*?\*/", "", ALL, flags=re.S))
    require("furi_hal_i2c_" not in all_code and "LesMotion" not in all_code and "LesBuzzer" not in all_code,
            "2.0: no I2C (the accelerometer is gone), no motion thread, no buzzer thread")
    # ---- the radio HAL: one door to either CC1101 ------------------------------------
    hal = FILES["platform/vp_radio_hal.c"]
    outside_hal = "\n".join(text for name, text in FILES.items() if name.endswith(".c") and name != "platform/vp_radio_hal.c")
    require(ALL.count("furi_hal_subghz_set_frequency_and_path(") == 1 and hal.count("furi_hal_subghz_set_frequency_and_path(") == 1,
            "exactly one place tunes the internal radio, inside the HAL")
    tune = function_body("platform/vp_radio_hal.c", "uint32_t vp_radio_hal_set_frequency(VineApp* app, uint32_t frequency)")
    require(tune.index("vp_cc1101_vco_high(frequency)") < tune.index("vco_select(spi, high)") < tune.index("furi_hal_subghz_set_frequency_and_path(")
            < tune.index("vp_cc1101_spi_calibrate(spi, 0U)") and tune.index("vco_select(spi, high)") < tune.index("vp_cc1101_spi_write_burst(spi, VP_CC1101_REG_FREQ2")
            < tune.index("vp_cc1101_spi_calibrate(spi, EXT_PLL_CAL_TRIES)") and "core < 2U; core++, high = !high" in tune and "hal.unlocked++" in tune,
            "every tune (2.0): TI's VCO core for the frequency first, then the frequency and the calibration, then FSCAL1; the other core once "
            "when it did not lock; a channel locked by neither is counted and not measured")
    vco_fn = function_body("platform/vp_radio_hal.c", "static bool vco_select(")
    require("if(hal.vco == want) return true;" in vco_fn and vco_fn.index("hal.vco = VCO_UNKNOWN;") < vco_fn.index("vp_cc1101_spi_vco(") < vco_fn.index("hal.vco = want;")
            and hal.count("hal.vco = VCO_LOW;") == 2,
            "TEST0 / FSCAL2 are written only when the VCO core changes (2.0), the cache is unknown while a write is open and back at the reset "
            "values after each bring-up (SRES, the firmware's preset load)")
    gps_tick = function_body("app/vp_app.c", "static void app_gps_tick(VineApp* app)")
    require(gps_tick.index("vp_diag_safe_mode()") < gps_tick.index("furi_mutex_acquire(app->state_lock") and "app->dev_board" in gps_tick and
            "GPS_NMEA_WAIT_MS" in gps_tick and gps_tick.index("vp_gps_stop(app, app->gps)") < gps_tick.index("if(mute) vp_state_set_gps(app, false);")
            and "app->gps_start_tick = furi_get_tick();" in gps_tick,
            "the GPS (2.0) runs only with the dev board and outside safe mode; a start that is busy or hears no $GP / $GN sentence within "
            "GPS_NMEA_WAIT_MS is stopped (everything given back) and switched off")
    require("vp_nmea_gnss_talker(&gps->reader)" in FILES["workers/vp_gps.c"], "only $GP / $GN sentences count as a GPS that talks (2.0)")
    require(outside_hal.count("vp_radio_hal_set_frequency(") == 1 and "vp_radio_hal_set_frequency(" in function_body("platform/vp_radio.c", "static bool radio_listen("),
            "exactly one caller tunes the radio: radio_listen()")
    require(
        "vp_radio_hal_is_frequency_valid" in function_body("platform/vp_radio.c", "static bool radio_listen("),
        "the tune is guarded by vp_radio_hal_is_frequency_valid()",
    )
    hal_valid = function_body("platform/vp_radio_hal.c", "bool vp_radio_hal_is_frequency_valid(")
    require("furi_hal_subghz_is_frequency_valid" in hal_valid and "vp_cc1101_frequency_valid" in hal_valid,
            "the frequency test of the HAL is the firmware's for the internal chip and the same bands for the external one")
    require("vp_cc1101_frequency_regs" in function_body("platform/vp_radio_hal.c", "uint32_t vp_radio_hal_set_frequency(") and
            "vp_cc1101_frequency_valid(hz)" in FILES["core/vp_cc1101.c"],
            "the external tune goes through the validated frequency word")
    def code(text: str) -> str:
        return re.sub(r"//[^\n]*", "", re.sub(r"/\*.*?\*/", "", text, flags=re.S))

    direct = sorted(name for name, text in FILES.items() if "furi_hal_subghz_" in code(text) and name != "platform/vp_radio_hal.c")
    require(direct == [], f"no file but the radio HAL calls the internal radio (found: {direct})")
    spi_users = sorted(name for name, text in FILES.items() if re.search(r"\bfuri_hal_spi_(acquire|release|bus_trx)\(", code(text)))
    require(spi_users == ["platform/vp_cc1101_spi.c"], f"the external SPI bus is used by the CC1101 SPI primitives only ({spi_users})")
    spi_callers = sorted(name for name, text in FILES.items() if name.endswith(".c") and name != "platform/vp_cc1101_spi.c" and re.search(r"\bvp_cc1101_spi_\w+\(", code(text)))
    require(spi_callers == ["platform/vp_radio_hal.c"], f"the SPI primitives are called by the radio HAL only ({spi_callers})")
    spi_code = code(FILES["platform/vp_cc1101_spi.c"])
    spi_open_fn = function_body("platform/vp_cc1101_spi.c", "static bool spi_open(")
    require(spi_code.count("furi_hal_spi_acquire(") == 1 and "furi_hal_spi_acquire(" in spi_open_fn and spi_open_fn.count("furi_hal_spi_release(") == 1
            and spi_code.count("furi_hal_spi_release(") == 2 and "furi_hal_spi_release(" in function_body("platform/vp_cc1101_spi.c", "static void spi_close("),
            "the bus is acquired in spi_open() only, given back there when the chip is not ready and in spi_close() otherwise")
    for signature in ("static bool spi_frame(", "bool vp_cc1101_spi_goto("):
        body = code(function_body("platform/vp_cc1101_spi.c", signature))
        require(body.count("spi_open(") == 1 and body.count("spi_close(") == 1 and body.index("spi_open(") < body.index("spi_close("),
                f"{signature.split()[-1].rstrip('(')}() closes the one chip access it opens")
    hal_callers = sorted(name for name, text in FILES.items() if name.endswith(".c") and re.search(r"\bvp_radio_hal_\w+\(", text) and name != "platform/vp_radio_hal.c")
    require(hal_callers == ["platform/vp_radio.c", "workers/vp_radio_worker.c"], f"the radio HAL is called from vp_radio.c and the radio worker only ({hal_callers})")
    require(outside_hal.count("vp_radio_hal_init(") == 1 and outside_hal.count("vp_radio_hal_deinit(") == 1, "the HAL is initialized once and released once")
    worker_body = function_body("workers/vp_radio_worker.c", "int32_t vp_radio_worker(")
    init_at, loop_at, deinit_at = worker_body.find("worker_start_radio(app)"), worker_body.find("while("), worker_body.rfind("vp_radio_hal_deinit(")
    require(0 <= init_at < loop_at < deinit_at, "the radio is chosen once, at the start of the radio worker, before the first measurement, and released after the loop")
    start_fn = function_body("workers/vp_radio_worker.c", "static void worker_start_radio(VineApp* app)")
    require(start_fn.count("vp_radio_hal_init(") == 1 and "VP_ENABLE_EXTERNAL_CC1101_PROBE != 0" in start_fn and "!vp_diag_quarantined(VpOpRadioProbe)" in start_fn,
            "the radio is decided in one place, and the external probe is skipped by the build switch and by safe mode")
    require(start_fn.index("vp_diag_enter(VpOpRadioProbe)") < start_fn.index("vp_radio_hal_init(") < start_fn.index("vp_diag_leave(VpOpRadioProbe)"),
            "the probe of the external CC1101 is a recorded operation: entered before the HAL init, left after it")
    require("vp_calibration_run" not in worker_body[:init_at], "nothing measures before the radio is chosen")
    spi_link = FILES["platform/vp_cc1101_spi.c"]
    require("furi_hal_gpio_add_int_callback(" not in hal and spi_link.count("furi_hal_gpio_add_int_callback(") == 1 and spi_link.count("furi_hal_gpio_remove_int_callback(") == 1 and
            "furi_hal_gpio_add_int_callback(" in function_body("platform/vp_cc1101_spi.c", "bool vp_cc1101_spi_gdo0_selftest(") and
            "furi_hal_gpio_remove_int_callback(" in function_body("platform/vp_cc1101_spi.c", "bool vp_cc1101_spi_gdo0_selftest("),
            "the GDO0 interrupt is bound and removed inside the self-test, never left bound")
    require("gpio_ext_pc3" not in re.sub(r"//[^\n]*", "", hal), "PC3 is never named by the HAL: it is the chip select through the firmware's bus handle only")
    require(not any(re.search(r"furi_hal_gpio_(init|init_simple|write)\(&gpio_ext_pc3", text) for text in FILES.values()), "no code drives PC3 (the E07 amplifier switch) directly")
    # the 5 V of the header, GDO2 in receive, the failover to the internal chip
    hal_fn = lambda signature: code(function_body("platform/vp_radio_hal.c", signature))
    power_on, power_off = hal_fn("static void ext_power_on(VineApp* app)"), hal_fn("static void ext_power_off(VineApp* app)")
    rail_on = code(function_body("platform/vp_power.c", "bool vp_power_5v_acquire(VpPower5v* power)"))
    rail_off = code(function_body("platform/vp_power.c", "void vp_power_5v_release(VpPower5v* power)"))
    require("const bool switched = vp_power_5v_acquire(&app->power5v);" in power_on and "if(switched) furi_delay_ms(EXT_POWER_SETTLE_MS);" in power_on
            and power_off.index("if(!hal.power_held) return;") < power_off.index("hal.power_held = false;") < power_off.index("vp_power_5v_release(&app->power5v);")
            and rail_on.index("if(power->users == 0U) {") < rail_on.index("power->ours = vp_power_switch_is_ours(power_is_otg_enabled(service), furi_hal_power_is_otg_enabled());")
            < rail_on.index("if(power->ours) power_enable_otg(service, true);") < rail_on.index("power->users++;")
            and rail_off.index("if(power->users > 0U) power->users--;") < rail_off.index("if((power->users == 0U) && power->ours) {") < rail_off.index("power_enable_otg(service, false);")
            and rail_on.index("furi_mutex_acquire(power->lock, FuriWaitForever);") < rail_on.index("furi_mutex_release(power->lock);")
            and rail_off.index("furi_mutex_acquire(power->lock, FuriWaitForever);") < rail_off.index("furi_mutex_release(power->lock);")
            and code(ALL).count("power_enable_otg(") == 2
            and [code(FILES[f]).count("vp_power_5v_acquire(") for f in ("platform/vp_radio_hal.c", "workers/vp_gps.c")] == [1, 1]
            and [code(FILES[f]).count("vp_power_5v_release(") for f in ("platform/vp_radio_hal.c", "workers/vp_gps.c")] == [1, 2]
            and sorted(f for f, t in FILES.items() if "vp_power_5v_acquire(" in code(t)) == ["platform/vp_power.c", "platform/vp_power.h", "platform/vp_radio_hal.c", "workers/vp_gps.c"],
            "2.0: the 5 V of the header has one count for its users (the external CC1101, the GPS): the first switches it on only when it was off, "
            "the last switches it off only when this app switched it on (platform/vp_power.c, under its own lock)")
    gps_start = code(function_body("workers/vp_gps.c", "VpGps* vp_gps_start(VineApp* app)"))
    gps_stop = code(function_body("workers/vp_gps.c", "void vp_gps_stop(VineApp* app, VpGps* gps)"))
    busy = gps_start[gps_start.index("if(gps->serial == NULL) {"):gps_start.index("furi_hal_serial_init(gps->serial, GPS_BAUD);")]
    require(gps_start.index("vp_power_5v_acquire(&app->power5v);") < gps_start.index("expansion_disable(gps->expansion);") < gps_start.index("furi_hal_serial_control_acquire(FuriHalSerialIdUsart);")
            < gps_start.index("furi_hal_serial_init(gps->serial, GPS_BAUD);") < gps_start.index("furi_thread_start(gps->thread);") < gps_start.index("furi_hal_serial_async_rx_start(")
            and busy.index("expansion_enable(gps->expansion);") < busy.index("furi_record_close(RECORD_EXPANSION);") < busy.index("vp_power_5v_release(&app->power5v);") < busy.index("free(gps);") < busy.index("return NULL;"),
            "2.0: the GPS takes the 5 V, the expansion service, the USART, its thread and last the interrupt; a USART held by another program gives everything back")
    require(gps_stop.index("furi_hal_serial_async_rx_stop(gps->serial);") < gps_stop.index("gps->stop = true;") < gps_stop.index("furi_thread_join(gps->thread);")
            < gps_stop.index("furi_hal_serial_deinit(gps->serial);") < gps_stop.index("furi_hal_serial_control_release(gps->serial);") < gps_stop.index("expansion_enable(gps->expansion);")
            < gps_stop.index("furi_stream_buffer_free(gps->rx);") < gps_stop.index("vp_power_5v_release(&app->power5v);") < gps_stop.index("free(gps);"),
            "2.0: the GPS stops the other way round: the interrupt first, the thread joined, the USART set back and released, the expansion service enabled, then the 5 V")
    hal_init = hal_fn("VpRadioSource vp_radio_hal_init(")
    require(hal_init.index("if(probe) {") < hal_init.index("ext_power_on(app);") < hal_init.index('VP_STAGE("RPE"') < hal_init.index("ext_try(&wiring, &seen)")
            and hal_init.count("ext_power_on(app);") == 1 and hal_init.index("if(!external) {") < hal_init.index("ext_power_off(app);") < hal_init.index("internal_bring_up();"),
            "the 5 V is on before the first probe access and off again when no module answered")
    hal_deinit, fail_over = hal_fn("void vp_radio_hal_deinit("), hal_fn("bool vp_radio_hal_fail_over(")
    require(hal_deinit.index("ext_power_down(hal.spi);") < hal_deinit.index("wiring_release(&wiring);") < hal_deinit.index("ext_power_off(app);"),
            "the release puts the module to sleep, gives its pins back, then its 5 V")
    bring_up, power_down = hal_fn("static bool ext_bring_up("), hal_fn("static void ext_power_down(")
    require("vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)" in bring_up
            and power_down.index("VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HIGH_Z") < power_down.index("VP_CC1101_STROBE_SPWD"),
            "GDO2 is driven high (the receive path of a !TX/RX switch) while the module is in use, and released before it sleeps")
    require(fail_over.index("vp_cc1101_link_lost(hal.failed_in_row, EXT_LOST_MIN_FAILURES, now, hal.last_ok_tick, furi_ms_to_ticks(EXT_LOST_MS))")
            < fail_over.index("wiring_release(&wiring);") < fail_over.index("ext_power_off(app);") < fail_over.index("memset(&hal, 0, sizeof(hal));")
            < fail_over.index("publish_radio(app, VpRadioInternal,") < fail_over.index("internal_bring_up();") and "ext_power_down(" not in fail_over,
            "the failover decides by the loss rule, gives the pins and the 5 V back (no strobe: the chip does not answer), then loads the internal chip")
    require("ext_alive()" not in hal_fn("void vp_radio_hal_idle(") and "ext_alive()" not in hal_fn("uint32_t vp_radio_hal_set_frequency(")
            and "ext_alive()" in hal_fn("void vp_radio_hal_rx(") and "ext_alive()" in hal_fn("int8_t vp_radio_hal_get_level("),
            "only an RX status proves the module alive: a module without power answers zeros, which read 'ready, IDLE'")
    worker_fo = code(function_body("workers/vp_radio_worker.c", "static bool worker_fail_over(VineApp* app)"))
    require(worker_fo.index("vp_radio_hal_fail_over(app)") < worker_fo.index("vp_radio_log_failover(&app->session_log);") < worker_fo.index("worker_requeue_calibration(app, CalibrateQuick);")
            and code(worker_body).count("if(worker_fail_over(app)) continue;") == 1
            and code(worker_body).index("while(true) {") < code(worker_body).index("if(worker_fail_over(app)) continue;") < code(worker_body).index("worker_snapshot(app, &snap);"),
            "the radio worker checks the loss first in every pass, writes it in the session log and calibrates the internal chip again")
    gps_tick = code(function_body("app/vp_app.c", "static void app_gps_tick(VineApp* app)"))
    require("const bool wanted = app->prefs.gps && app->dev_board && app->app_running && !safe_mode;" in gps_tick and "const uint32_t moves = app->gps_moves;" in gps_tick
            and gps_tick.index("if(app->gps_started && (!wanted || (moves != app->gps_moves_seen) || mute)) {") < gps_tick.index("vp_gps_stop(app, app->gps);")
            < gps_tick.index("if(wanted && radio_ready && !app->gps_started && (moves != app->gps_moves_seen)) {") < gps_tick.index("app->gps = vp_gps_start(app);")
            and "if(app->prefs.gps != on) app->gps_moves++;" in FILES["platform/vp_state.c"] and "app_gps_tick(app);" in function_body("app/vp_app.c", "static void app_tick_callback(void* context)"),
            "2.0: the GPS runs only while its switch is on, after the radio's start-up: one start per move of the switch to On (a busy USART is not tried every tick), stopped when it goes off or moves again")
    teardown = code(function_body("app/vp_app.c", "void vp_app_free(VineApp* app)"))
    require(teardown.index("furi_thread_join(app->radio_thread);") < teardown.index("vp_gps_stop(app, app->gps);") < teardown.index("vp_power_5v_deinit(&app->power5v);")
            < teardown.index("furi_mutex_free(app->state_lock);") and teardown.count("vp_gps_stop(") == 1,
            "2.0: the exit stops the GPS after the radio worker (both use the 5 V and the state) and frees the count of the 5 V before the locks")
    ui_text = "\n".join(text for name, text in FILES.items() if name.startswith("ui/"))
    rows_text = FILES["core/vp_settings_rows.c"]
    require("[SettingsItemAntenna] = SettingsKindAntenna" in rows_text and "[SettingsItemAntenna] = VpStrRowAntenna" in rows_text
            and "return vp_lang_antenna(values->language, values->antenna);" in rows_text
            and "(values->antenna == VpRadioExternal) ? &I_a_external : &I_a_internal" in FILES["ui/vp_settings_draw.c"],
            "the settings have the read-only Antenna row: its label and its value are texts of the language of the screens, its icon the radio that measures (1.2)")
    require(re.search(r'"[^"\n]*status[^"\n]*"', ui_text + FILES["core/vp_lang.c"], flags=re.I) is None,
            "no text of the screens uses the word 'status' (the views and, since 1.1, the language table they draw from)")

    # ---- requirements --------------------------------------------------------------
    require(define("MANUAL_THRESHOLD_MIN") == -90 and define("MANUAL_THRESHOLD_MAX") == -60,
            "manual threshold range is -90..-60 dBm")

    # ---- persistence (the rename is not atomic) ----
    load_fn = function_body("platform/vp_storage.c", "bool vp_storage_load_config")
    require(
        "storage_common_exists(storage, CONFIG_TEMP_PATH)" in load_fn
        and "storage_load_file(storage, CONFIG_TEMP_PATH" in load_fn,
        "the loader falls back to uplink.cfg.tmp when uplink.cfg is unusable",
    )
    require(
        load_fn.index("storage_load_file(storage, CONFIG_FULL_PATH") < load_fn.index("CONFIG_TEMP_PATH"),
        "uplink.cfg is tried before the temporary file",
    )
    save_fn = function_body("platform/vp_storage.c", "bool vp_storage_save_config")
    replace_fn = function_body("platform/vp_storage.c", "static bool storage_replace_file(")
    require(
        "storage_common_exists(storage, full_path)" in replace_fn and '"Rename failed: %s kept"' in replace_fn
        and "storage_replace_file(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH, buffer, length)" in save_fn,
        "a complete temporary file is kept when uplink.cfg is gone after a failed rename (one writer for both files, 1.1)",
    )
    # settings.cfg is written the same way, read the same way (the temporary copy only when the real file is unusable), and
    # only the radio worker writes it; main reads it once, before the first view exists (the list takes its labels from it)
    prefs_load = function_body("platform/vp_storage.c", "void vp_storage_load_prefs(VpPrefs* prefs)")
    require("storage_replace_file(storage, PREFS_TEMP_PATH, PREFS_FULL_PATH, buffer, length)" in function_body("platform/vp_storage.c", "bool vp_storage_save_prefs(")
            and prefs_load.index("storage_load_prefs_file(storage, PREFS_FULL_PATH") < prefs_load.index("storage_common_exists(storage, PREFS_TEMP_PATH)")
            and "storage_common_rename(storage, PREFS_TEMP_PATH, PREFS_FULL_PATH)" in prefs_load and "vp_prefs_default(prefs);" in prefs_load,
            "settings.cfg: tmp + rename, the temporary copy is recovered only when settings.cfg is unusable, the defaults otherwise")
    savers = sorted(n for n, t in FILES.items() if "vp_storage_save_prefs(" in code(t) and n not in ("platform/vp_storage.c", "platform/vp_storage.h"))
    loaders = sorted(n for n, t in FILES.items() if "vp_storage_load_prefs(" in code(t) and n not in ("platform/vp_storage.c", "platform/vp_storage.h"))
    alloc_text = function_body("app/vp_app.c", "VineApp* vp_app_alloc(const VpPrefs* prefs)")
    require(savers == ["workers/vp_radio_worker.c"] and loaders == ["tetra_sniffer.c"] and code(FILES["tetra_sniffer.c"]).count("vp_storage_load_prefs(") == 1
            and "app->prefs = *prefs;" in alloc_text and alloc_text.index("app->prefs = *prefs;") < alloc_text.index("vp_settings_alloc(app)")
            and "app->prefs_save_request = prefs->keys_page;" in alloc_text,
            f"settings.cfg is written by the radio worker only ({savers}), read once by the entry point (2.0: the debug trace is one of its switches) and handed to the app before the views ({loaders}); a first start, and the first one after an update, write it")
    loop = function_body("workers/vp_radio_worker.c", "int32_t vp_radio_worker(void* context)")
    snap_fn = function_body("workers/vp_radio_worker.c", "static void worker_snapshot(")
    require("app->prefs_save_request = false;" in snap_fn and loop.index("if(snap.save_prefs) (void)vp_storage_save_prefs(&snap.prefs);") < loop.index("if(!snap.running) {"),
            "the radio worker consumes the save request in every pass and writes it before the exit test (a choice made just before Back is kept)")
    setters = function_body("platform/vp_state.c", "void vp_state_set_language(")
    require(setters.count("app->prefs_save_request = true;") == 1 and setters.count("if(app->prefs.") == 1,
            "a save is requested only when the language really changed")
    require(
        "leaves either the old or the new complete file" not in ALL and "NOT atomic" in FILES["platform/vp_storage.c"],
        "no comment promises an atomic rename",
    )
    reset_fn = function_body("workers/vp_radio_files.c", "bool vp_radio_files_reset_uplinks(VineApp* app)")
    require(
        "if(!vp_storage_remove_config())" in reset_fn
        and "storage_simply_remove(storage, CONFIG_FULL_PATH)" in function_body("platform/vp_storage.c", "bool vp_storage_remove_config(void)")
        and "storage_simply_remove(storage, CONFIG_TEMP_PATH)" in function_body("platform/vp_storage.c", "bool vp_storage_remove_config(void)"),
        "deleting the list removes uplink.cfg and uplink.cfg.tmp",
    )
    # Reset Settings restarts the app: the key only asks for it and stops the dispatcher (no storage call in the key handler); the
    # entry point reads the request before the teardown and, once every thread is gone, deletes settings.cfg and asks the loader to start
    # the app again from its own launch path (no path written into the program)
    run_fn = function_body("ui/vp_view_settings.c", "static bool settings_run(")
    main_fn = function_body("tetra_sniffer.c", "int32_t tetra_sniffer_app(")
    relaunch = function_body("app/vp_app.c", "void vp_app_relaunch(")
    require("vp_state_request_restart(app);" in run_fn and "view_dispatcher_stop(app->view_dispatcher);" in run_fn and "storage_" not in run_fn
            and run_fn.index("vp_state_request_restart(app);") < run_fn.index("view_dispatcher_stop(app->view_dispatcher);")
            and main_fn.index("vp_state_restart_requested(app)") < main_fn.index("vp_app_free(app);") < main_fn.index("vp_app_relaunch();")
            and relaunch.index("vp_storage_remove_prefs()") < relaunch.index("loader_enqueue_launch(")
            and "loader_get_application_launch_path(loader, path)" in relaunch and "/ext/" not in relaunch,
            "2.2: Reset Settings ends the app; settings.cfg is deleted after every thread stopped and the loader starts the .fap again from its own path")
    restart_fn = function_body("platform/vp_state.c", "void vp_state_request_restart(")
    require("app->restart_requested = true;" in restart_fn and "app->prefs_save_request = false;" in restart_fn
            and "if(app->restart_requested) return;" in function_body("platform/vp_state.c", "void vp_state_sync_prefs_locked(")
            and "app->prefs_save_request && !app->restart_requested" in function_body("workers/vp_radio_worker.c", "static void worker_snapshot(")
            and "storage_simply_remove(storage, PREFS_FULL_PATH)" in function_body("platform/vp_storage.c", "bool vp_storage_remove_prefs(")
            and not (APP / "ui/vp_settings_reset.c").exists(),
            "2.2: once the restart is asked for, nothing writes settings.cfg again (the sync and the save stop); the soft reset of 2.1 is gone")
    # every setting is persistent: the worker mirrors the live fields into prefs once per pass, before it takes the save request; Reset
    # takes the mirrors to the defaults first, so that no write follows it; the automatic full scan asks for exactly the calibration of BACK short
    snap_sync = function_body("workers/vp_radio_worker.c", "static void worker_snapshot(")
    require(snap_sync.index("vp_state_sync_prefs_locked(app)") < snap_sync.index("snap->save_prefs = app->prefs_save_request"),
            "2.1: the radio worker mirrors the live settings into prefs before it takes the save request (every setting is kept)")
    sync_fn = function_body("platform/vp_state.c", "void vp_state_sync_prefs_locked(")
    require(all(n in sync_fn for n in ("app->mode", "app->threshold_mode", "app->sensitivity", "app->manual_threshold_dbm", "app->muted", "app->stealth", "app->siren_level", "app->prefs_save_request = true")),
            "2.1: the sync covers the mode, the threshold, the sensitivity, the manual level, mute, stealth and the siren volume")
    # a muted carrier must stay out of the detector, and the verdict must be returned
    wd_fn = function_body("workers/vp_radio_worker.c", "static bool worker_watchdog_muted(")
    visit_fn = function_body("workers/vp_radio_worker.c", "static void worker_visit(")
    require("return verdict.muted;" in wd_fn and "const bool above = !worker_watchdog_muted(app, look, state, there && (was_active || muted), now, peak) && there;" in visit_fn
            and "vp_detect_update(state, above, gone," in visit_fn,
            "2.1: a muted carrier (watchdog verdict) never reaches the detector, the alerts or the radar events; 2.5: the watchdog hears only of what was confirmed")
    require(visit_fn.index("if((round == 0U) && there && !muted) {") < visit_fn.index("worker_watchdog_muted(") < visit_fn.index("vp_detect_update(")
            and "if(!was_active) state->confirm = ((verdict == VpBurstClear) || (burst != 0U)) ? 1U : 0U;" in visit_fn,
            "2.5: a first sight decides nothing alone (clicks look like a handset there): it calls for a whole frame and is at most the first confirmation")
    due_fn = function_body("workers/vp_radio_worker.c", "static bool worker_auto_due(")
    worker = code(FILES["workers/vp_radio_worker.c"])
    require(all(n in due_fn for n in ("period_ms", "VpTxLaneTetra", "VpTxLanePmr", "app->alert_active", "app->calibrating", "app->calibrate_request")) and
            "worker_requeue_calibration(app, CalibrateFull)" in worker and "vp_auto_scan_period_ms(snap.prefs.auto_scan)" in worker,
            "2.1: Auto Scan waits for a quiet radio (no transmission, no alert, no calibration) and asks for the full calibration of BACK short")
    cal_at = worker.find("vp_auto_cal_period_ms(snap.prefs.auto_calibration)")
    require(cal_at >= 0 and "worker_requeue_calibration(app, CalibrateQuick);" in worker[cal_at:cal_at + 300]
            and worker.index("vp_auto_scan_period_ms(snap.prefs.auto_scan)") < worker.index("vp_auto_cal_period_ms(snap.prefs.auto_calibration)"),
            "2.2: Auto Calibration waits for the same quiet radio and asks for a quick calibration (the uplink list kept); a due full scan goes first")
    clear_fn = function_body("platform/vp_csvlog_file.c", "int32_t vp_csvlog_reports_clear(")
    require("storage_dir_close(dir);" in clear_fn and clear_fn.index("storage_dir_close(dir);") < clear_fn.index("storage_simply_remove(storage, path)")
            and "csvlog_is_report(name, len)" in clear_fn and "storage_common_exists(storage, path)" in clear_fn and "CLEAR_BATCH" in clear_fn,
            "2.2: Clear Reports deletes the .csv / .tmp files with the folder closed, up to a batch (CLEAR_BATCH) per pass, and stops on a file the card keeps (never an endless loop)")
    require("if(!log->armed) return false;" in function_body("platform/vp_csvlog_file.c", "bool vp_csvlog_file_add(")
            and "!log->armed) return true;" in function_body("platform/vp_csvlog_file.c", "bool vp_csvlog_file_flush(")
            and "vp_csvlog_file_arm(&log->file);" in function_body("workers/vp_radio_log.c", "bool vp_radio_log_alert("),
            "2.2: the report is created by the first alert only; before it the lines wait (the first ones kept)")
    # ---- the name of the app: the old one is left in one place, the folder its files are brought over from
    entry = function_body("tetra_sniffer.c", "int32_t tetra_sniffer_app(void* p)")
    require(MANIFEST.count('appid="tetra_sniffer"') == 1 and 'name="TETRA Sniffer"' in MANIFEST and "aw_enforcement" not in MANIFEST and "aw Enforcement" not in MANIFEST
            and [n for n, t in FILES.items() if re.search(r"law.enforcement", code(t), re.I)] == ["core/vp_config.h"]
            and entry.index("vp_data_dir_adopt();") < entry.index("vp_diag_open();"),
            "2.6: the app is TETRA Sniffer (tetra_sniffer); the old name is only the folder the first start moves, before anything else reads the card")
    # ---- memory: Furi's malloc never returns NULL, and every use is accounted for ------
    require(
        len(re.findall(r"=\s*malloc\(", ALL)) == 16
        and code(FILES["platform/vp_reports.c"]).count("free(work);") == 1
        and code(FILES["platform/vp_nfc.c"]).count("free(nfc);") == 1 and code(FILES["ui/vp_settings_page.c"]).count("vp_nfc_stop(app->nfc);") == 4
        and "free(reader);" in FILES["ui/vp_settings_page.c"]
        and "free(names);" in code(FILES["platform/vp_csvlog_file.c"])
        and code(FILES["platform/vp_melody_store.c"]).count("Work* work = work_alloc();") == 5 and code(FILES["platform/vp_melody_store.c"]).count("free(work);") == 7
        and "never returns NULL" in FILES["platform/vp_storage.c"]
        and "out of memory" in FILES["platform/vp_storage.c"]
        and "free(accordion);" in FILES["ui/vp_settings_page.c"]
        and code(FILES["workers/vp_gps.c"]).count("malloc(") == 1 and code(FILES["workers/vp_gps.c"]).count("free(gps);") == 2,
        "sixteen malloc() calls (2.6.1: the NFC tag of the open report, freed by its stop; the packing of its file, freed by the same call; 2.6: the reader of a report, freed by the call that read it; 2.2: the names of one batch of Clear Reports, freed by the same call; the work block of one key of the Custom File row, freed by the same call; config buffer x2, VineApp; 2.0: the buffer of the session log, the read buffer of settings.cfg, the text of About or of a report "
        "while it is open, the GPS while it is on (freed by its stop and by a start the busy USART refused), the language pack in use; the write buffer of "
        "settings.cfg; 2.1: no Custom band, no CSV import, no WAV player any more; the custom melody: the file buffer and the parsed melody), "
        "documented as non-NULL by Furi (a seventeenth needs a decision)",
    )
    # the custom melody: the heap is asked first; the sound timer and the draw callback never touch the card; the melody block is
    # freed only where no timer callback can read it (the reap after furi_timer_flush, a set while no melody session plays, the exit)
    melody_read_fn = function_body("platform/vp_melody_store.c", "static VpMelody* melody_read(")
    sound_c = code(FILES["platform/vp_sound.c"])
    require(
        melody_read_fn.index("vp_heap_allows(") < melody_read_fn.index("malloc(")
        and "storage_" not in sound_c and "FURI_LOG" not in function_body("platform/vp_sound.c", "static void sound_tone_frame(")
        and "storage_" not in code(FILES["ui/vp_settings_draw.c"])
        and function_body("platform/vp_sound.c", "static void sound_reap(").index("furi_timer_flush();") < function_body("platform/vp_sound.c", "static void sound_reap(").index("free(sound->melody[slot])")
        and "melody = sound->melody[VpMelodySlotActive];" in sound_c
        and "melody = sound->melody[VpMelodySlotAudition];" in sound_c
        and "const bool gives_way = !radio_sounds && (sound_is_from_radio(kind) || sound_answers_key(kind));" in sound_c
        and "if(gives_way) __atomic_store_n(&sound->cut, true, __ATOMIC_RELEASE);" in sound_c
        and "FSOM_CREATE_NEW" in FILES["platform/vp_melody_store.c"] and "FSOM_CREATE_ALWAYS" not in FILES["platform/vp_melody_store.c"],
        "the custom melody: heap asked before both blocks, no card access in the sound timer or the draw, freed only after the timer service let go, the example never overwrites a file; the audition has its own slot, a browsing key cuts a sound of the settings and never an alert, an alert cuts any sound of the settings",
    )
    # every block of a feature the owner switches on asks the heap first (vp_heap_allows: the largest free block and
    # HEAP_RESERVE_BYTES for the firmware), so a full heap switches the feature off instead of stopping the Flipper
    for name, signature, alloc in (
        ("ui/vp_settings_page.c", "static void about_open(", "SettingsAccordion* accordion = page_alloc("),
        ("ui/vp_settings_page.c", "void vp_settings_page_report(", "VpReader* reader = malloc("),
        ("workers/vp_gps.c", "VpGps* vp_gps_start(VineApp* app)", "VpGps* gps = malloc("),
        ("platform/vp_reports.c", "uint32_t vp_reports_pack(", "PackWork* work = malloc("),
        ("platform/vp_nfc.c", "VpNfc* vp_nfc_prepare(VpLanguage language)", "VpNfc* nfc = malloc("),
        ("platform/vp_csvlog_file.c", "bool vp_csvlog_file_add(", "log->buffer = malloc("),
    ):
        body = function_body(name, signature)
        require("vp_heap_allows(" in body and body.index("vp_heap_allows(") < body.index(alloc), f"2.0: {alloc.split('=')[0].strip()} asks the heap first ({name})")
    sysinfo = function_body("platform/vp_sysinfo.c", "bool vp_heap_allows(size_t bytes, const char* what)")
    require("memmgr_heap_get_max_free_block()" in sysinfo and "HEAP_RESERVE_BYTES" in sysinfo, "2.0: the heap guard measures the largest free block and keeps the reserve")
    require(
        len(re.findall(r"free\(", FILES["platform/vp_storage.c"])) >= 2 and FILES["platform/vp_csvlog_file.c"].count("free(log->buffer);") == 3 and "free(app);" in FILES["app/vp_app.c"],
        "every heap block is freed: the buffers of the storage module, the session log's buffer (when it ends, when a session begins over an old one, 2.2: when Clear Reports starts it over), the app",
    )

    # ---- RF caveat is stated in the source ------------------------------------------------
    require("387 MHz" in FILES["core/vp_config.h"], "the 380-385 MHz uplink caveat is commented")
    require(
        re.search(r"The author confirmed\s+// reception at 381 MHz on his Flipper", FILES["core/vp_config.h"]) is not None
        and not re.search(r"nu a fost confirmat|not been confirmed on a device|must be confirmed on a device", ALL),
        "the texts about 380-385 MHz carry the owner's result (reception at 381 MHz on his Flipper, 1.1) and no longer call it unconfirmed",
    )

    # ---- start-up (no splash screen): the radar is the first view, Back on it exits ------------------------------------
    require("SPLASH" not in ALL and "splash" not in code(ALL).lower(), "2.0: no splash screen is left in the sources")
    alloc_fn = function_body("app/vp_app.c", "VineApp* vp_app_alloc(const VpPrefs* prefs)")
    attach = alloc_fn.index("view_dispatcher_attach_to_gui(")
    require(attach < alloc_fn.index("view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar)") and alloc_fn.count("view_dispatcher_switch_to_view(") == 1,
            "the first view shown is the radar, once the dispatcher is attached")
    require("view_set_previous_callback(" in FILES["ui/vp_view_settings.c"] and "view_set_previous_callback(" not in FILES["ui/vp_view_radar.c"],
            "Back on the radar exits (no previous-view handler there)")
    tick_fn = function_body("app/vp_app.c", "static void app_tick_callback")
    require(tick_fn.index("vp_radar_tick(app);") < tick_fn.index("vp_settings_tick(app);") < tick_fn.index("app_gps_tick(app);") < tick_fn.index("vp_sound_tick(app);"),
            "one dispatcher tick drives the radar, the settings, the GPS and the end of a sound")

    # ---- police siren on the buzzer -------------------------------------------------------
    require(define("RSSI_EXTREME_THRESHOLD_DBM") == -65, "the siren threshold is -65 dBm")
    sequence_ms, pause_ms = define("ALERT_SEQUENCE_MS"), define("ALERT_PAUSE_MS")
    require(sequence_ms == 1200 and pause_ms == 30000, "siren sound 1200 ms, pause 30000 ms")
    require(define("ALERT_COOLDOWN_MS") == 1500, "the LED / vibration cooldown stays 1500 ms (the 30 s pause is the siren's only)")
    require(re.search(r"#define\s+SIREN_COOLDOWN_MS\s+\(ALERT_SEQUENCE_MS \+ SIREN_END_SLACK_MS \+ ALERT_PAUSE_MS\)", FILES["core/vp_config.h"]) is not None,
            "SIREN_COOLDOWN_MS = sound + end margin + pause")
    require("_Static_assert(SIREN_COOLDOWN_MS >= (ALERT_SEQUENCE_MS + ALERT_PAUSE_MS)" in FILES["core/vp_config.h"],
            "the pause can never start before the sound has ended (compile-time assertion)")
    alert_c = FILES["platform/vp_alert.c"]
    lights = alert_c[alert_c.index("sequence_police_lights = {"):]
    lights = lights[: lights.index("NULL,")]
    delays = [int(x) for x in re.findall(r"&message_delay_(\d+)", lights)]
    require(sum(delays) == sequence_ms, f"the delays of the siren light sequence add up to ALERT_SEQUENCE_MS ({sum(delays)} ms)")
    require("&message_note_" not in lights and "&message_sound_off" not in lights,
            "the notification sequence of the siren has no sound (platform/vp_sound.c renders it)")
    require(lights.index("&message_vibro_off") < lights.rindex("&message_red_0") and lights.rstrip().endswith("&message_red_0,"),
            "the siren lights end with the vibration stopped and the LED off")
    require(ALL.count("&sequence_police_lights") == 1 and "if(full && siren)" in function_body("platform/vp_alert.c", "void vp_alert_play("),
            "the siren is started from one place and only for the full style")
    # no buzzer thread: platform/vp_sound.c renders the sounds from a timer of the firmware's timer service
    require("vp_sound_request(app, VpSoundSiren);" in function_body("platform/vp_alert.c", "void vp_alert_play("), "the siren sound is requested from the sound timer")
    sound_c = FILES["platform/vp_sound.c"]
    callback = code(function_body("platform/vp_sound.c", "static void sound_timer_callback(void* context)"))
    finish = code(function_body("platform/vp_sound.c", "static void sound_finish(VpSound* sound)"))
    # no WAV player: the sound timer is the only owner of the speaker
    require(sum(text.count("furi_hal_speaker_") for name, text in FILES.items() if name != "platform/vp_sound.c") == 0,
            "2.1: the speaker is touched by platform/vp_sound.c only")
    exit_beep = code(function_body("platform/vp_sound.c", "void vp_sound_exit_beep(bool quiet, SirenLevel level)"))
    require(sound_c.count("furi_hal_speaker_acquire(") == 2 and "furi_hal_speaker_acquire(0U)" in callback
            and sound_c.count("furi_hal_speaker_release()") == 2 and "furi_hal_speaker_release()" in finish
            and finish.index("furi_hal_speaker_release()") < finish.index("sound_set_flag(&sound->done);"),
            "the timer callback owns the speaker: one acquire (never waiting) and one release, both in the timer service, before `done`")
    app_free = code(function_body("app/vp_app.c", "void vp_app_free(VineApp* app)"))
    require("furi_hal_speaker_acquire(0U)" in exit_beep and exit_beep.count("furi_hal_speaker_release()") == 1
            and "vp_sound_exit_beep(" in app_free and app_free.index("vp_sound_deinit(app);") < app_free.index("vp_sound_exit_beep("),
            "2.3: the only other owner is the exit beep, on the main thread after vp_sound_deinit (the sound timer is gone): it never waits for the speaker and gives it back")
    start_fn = code(function_body("platform/vp_sound.c", "static bool sound_start(VineApp* app, VpSound* sound, VpSoundKind kind)"))
    reap_fn = code(function_body("platform/vp_sound.c", "static void sound_reap(VpSound* sound)"))
    require(start_fn.index("if(silent) return false;") < start_fn.index("vp_diag_quarantined(VpOpSiren)") < start_fn.index("vp_diag_enter(VpOpSiren)")
            < start_fn.index("sound_start_timer(sound);")
            and reap_fn.index("furi_timer_stop(sound->timer);") < reap_fn.index("furi_timer_flush();") < reap_fn.index("vp_diag_leave(VpOpSiren)"),
            "the sound is a recorded operation: skipped when silent or in safe mode, entered before its timer starts, left after the timer service let go of it")
    require("vp_siren_frame(t_ms, sound->level, frame)" in sound_c and "vp_siren_preview_frame(t_ms, sound->level, frame)" in sound_c
            and "vp_melody_frame(sound->session_melody, t_ms, sound->level, preview, frame)" in sound_c and "vp_error_beep_frame(t_ms, frame)" in sound_c
            and "sound->kind = kind;" in start_fn,
            "the alert, its preview, the audition and the error beep are rendered by the pure frames of core/vp_siren.c and core/vp_melody.c")
    require("vp_sound_tick(app);" in FILES["app/vp_app.c"] and "vp_sound_init(app);" in FILES["app/vp_app.c"] and "vp_sound_deinit(app);" in FILES["app/vp_app.c"],
            "the sound is set up, reaped by the tick and torn down by the lifecycle")
    lang_apply_fn = function_body("ui/vp_view_settings.c", "static void settings_language_apply(VineApp* app, VpLanguage language)")
    run_body = function_body("ui/vp_view_settings.c", "static bool settings_run(")
    require("if(language == VpLanguageRo) vp_alert_confirm_beep(app);" in lang_apply_fn and FILES["ui/vp_view_settings.c"].count("vp_alert_confirm_beep(") == 2
            and "if(!quiet) vp_alert_confirm_beep(app);" in run_body and "app->muted || app->stealth" in run_body  # Clear Reports confirms, unless muted or stealthy
            and "vp_alert_vibrate_once(app);" in function_body("ui/vp_settings_page.c", "static void about_open(")
            and FILES["ui/vp_settings_page.c"].count("vp_alert_vibrate_once(") == 3 and "if(found) vp_alert_vibrate_once(app);" in function_body("ui/vp_settings_page.c", "void vp_settings_page_report(") and "vp_alert_vibrate_once(" not in FILES["ui/vp_view_settings.c"] and "&sequence_single_vibro" in function_body("platform/vp_alert.c", "void vp_alert_vibrate_once("),
            "2.0, the owner's easter eggs: a beep when Romanian is applied (only then), one vibration when the About accordion opens (never when it closes); 2.6.1: and one for every report that comes onto the screen")
    # the settings beep first of all, before anything touches the card; not at the teardown, when the lock of the sound is already freed
    open_view_fn = code(function_body("ui/vp_view_settings.c", "void vp_settings_open(VineApp* app)"))
    leave_view_fn = code(function_body("ui/vp_view_settings.c", "static void settings_exit_callback(void* context)"))
    require(open_view_fn.index("vp_sound_request(app, VpSoundSettingsOpen);") < open_view_fn.index("settings_refresh(app, true);") < open_view_fn.index("view_dispatcher_switch_to_view(")
            and leave_view_fn.index("if(vp_state_is_running(app)) {") < leave_view_fn.index("vp_sound_request(app, VpSoundSettingsClose);") < leave_view_fn.index("vp_melody_store_browse_end(app);") < leave_view_fn.index("}\n    vp_settings_page_close(app);")
            and ALL.count("vp_sound_request(app, VpSoundSettingsOpen)") == 1 and ALL.count("vp_sound_request(app, VpSoundSettingsClose)") == 1,
            "the settings open and close with their own beep, asked for once, before the card is read, and never while the app is torn down")
    require(app_free.index("app->app_running = false;") < app_free.index("vp_sound_deinit(app);") < app_free.index("view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings);"),
            "when the teardown removes the settings (their exit callback runs) the app is no longer running: the freed sound is asked for nothing, neither a beep nor a melody")
    recorded_fn = function_body("platform/vp_sound.c", "static bool sound_is_recorded(VpSoundKind kind)")
    require("!sound_is_settings_beep(kind)" in recorded_fn and "(kind != VpSoundConfirm)" in recorded_fn and "if(sound_is_recorded(kind)) vp_diag_enter(VpOpSiren);" in start_fn
            and "if(sound_is_recorded(sound->kind)) vp_diag_leave(VpOpSiren);" in reap_fn,
            "a beep writes nothing to the card; what is entered as an operation is left as one, by the same rule")
    require("if(sound_flipper_stealth()) return false;" in start_fn and start_fn.index("if(sound_flipper_stealth()) return false;") < start_fn.index("sound_start_timer(sound);")
            and "sound_flipper_stealth()" in exit_beep and "furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode)" in sound_c,
            "the Flipper's own Stealth Mode silences the speaker of the app, the exit beep included")
    require(ALL.count("furi_hal_speaker_acquire(") == 2, "the sound timer and the exit beep (2.3, after the timer is gone) are the only ones that acquire the speaker (the sonar plays through the notification service)")
    raise_fn = function_body("workers/vp_radio_tx.c", "static bool tx_alert(")
    require("(style == AlertStyleFull)" in raise_fn and "(siren_level != SirenOff)" in raise_fn and "(pick->kind != KindPmr)" not in raise_fn,
            "2.3: the siren (TETRA) and the roger beep (PMR446) need the full style (not muted, not stealth) and a volume other than Off")
    play_body = function_body("platform/vp_alert.c", "void vp_alert_play(")
    sound_c = FILES["platform/vp_sound.c"]
    require("if(siren) vp_sound_request(app, VpSoundRoger);" in play_body and "(kind == VpSoundRoger)" in function_body("platform/vp_sound.c", "static bool sound_is_alert(")
            and "vp_roger_beep_frame(t_ms, sound->level, frame)" in sound_c and function_body("platform/vp_sound.c", "static bool sound_frame(").index("VpSoundRoger") < function_body("platform/vp_sound.c", "static bool sound_frame(").index("session_melody"),
            "2.3: the roger beep of a strong PMR446 transmission is a sound of the alert class (mute, Siren Volume Off, stealth, the quarantine) built into the image")
    radar_c = FILES["ui/vp_view_radar.c"]
    require("vp_ok_taps_step(&app->ok_taps" in radar_c and "furi_ms_to_ticks(OK_TRIPLE_WINDOW_MS)" in radar_c and "app->muted = restore_muted;" in radar_c
            and "RadarActionStealthToggle" in function_body("ui/vp_view_radar.c", "static bool radar_input_callback(") and "vp_storage_save_prefs" not in radar_c,
            "2.3: three short OK switch Stealth through the same action as DOWN long; the mute goes back to what it was; the card is written by the radio worker, never by the key handler")
    require("vp_siren_due(" in raise_fn and "vp_signal_is_extreme(peak_dbm)" in raise_fn and "furi_ms_to_ticks(SIREN_COOLDOWN_MS)" in raise_fn,
            "the siren decision is the pure rule; the pause after it is SIREN_COOLDOWN_MS (2.1: one classic sound, one length)")
    require(raise_fn.index("vp_siren_due(") < raise_fn.index("if(!sound && (louder || !vp_ticks_elapsed(now, pause->notify_tick, furi_ms_to_ticks(ALERT_COOLDOWN_MS)))) return false;"),
            "2.5: a transmission close enough for the siren does not wait for the pause of the lights; one that has only come closer gets nothing but the sound it did not have")
    require(raise_fn.count("pause->sound_tick = now;") == 1 and raise_fn.count("pause->sounded = true;") == 1,
            "the siren start tick is recorded where the siren is started, once")
    require("VpAlertPause* pause = &app->alert_pause[(lane < VpTxLaneCount) ? lane : VpTxLaneTetra];" in raise_fn
            and "VpAlertPause alert_pause[VpTxLaneCount];" in FILES["platform/vp_state.h"],
            "every band has its own pauses (a roger beep never costs the police siren its turn) and no index leaves the table")
    worker_fn = function_body("workers/vp_radio_worker.c", "int32_t vp_radio_worker(")
    require(re.search(r"app->alert_pause\[lane\] = \(VpAlertPause\)\{\.notify_tick = furi_get_tick\(\) - furi_ms_to_ticks\(ALERT_COOLDOWN_MS\), \.sound_tick = 0U, \.sounded = false\};", worker_fn) is not None,
            "the first alert of a band is never held back by a stale cooldown")
    require(".peak_dbm = peak, .high_dbm = high};" in visit_fn and "vp_radio_tx_window(app, look, state, &window);" in visit_fn,
            "2.1: the peak of the window and the detector's verdict reach the transmission tracker, which decides the alert")
    tx_window_fn = function_body("workers/vp_radio_tx.c", "void vp_radio_tx_window(")
    tx_code = code(FILES["workers/vp_radio_tx.c"])
    require("tx_alert(app, &pick, window->peak_dbm, !first);" in tx_window_fn and tx_code.count("tx_alert(") == 2 and "if(first) vp_state_record_hit(app, pick.kind, pick.freq, window->peak_dbm, true);" in tx_window_fn
            and tx_window_fn.index("vp_state_record_hit(") < tx_window_fn.index("tx_alert(") < tx_window_fn.index("vp_radio_log_ended(") < tx_window_fn.index("tx_locate(") < tx_window_fn.index("vp_radio_log_alert("),
            "one transmission = one alert: its radar event is counted and the one alert is raised (nothing else raises one); 2.5: the owner first, then the search for the channel and every line of the report, which may write the card")
    require(tx_code.count("vp_radio_log_alert(&app->session_log, &s->center, true,") == 1 and tx_code.count("tx_log_alert(") == 3
            and "tx_log_alert(app, ended);" in function_body("workers/vp_radio_tx.c", "static void tx_ended(") and "furi_ms_to_ticks(TX_NAMED_MS)" in function_body("workers/vp_radio_tx.c", "void vp_radio_tx_expire("),
            "2.5: the \"Alert\" line is written once, TX_NAMED_MS after the alert or with the end of a shorter transmission")
    measure_fn = function_body("platform/vp_radio.c", "static bool radio_listen(")
    require(re.search(r"if\(vp_radio_hal_set_frequency\(app, freq\) == 0U\) \{[^}]*furi_delay_tick\(1U\);\s*return false;", measure_fn, flags=re.S) is not None,
            "a tune that was given up still sleeps for a tick: a radio without a lock must not starve the timer service (the long presses)")

    # ---- button map (core/vp_keys.c) ------------------------------------------------------------------
    radar_in = function_body("ui/vp_view_radar.c", "static bool radar_input_callback(")
    require("vp_input_decode(event, &key, &press)" in radar_in and "vp_radar_key(key, press, busy, vp_state_page_locked(app))" in radar_in and "return result.consumed;" in radar_in,
            "the radar keys go through the pure table vp_radar_key() and its `consumed` verdict")
    require("InputKey" not in radar_in and "InputType" not in radar_in, "no Furi key constant in the radar input callback (the map lives in core/vp_keys.c)")
    require("RadarActionOpenSettings" in radar_in and "vp_settings_open(app)" in radar_in and radar_in.index("furi_mutex_release(app->state_lock);") < radar_in.index("vp_settings_open(app)"),
            "the settings are opened after the state lock is released")
    require("case RadarActionCalibrateFull:\n        app->calibrate_request = CalibrateFull;" in radar_in,
            "Back short asks for the full calibration through the existing request (the radio worker runs it)")
    require("RadarActionResetList" not in ALL and "vp_radio_files_reset_uplinks(app)" in FILES["workers/vp_radio_worker.c"],
            "Back short no longer clears the list; clearing stays a settings action")
    # the settings screen decodes its keys through the pure table too, and Back is never its own
    settings_in = function_body("ui/vp_view_settings.c", "static bool settings_input_callback(")
    require("vp_settings_key(key, press)" in settings_in
            and all("InputKey" not in body and "InputType" not in body and "vp_input_decode(event, &key, &press)" in body for body in (settings_in,)),
            "the settings keys go through the pure table vp_settings_key(), no Furi key constant there")
    require(re.search(r"if\(key == VpKeyBack\) \{\s*result\.consumed = false;\s*if\(press == VpPressShort\) result\.action = SettingsActionBack;\s*return result;",
                      function_body("core/vp_keys.c", "SettingsKeyResult vp_settings_key(")) is not None,
            "Back is never consumed by the key table of the settings: the previous-view callback returns to the radar; "
            "2.0: Back short on the settings is SettingsActionBack, which only the view consumes, to close an open accordion")
    previous = function_body("ui/vp_view_settings.c", "static uint32_t settings_previous_callback(")
    require("return ViewIdRadar;" in previous, "Back on the settings returns to the radar")
    keys_c = FILES["core/vp_keys.c"]
    first = "app->keys_page = prefs->keys_page ? KeysFirstShort : KeysHidden;"
    require(first in alloc_fn and alloc_fn.index(first) < alloc_fn.index("app->prefs.keys_page = false;") < alloc_fn.index("app->prefs_save_request = prefs->keys_page;")
            and "prefs->keys_page = true;" in FILES["core/vp_prefs.c"],
            "2.5: a start whose settings.cfg does not say keys_page=off shows what the keys do, and has the file say so before anything else: once")
    require(re.search(r"if\(key >= VpKeyBack\) \{.*?press == VpPressShort\) \{\s*if\(!busy\) result\.action = RadarActionCalibrateFull;", keys_c, flags=re.S) is not None,
            "the pure map starts the recalibration on Back short (2.3), never while busy; Back long is left to the dispatcher (exit)")

    # ---- calibration coverage and the sonar ---------------------------------------------------
    require(define("CAL_FULL_DL_STRIDE") == 1 and define("CAL_FULL_UL_STRIDE") == 1,
            "the full calibration measures every channel of the downlink and the uplink grid (stride 1)")
    require("_Static_assert(CAL_FULL_DL_STRIDE == 1U && CAL_FULL_UL_STRIDE == 1U" in FILES["core/vp_config.h"],
            "the full coverage is also a compile-time assertion")
    run_fn = function_body("workers/vp_calibration.c", "uint32_t vp_calibration_run(")
    require("full ? CAL_FULL_UL_GROUP : 1U" in run_fn and "MONITOR_WINDOW_MS / uplink_group, peaks, &count)" in run_fn
            and run_fn.index("MONITOR_WINDOW_MS / uplink_group") < run_fn.index("count = vp_peaks_group(peaks, count, uplink_group);")
            < run_fn.index("floors[KindUplink] = vp_noise_floor_from_peaks(peaks, count)"),
            "the full run looks at each uplink for a part of a window and groups the peaks before the floor is taken from them")
    require(define("SONAR_START_INTERVAL_MS") == 900 and define("SONAR_END_INTERVAL_MS") == 160 and define("SONAR_PULSE_MS") == 50,
            "sonar: 900 ms at the start, 160 ms at the end, 50 ms pulse")
    sonar_full = alert_c[alert_c.index("sequence_sonar_full = {"):]
    sonar_full = sonar_full[: sonar_full.index("NULL,")]
    require(re.findall(r"&message_(\w+)", sonar_full) == ["vibro_on", "note_a6", "delay_50", "sound_off", "vibro_off"],
            "sonar pulse = vibration + A6 together, 50 ms, then sound off and vibration off")
    require(int(re.search(r"&message_delay_(\d+)", sonar_full).group(1)) == define("SONAR_PULSE_MS"), "the sonar sequence delay equals SONAR_PULSE_MS")
    sonar_haptic = alert_c[alert_c.index("sequence_sonar_haptic = {"):]
    sonar_haptic = sonar_haptic[: sonar_haptic.index("NULL,")]
    require(re.findall(r"&message_(\w+)", sonar_haptic) == ["vibro_on", "delay_50", "vibro_off"], "the MUTE sonar pulse is vibration only")
    pulse_fn = function_body("platform/vp_alert.c", "void vp_alert_sonar_pulse(")
    require(pulse_fn.index("furi_mutex_release(app->state_lock)") < pulse_fn.index("notification_message(") and "if(stealth) return;" in pulse_fn,
            "STEALTH plays nothing and the notification is queued outside the state lock")
    require("if(muted) {" in pulse_fn and pulse_fn.index("sequence_sonar_haptic") < pulse_fn.index("sequence_sonar_full"), "MUTE selects the haptic-only sequence")
    cal = FILES["workers/vp_calibration.c"]
    poll_fn = function_body("workers/vp_calibration.c", "static void calibration_sonar_poll(")
    require("furi_delay_ms" not in poll_fn and "furi_mutex_acquire" not in poll_fn and "vp_alert_sonar_pulse(run->app)" in poll_fn and "vp_ticks_elapsed(" in poll_fn,
            "the sonar is scheduled, never slept: no delay, no lock held, wrap-safe tick arithmetic")
    require(cal.count("vp_alert_sonar_pulse(") == 1 and "vp_sonar_interval_ms(run->percent)" in poll_fn,
            "the sonar rhythm comes from the pure vp_sonar_interval_ms(progress), pulses are issued from one place")
    require("calibration_sonar_poll(&run); // the first pulse" in cal and "calibration_sonar_poll(run);" in function_body("workers/vp_calibration.c", "static void calibration_progress("),
            "a pulse at the start of the run and after every published progress step (discovery included)")
    require("vp_calibration_progress(" in function_body("workers/vp_calibration.c", "static void calibration_progress(") and "if(percent > run->percent)" in function_body("workers/vp_calibration.c", "static void calibration_progress("),
            "the published percentage never decreases")
    require("ALL.count(\"vp_alert_sonar_pulse(\")" not in ALL and ALL.count("vp_alert_sonar_pulse(") == 3,
            "the sonar pulse exists as the definition, the declaration and the single call")

    # ---- the About screen, no Easter egg ---------------------------------------------------------
    for gone in ("SPECIAL_MESSAGE", "SPECIAL_MSG_MS", "special_active", "special_start_tick", "BY CIOCANUL LUI KAL1N", "vp_overlay_key",
                 "OverlayAction", "secret_open", "settings_overlay", "settings_stack", "view_stack", "vp_secret_", "vp_view_secret"):
        require(gone not in ALL, f"the old Easter egg / message screen is gone completely ({gone})")
    require("ui/vp_view_secret.c" not in FILES and "ui/vp_view_secret.h" not in FILES, "the secret view files are deleted")
    rows_h = FILES["core/vp_settings_rows.h"]
    require("ViewIdAbout" not in ALL and "ViewIdFreqEdit" not in ALL and "SettingsItemSeparator" not in ALL and "SettingsItemAbout" in rows_h
            and '#include "core/vp_settings_rows.h"' in FILES["platform/vp_state.h"] and "ui/vp_view_about.c" not in FILES and "ui/vp_view_about.h" not in FILES
            and "about_view" not in code(ALL) and "vp_about_open" not in code(ALL) and "vp_about_key" not in code(ALL) and "AboutAction" not in code(ALL),
            "2.0: the About screen is gone (no view, no files, no keys): its content is the accordion of the settings' first row")
    enum_text = rows_h[rows_h.index("    SettingsItemReadReports = 0,"):rows_h.index("} SettingsItem;")]
    enum_order = [m.group(1) for m in re.finditer(r"^    SettingsItem(\w+?)(?: = 0)?,", enum_text, re.M)]
    want_order = ["ReadReports", "NfcReport", "Mode", "Threshold", "Sensitivity", "Manual", "Antenna", "AutoScan", "AutoCal", "Mute", "Stealth", "Siren", "Custom", "CustomFile",
                  "CalibrateQuick", "CalibrateFull", "ClearList", "ClearReports", "CsvLog", "Gps", "Debug", "SafeMode", "Language", "ResetSettings",
                  "NoiseDl", "NoiseUl", "NoisePmr", "About", "Count"]
    require(enum_order == want_order,
            "2.6: Read Reports right under the disclaimer, its NFC switch (2.6.1) under it, then the 26 rows in five groups: the radar (Mode, Threshold, Sensitivity, Manual Level, Antenna, Auto Scan, Auto Calibration), the alerts and "
            "the sound (Mute, Stealth, Siren Volume, Custom, Custom File), the actions (the calibrations, Clear Uplink List, Clear Reports), the log / system / "
            "language (CSV Log, GPS, Debug, Safe Mode, Language, Reset Settings), the read-only rows (the Noise rows) and the About accordion LAST")
    settings_c = FILES["ui/vp_view_settings.c"]
    act_fn = function_body("ui/vp_view_settings.c", "static void settings_act(")
    require("case SettingsEffectAboutTap:" in act_fn and "vp_settings_about_tap(&app->about_taps, furi_get_tick())" in act_fn
            and "case SettingsEffectAboutToggle:" in act_fn and act_fn.count("vp_settings_page_about(app);") == 2
            and "SettingsEffectEditFrequency" not in ALL,
            "OK long or three OK on the About row open / close the accordion (2.0); 2.1: no frequency editor any more")
    open_fn = function_body("ui/vp_settings_page.c", "static void about_open(")
    require(open_fn.index("page_alloc(SettingsItemAbout)") < open_fn.index("furi_mutex_release(app->state_lock);") < open_fn.index("vp_sysinfo_read(&accordion->info);")
            < open_fn.index("view_get_model(app->settings_view)") < open_fn.index("page_place(model, accordion);") < open_fn.index("view_commit_model(app->settings_view, true);")
            and all(line in function_body("ui/vp_settings_page.c", "static void page_place(") for line in
                    ("model->accordion = accordion;", "model->blocks.about = 0U;", "model->blocks.report = (accordion->item == SettingsItemReadReports) ? SETTINGS_BLOCK_SCREEN_LINES : 0U;",
                     "model->nav.selected = accordion->item;")),
            "opening the accordion: the radio from the state, then the facts of the Flipper outside every lock, then the model (2.0)")
    show_fn = function_body("ui/vp_settings_page.c", "void vp_settings_page_report(")
    require(show_fn.index("view_commit_model(app->settings_view, false);") < show_fn.index("vp_heap_allows(") < show_fn.index("vp_reports_find(") < show_fn.index("vp_reports_read(")
            < show_fn.rindex("model = view_get_model(app->settings_view);") < show_fn.index("vp_reader_text(") < show_fn.index("view_commit_model(app->settings_view, true);")
            < show_fn.index("free(reader);") and "state_lock" not in show_fn,
            "Read Reports (2.6): the card is read before the settings model is locked, never under a lock, and the reader's memory is given back")
    close_fn = function_body("ui/vp_settings_page.c", "void vp_settings_page_close(")
    require(close_fn.index("model->accordion = NULL;") < close_fn.index("view_commit_model(app->settings_view, accordion != NULL);") < close_fn.index("free(accordion);")
            and "model->blocks.about = 0U;" in close_fn and "model->blocks.report = 0U;" in close_fn,
            "closing the accordion: unhooked from the model under its lock, freed after it (the GUI thread can no longer reach it)")
    input_fn = function_body("ui/vp_view_settings.c", "static bool settings_input_callback(")
    require("result.action == SettingsActionBack" in input_fn and "vp_settings_page_close(app);" in input_fn and "return true;" in input_fn
            and "&model->blocks" in input_fn,
            "Back closes an open accordion (consumed), UP / DOWN move over the list with its blocks of text (2.0)")
    require("vp_settings_page_close(app);" in function_body("ui/vp_view_settings.c", "static void settings_exit_callback(")
            and "view_set_exit_callback(view, settings_exit_callback);" in settings_c
            and "vp_settings_page_close(app);" in function_body("ui/vp_view_settings.c", "void vp_settings_free(VineApp* app)"),
            "leaving the settings (and the app) closes the accordion and frees its heap")
    draw_c = FILES["ui/vp_settings_draw.c"]
    require("canvas_string_width(" in draw_c and "vp_wrap_text(" in draw_c and "if(accordion->laid_out) return;" in draw_c
            and "model->blocks.about = (open == SettingsItemAbout) ? accordion->line_count : 0U;" in draw_c
            and "model->blocks.report = (open == SettingsItemReadReports) ? accordion->line_count : 0U;" in draw_c and "vp_ascii_fold(" in FILES["core/vp_about.c"],
            "the accordion's text is folded to ASCII (core), measured on the canvas and wrapped once per content by the GUI thread, which "
            "publishes the count of lines in the model (2.0)")
    about_c = FILES["core/vp_about.c"]
    builder = function_body("core/vp_about.c", "size_t vp_about_accordion_text(")
    require("VpStrDisclaimer" not in about_c and builder.index("about_facts(") < builder.index("about_author(") and "_EN" not in about_c
            and "_EN " not in FILES["core/vp_about.h"] and "page_en" not in about_c and "language" not in function_body("core/vp_about.c", "static void about_author("),
            "the accordion (2.0): the facts of the build and of the Flipper, then the author's one Romanian page in every language; the "
            "disclaimer is not in it (it heads the settings list) and no English page exists")
    require('note_layout(canvas, &model->head, values->language, vp_str(values->language, VpStrDisclaimer), SETTINGS_HEAD_W);' in draw_c and
            draw_c.index("note_draw(canvas, &model->head") < draw_c.index("for(uint32_t at = 0; at < visible; at++)") and
            "uint32_t y = (blocks != NULL) ? ((uint32_t)blocks->head * SETTINGS_LINE_H) : 0U;" in FILES["core/vp_settings_nav.c"],
            "the disclaimer (2.0) is the head of the settings list: laid out in the language of the screens, drawn above the first row, "
            "which starts under it")
    require("model->blocks.gps_note = values->gps_locked ? model->gps_note.count : 0U;" in draw_c and
            "if((which == SettingsItemGps) && values->gps_locked) return none;" in FILES["core/vp_settings_rows.c"] and
            "values->gps_locked = !snap.dev_board || vp_diag_safe_mode();" in FILES["ui/vp_view_settings.c"],
            "the GPS row (2.0) is locked without a dev board at the start and in safe mode: its keys do nothing and its note is shown")
    sysinfo = FILES["platform/vp_sysinfo.c"]
    require(all(call in sysinfo for call in ("memmgr_get_free_heap()", "memmgr_get_minimum_free_heap()", "memmgr_get_total_heap()",
                                               "furi_hal_info_get_api_version(", "version_get_version(NULL)", "loader_get_application_launch_path(",
                                               "storage_common_stat(")),
            "the facts come from the firmware: the memory manager, the API version, the version name, the loader's launch path and its file size")
    # the settings screen is a view of the app's own: no VariableItemList anywhere, a Locking model drawn from a copy
    require("variable_item" not in code(ALL) and "VariableItem" not in code(ALL), "no VariableItemList is left (1.2: the settings are a view of the app's own)")
    for name, model in (("ui/vp_view_settings.c", "SettingsModel"), ("ui/vp_view_radar.c", "RadarModel")):
        require(f"view_allocate_model(view, ViewModelTypeLocking, sizeof({model}))" in FILES[name], f"{name}: a Locking model ({model}): the view locks it around every draw")
    for name, signature in (("ui/vp_view_settings.c", "static void settings_draw_callback("), ("ui/vp_view_radar.c", "static void radar_draw_callback(")):
        body = code(function_body(name, signature))
        require("furi_mutex_" not in body and "vp_state_" not in body and "app->" not in body,
                f"{signature.split('(')[0].split()[-1]}() takes no lock and reads no shared state: it draws the model it is given (1.2)")
    for name in ("ui/vp_settings_draw.c", "ui/vp_radar_draw.c", "ui/vp_widgets.c"):
        body = code(FILES[name])
        require("furi_mutex_" not in body and "vp_state_" not in body and "VineApp" not in body, f"{name} draws from its arguments alone (no lock, no state)")
    radar_draw = code(FILES["ui/vp_radar_draw.c"])
    require(radar_draw.count("char text[RADAR_TEXT_CHARS];") == 1 and len(re.findall(r"\bchar\s+\w+\[", radar_draw)) == 1,
            "the radar picture uses one small text buffer on the stack for the whole frame (1.2)")
    require("ABOUT_EMAIL" in FILES["core/vp_about.h"] and "#ifndef ABOUT_EMAIL" in FILES["core/vp_about.h"] and "#ifndef ABOUT_SITE" in FILES["core/vp_about.h"],
            "the contact details are build-time values, nothing is invented in the source")
    require('Sun Tzu' in FILES["core/vp_about.h"] and "adaptare" in FILES["core/vp_about.h"], "the quotation is attributed to Sun Tzu and marked as an adaptation")
    require(ALL.count("view_set_previous_callback(") == 1, "exactly one previous-view handler: settings -> radar")

    # ---- the session log on the SD card (it replaces the Markdown report of 0.9.1 .. 1.2 and its 30 KB of RAM) ----------------
    gone = sorted(n for n in FILES if n.startswith(("core/vp_report", "core/vp_md", "platform/vp_report_storage")))
    require(not gone and "REPORT_MAX_RECORDS" not in ALL and "vp_report_" not in code(ALL) and "VpExport" not in code(ALL) and "ExportPhase" not in code(ALL),
            f"the Markdown report is gone: no module, no record table, no export ({gone})")
    log_core = FILES["core/vp_csvlog.c"]
    log_file = FILES["platform/vp_csvlog_file.c"]
    log_worker = FILES["workers/vp_radio_log.c"]
    flush_fn = function_body("platform/vp_csvlog_file.c", "bool vp_csvlog_file_flush(VpCsvLogFile* log)")
    open_fn = function_body("platform/vp_csvlog_file.c", "static bool __attribute__((noinline)) csvlog_open(")
    add_fn = function_body("platform/vp_csvlog_file.c", "bool vp_csvlog_file_add(")
    end_fn = function_body("platform/vp_csvlog_file.c", "void vp_csvlog_file_end(VpCsvLogFile* log)")
    file_users = sorted(n for n, t in FILES.items() if re.search(r"vp_csvlog_file_(add|flush|tick|end|begin)\(", code(t)) and not n.startswith("platform/vp_csvlog_file."))
    require(file_users == ["workers/vp_radio_log.c"], f"the file of the log is driven by workers/vp_radio_log.c only ({file_users})")
    log_users = sorted(n for n, t in FILES.items() if re.search(r"vp_radio_log_\w+\(", code(t)) and not n.startswith("workers/vp_radio_log."))
    require(log_users == ["app/vp_app.c", "workers/vp_calibration.c", "workers/vp_radio_tx.c", "workers/vp_radio_worker.c"], f"the log is fed by the radio thread and begun by the app ({log_users})")
    require(len(re.findall(r"vp_radio_log_\w+\(", code(FILES["app/vp_app.c"]))) == 1 and "vp_radio_log_begin(" in FILES["app/vp_app.c"],
            "the app only begins the log, before the radio thread exists")
    require("furi_mutex_" not in code(log_file) and "furi_mutex_" not in code(log_worker), "no lock is held while the log is written: the log belongs to the radio thread")
    require(flush_fn.index("vp_diag_enter(VpOpLog)") < flush_fn.index("furi_record_open(RECORD_STORAGE)") and flush_fn.index("furi_record_close(RECORD_STORAGE)") < flush_fn.index("vp_diag_leave(VpOpLog)"),
            "a write of the log is a recorded operation (entered before the card is opened, left after it is closed)")
    require("vp_diag_quarantined(VpOpLog)" in function_body("workers/vp_radio_log.c", "void vp_radio_log_context("), "a quarantined log writes nothing")
    require(log_file.count("storage_file_open(") == 0 and open_fn.count("vp_data_file_open(") == 2 and log_file.count("vp_data_file_open(") == 2
            and "vp_data_file_open(storage, file, path, FSOM_CREATE_NEW, REPORT_DIR)" in open_fn and "vp_data_file_open(storage, file, path, FSOM_OPEN_APPEND, REPORT_DIR)" in open_fn
            and "FSOM_CREATE_ALWAYS" not in log_file and "FSAM_READ_WRITE" not in log_file,
            "the log creates a new file (never over an existing one) and later appends to it: nothing else is opened")
    require("storage_common_exists(storage, path)" in function_body("platform/vp_csvlog_file.c", "static bool csvlog_pick_name(") and open_fn.index("csvlog_pick_name(") < open_fn.index("FSOM_CREATE_NEW"),
            "a free name is found before the file is created")
    require(open_fn.count("storage_file_truncate(") == 1 and flush_fn.count("storage_file_truncate(") == 1 and "size > log->bytes" in open_fn,
            "a write cut short is cut back to the last whole line, at once or by the next write: no half line stays in the file")
    require("storage_simply_remove(storage, path)" in open_fn and log_file.count("storage_simply_remove(") == 2
            and "storage_simply_remove(" in function_body("platform/vp_csvlog_file.c", "int32_t vp_csvlog_reports_clear("),
            "a header the card refused is removed, never a log; 2.2: the only other removal is Clear Reports, on the owner's OK")
    require("ok = (written == log->used);" in flush_fn and "log->lost += log->waiting;" in flush_fn, "every write is checked; the lines of a failed write are counted as lost")
    require('#define CSVLOG_BOM       "\\xEF\\xBB\\xBF"' in FILES["core/vp_csvlog.h"] and "CSVLOG_BOM" in open_fn, "the file starts with the UTF-8 byte order mark (the diacritics in a spreadsheet)")
    require(log_core.count('"\\r\\n"') == 2, "the header and every line end in CRLF (RFC 4180)")
    field_fn = function_body("core/vp_csvlog.c", "size_t vp_csvlog_field(const char* text, char* buf, size_t cap)")
    require(all(c in field_fn for c in ("*c == ','", "*c == '\"'", "*c == '\\r'", "*c == '\\n'")), "a field with a comma, a quote, a CR or a LF is quoted (RFC 4180)")
    require("strpbrk(" not in code(ALL) and "vsnprintf(" not in code(ALL), "no strpbrk() / vsnprintf(): not exported to the applications (api_symbols.csv)")
    line_fn = function_body("core/vp_csvlog.c", "size_t vp_csvlog_line(VpLanguage language, const VpLogRow* row, char* buf, size_t cap)")
    require("w.fields != CSVLOG_COLUMNS" in line_fn and "row->has_time && vp_datetime_valid(&row->when)" in line_fn, "a line has its 17 fields or none, and a date only from a valid clock")
    require("vp_datetime_valid(start)" in function_body("platform/vp_csvlog_file.c", "void vp_csvlog_file_begin(") and "session_%08lX" in log_file,
            "the file is named by the clock when it is valid, by a random session number otherwise (never a made-up date)")
    require(log_file.count("malloc(") == 2 and "log->buffer = malloc(CSVLOG_BUFFER);" in add_fn and "free(log->buffer);" in end_fn,
            "the buffer of the waiting lines is allocated at its first line, freed when the log ends or is switched off; the only other heap block of the file is the names of one batch of Clear Reports (2.2)")
    require("CSVLOG_FLUSH_MS" in function_body("platform/vp_csvlog_file.c", "void vp_csvlog_file_tick(") and "vp_radio_log_tick(" in function_body("workers/vp_calibration.c", "static void calibration_progress(")
            and "vp_radio_log_tick(&app->session_log);" in FILES["workers/vp_radio_worker.c"], "the waiting lines reach the card every CSVLOG_FLUSH_MS, a long calibration included")
    worker = FILES["workers/vp_radio_worker.c"]
    wd_fn = function_body("workers/vp_radio_worker.c", "static bool worker_watchdog_muted(")
    require("vp_radio_tx_muted(app, look, &ended)" in wd_fn and "vp_tx_end_channel(" in FILES["workers/vp_radio_tx.c"],
            "a window of a muted carrier never reaches the session log: the worker drops it (above=false), and the mute ends the transmission it was (the tracker's own end finds none)")
    require(worker.index("vp_radio_log_end(&app->session_log);") < worker.index("vp_radio_hal_deinit(app);"), "the last line of the session is written when the radio worker ends")
    require("vp_state_set_csv_log(app, on);" in function_body("ui/vp_view_settings.c", "static void settings_apply(") and "prefs->csv_log = true;" in FILES["core/vp_prefs.c"],
            "the CSV Log row is kept in settings.cfg, on by default")
    items = FILES["core/vp_settings_rows.h"]
    require(items.index("SettingsItemCalibrateFull") < items.index("SettingsItemCsvLog") < items.index("SettingsItemGps") < items.index("SettingsItemNoiseDl"), "2.1: the CSV Log row follows the calibration rows, before the GPS and the noise rows")
    require("if(!log->created && (log->used == 0U)) log->language = language;" in add_fn, "a file keeps the language of its first line (its header and the words of every line)")
    require(re.search(r"[ăâîșț]", log_core) is not None and re.search(r"[ăâîșț]", log_worker) is not None, "the log is written in UTF-8 with the Romanian letters (read in a spreadsheet, never on the screen)")
    require("storage_" not in code(FILES["ui/vp_view_settings.c"]), "the settings view never touches the card: the radio worker does")
    about_c = FILES["core/vp_about.c"]
    require("AboutPage" not in about_c and code(about_c).count("ABOUT_BIO)") == 1 and code(about_c).count("ABOUT_STATUS)") == 1
            and "vp_author_info" not in code(ALL) and not re.search(r"ABOUT_[A-Z_]*_EN\b", ALL),
            "the author's one page (2.0: Romanian in every language, the English page removed) is the only copy of his texts")
    # the screens carry no word of their own. Every text is in core/vp_lang.c (Romanian and English); what is left in a view is
    # a format, a unit or a name that is the same in both languages (the app, the systems, the sensor chips, the channel tags).
    neutral_ui = {"", "%d", "%lddBm", "%lu.%05lu", "%lu.%05lu MHz", "%lu.%05lu MHz  %ld dBm", "%s %d", "%s %ld dBm", "%s %lu", "%s %lu.%05lu", "%s %lu/%lu",
                  "%s %s", "%s %u", "%u%%  %s", "---", "--- (%s)", "CH", "DL", "PMR", "TETRA",
                  " MHz", "%s%lu.%05lu%s", "%s %u-%u", "/%lu", "%u/%u", "%02u:%02u:%02u", "%s %lu%s%lu s", "PMR ", "PMR CH %lu", "TETRA ", "1/2", "2/2",  # 2.5: the looks, a detection, the pages of the keys
                  "UL", "MHz", "v", ".csv",  # the tag and the name of the Custom band, the unit of the editor, the extension the file browser shows
                  "NFC", "TXT",  # the open report is a tag: with the link, with the plain text (the same in every language)
                  "SD!",  # the card refused the session log (the same word in every language)
                  "The rows of the settings screen must fit under the header",  # _Static_assert messages, never drawn
                  "The lowest whole line of a block has its baseline on the last row", "The geometry of the blocks of text"}
    views = ("ui/vp_view_radar.c", "ui/vp_radar_draw.c", "ui/vp_view_settings.c", "ui/vp_settings_draw.c",
             "ui/vp_widgets.c")
    for view in views:
        view_code = re.sub(r"FURI_LOG_[EWIDT]\((?:[^;]|\n)*?\);", "", re.sub(r"^\s*#include[^\n]*", "", code(FILES[view]), flags=re.M))
        stray = sorted(set(re.findall(r'"((?:[^"\\]|\\.)*)"', view_code)) - neutral_ui)
        require(not stray, f"{view} shows no text of its own: the words come from core/vp_lang.c in the language of the screens ({stray})")
    require(all("vp_str(" in FILES[v] for v in ("ui/vp_radar_draw.c", "core/vp_about.c", "ui/vp_settings_draw.c"))
            and "vp_settings_label(item, model->values.language)" in FILES["ui/vp_settings_draw.c"]
            and "vp_settings_value_text(" in FILES["ui/vp_settings_draw.c"],
            "the radar, the About accordion, the editor and every row of the settings take their texts from the language tables, in the language of the model")
    apply_fn = function_body("ui/vp_view_settings.c", "static void settings_apply(")
    act_body = function_body("ui/vp_view_settings.c", "static void settings_act(")
    lang_fn = function_body("ui/vp_view_settings.c", "static void settings_language_apply(VineApp* app, VpLanguage language)")
    require("vp_state_set_language(" not in apply_fn and act_body.rstrip("}").rstrip().endswith("settings_refresh(app, true);")
            and lang_fn.index("vp_lang_store_load(language);") < lang_fn.index("vp_state_set_language(app, language);") < lang_fn.index("(void)view_get_model(app->settings_view);")
            < lang_fn.index("vp_lang_use_pack(pack);") < lang_fn.index("view_commit_model(app->settings_view, false);") < lang_fn.index("vp_lang_store_free(old);")
            and "case SettingsEffectLanguageApply:" in act_body,
            "2.0: OK applies the language the row shows: its pack read first, swapped while the settings model is held (the GUI thread draws "
            "nothing else), the old pack freed after; the model is copied again after every key (the whole screen changes at the next frame)")
    require(FILES["core/vp_about.h"].count("#define ABOUT_AUTHOR_NAME") == 1 and "#ifndef ABOUT_AUTHOR_NAME" in FILES["core/vp_about.h"], "the author name is defined once")
    nav = function_body("app/vp_app.c", "static bool app_navigation_callback(void* context)")
    require("return false;" in nav, "Back on the radar leaves at once (2.0: there is no report to wait for)")
    require("view_dispatcher_set_navigation_event_callback(app->view_dispatcher, app_navigation_callback)" in FILES["app/vp_app.c"], "the navigation callback is the dispatcher's")

    # ---- crash diagnostics and safe mode ---------------------------------------------------------------------------------
    diag_c = FILES["platform/vp_diag.c"]
    alloc_fn = function_body("app/vp_app.c", "VineApp* vp_app_alloc(const VpPrefs* prefs)")
    free_all = function_body("app/vp_app.c", "void vp_app_free(VineApp* app)")
    run_fn = function_body("app/vp_app.c", "void vp_app_run(VineApp* app)")
    entry_fn = function_body("tetra_sniffer.c", "int32_t tetra_sniffer_app(void* p)")
    require(alloc_fn.count("vp_diag_open") == 0 and entry_fn.count("vp_diag_open();") == 1 and entry_fn.index("vp_diag_open();") < entry_fn.index("vp_storage_load_prefs(&prefs)")
            < entry_fn.index("vp_diag_start_trace(prefs.debug_trace);") < entry_fn.index('VP_BOOT("00"') < entry_fn.index("vp_app_alloc(&prefs)"),
            "the breadcrumb is the FIRST call of the entry point (the read of settings.cfg is inside the recorded start); the run trace starts, when it is switched on, before the first stage line and before anything is allocated")
    require(alloc_fn.index('VP_BOOT("D"') < alloc_fn.index("vp_storage_load_config(") and alloc_fn.index("vp_storage_load_config(") < alloc_fn.index("furi_thread_alloc_ex("),
            "the stage lines of the allocation come in order: the diagnostics are consulted before the card is used for anything else and before a worker exists")
    require(free_all.index("vp_diag_enter(VpOpExit)") < free_all.index("furi_thread_join(app->radio_thread)") and free_all.rindex("furi_thread_join(") < free_all.index("vp_diag_close();") and free_all.count("vp_diag_close();") == 1,
            "the teardown is a recorded operation, and the breadcrumb is closed (a clean end) only after every worker was joined")
    require(run_fn.index("furi_thread_start(app->radio_thread)") < run_fn.index("vp_diag_leave(VpOpBoot)") < run_fn.index("view_dispatcher_run("),
            "the start is a recorded operation that ends just before the dispatcher runs")
    entered = sorted(set(re.findall(r"vp_diag_enter\((VpOp\w+)\)", ALL)))
    require(entered == ["VpOpExit", "VpOpLog", "VpOpRadioProbe", "VpOpSiren"] and "VpOpMotionProbe" not in ALL, f"the recorded operations (Boot is entered by vp_diag_open; 2.0: the motion probe is gone): {entered}")
    for op in ("VpOpLog", "VpOpRadioProbe", "VpOpSiren"):
        require(ALL.count(f"vp_diag_enter({op})") == 1 and ALL.count(f"vp_diag_leave({op})") == 1 and ALL.count(f"vp_diag_quarantined({op})") >= 1,
                f"{op}: one place enters it, one leaves it, and the feature behind it can be switched off")
    require(ALL.count("vp_diag_leave(VpOpBoot)") == 1, "the start is left in one place")
    publish_fn = function_body("platform/vp_radio_hal.c", "static void publish_radio(")
    start_radio_fn = function_body("workers/vp_radio_worker.c", "static void worker_start_radio(VineApp* app)")
    require("radio_ready" not in publish_fn and ALL.count("app->radio_ready = true;") == 1 and
            start_radio_fn.index("vp_diag_leave(VpOpRadioProbe)") < start_radio_fn.index('VP_STAGE("R01"') < start_radio_fn.index("furi_mutex_acquire(app->state_lock")
            < start_radio_fn.index("app->radio_ready = true;") < start_radio_fn.index("furi_mutex_release(app->state_lock)"),
            "the radio worker announces the end of its start-up probe under state_lock, only after the probe is closed and R01 is in the trace (the GPS waits for it; 1.0, KB Q64)")
    require(re.search(r"#\s*(if|ifdef|ifndef)\s+VP_ENABLE", re.sub(r"#ifndef VP_ENABLE_\w+\n#define VP_ENABLE_\w+ 1", "", ALL)) is None,
            "the build switches are constant conditions in the code (the probe code is compiled and type-checked in every build)")
    cfg_h = FILES["core/vp_config.h"]
    require(re.search(r"#ifndef VP_ENABLE_EXTERNAL_CC1101_PROBE\n#define VP_ENABLE_EXTERNAL_CC1101_PROBE 1", cfg_h) is not None and "VP_ENABLE_MOTION_PROBE" not in ALL,
            "the probe of the external CC1101 is ON by default; a build switches it off with -DVP_ENABLE_EXTERNAL_CC1101_PROBE=0 (2.0: the motion probe is gone)")
    require("_Static_assert" in cfg_h[cfg_h.index("VP_ENABLE_EXTERNAL_CC1101_PROBE"):] and "VP_ENABLE_EXTERNAL_CC1101_PROBE == 0 || VP_ENABLE_EXTERNAL_CC1101_PROBE == 1" in cfg_h, "the build switch can only be 0 or 1")
    # The diagnostics module: one leaf mutex, one file, nothing it can fail on.
    require("state_lock" not in diag_c and "freq_list_lock" not in diag_c and diag_c.count("furi_mutex_alloc(") == 1 and diag_c.count("furi_mutex_acquire(") == diag_c.count("furi_mutex_release("),
            "the diagnostics mutex is a leaf: it is the only lock of the module and never nests with state_lock / freq_list_lock")
    require([n for n, t in FILES.items() if "DIAG_PATH" in t and n != "core/vp_config.h"] == ["platform/vp_diag.c"], "only the diagnostics module touches lastrun.txt")
    require("DIAG_PATH, FSOM_CREATE_ALWAYS" in diag_c and 'FURI_LOG_W(TAG, "Breadcrumb: short write")' in diag_c and "FURI_LOG_E" not in diag_c and "furi_check" not in diag_c and "furi_crash" not in diag_c,
            "a failed breadcrumb write is a warning at most: diagnostics are never the reason for an error or a crash")
    # The questions asked in every pass of the radio and in every tick read a copy: the lock is held across writes to the card.
    for question in ("bool vp_diag_quarantined(VpOp op)", "bool vp_diag_safe_mode(void)", "bool vp_diag_trace_enabled(void)"):
        body = function_body("platform/vp_diag.c", question)
        require("__atomic_load_n(&diag." in body and "furi_mutex_" not in body, f"{question.split('(')[0].split()[-1]} never waits for the card")
    # every function that opens, ends or clears something tells the readers before it gives the lock back
    for signature in ("void vp_diag_open(void)", "void vp_diag_start_trace(bool on)", "void vp_diag_close(void)", "void vp_diag_set_trace_enabled(bool enabled)", "void vp_diag_clear_safe_mode(void)"):
        require("diag_publish();" in function_body("platform/vp_diag.c", signature), f"{signature.split('(')[0].split()[-1]} publishes what the readers see")
    open_file_fn = function_body("platform/vp_datadir.c", "bool vp_data_file_open(")
    require(open_file_fn.index("return true;") < open_file_fn.index("storage_file_close(file)") < open_file_fn.index("vp_data_dir(storage)"),
            "the folders are made only when the card refuses a file, and a refused open is closed before the next one (storage.h)")
    require(sorted(n for n, t in FILES.items() if "vp_data_dir(" in code(t) and not n.startswith("platform/vp_datadir.")) == ["platform/vp_melody_store.c"],
            "no write looks for the folders of the app by itself (the melodies make theirs at the start)")
    # The staged log lines name the stage that died: they are in order and complete.
    require(re.findall(r'VP_BOOT\("([A-Z])"', alloc_fn) == list("ABCDEFGHIJKLOPQRSTUV"), "the allocation stages are A to V, in order (2.0: N, the splash view, is gone; 2.1: M, the editor view of the Custom band, is gone)")
    require(re.findall(r'VP_BOOT\("(\d+)"', FILES["tetra_sniffer.c"]) == ["00", "01", "99", "100", "101"], "the main stages are 00, 01, 99, 100, 101")
    require(all(f'VP_STAGE("{c}"' in FILES["workers/vp_radio_worker.c"] for c in ("R00", "R01", "R02")) and all(f'VP_STAGE("{c}"' in FILES["workers/vp_gps.c"] for c in ("G01", "G02")),
            "the radio worker and the GPS log their stages (2.0: short codes, platform/vp_diag.h)")
    stack_codes = sorted(re.findall(r'VP_STACK\("(S\d\d)"', ALL))
    require(stack_codes == ["S00", "S01", "S10", "S11", "S12"] and "vp_diag_log_stack(" not in "".join(t for n, t in FILES.items() if not n.startswith("platform/vp_diag.")),
            "the stack watermark is logged at the main stages and at the start of the radio worker, each with its own code (VP_STACK)")
    codes = re.findall(r'(?:VP_STAGE|VP_STACK)\("(\w+)"', ALL) + ["B" + c for c in re.findall(r'VP_BOOT\("(\w+)"', ALL)]
    in_table = lambda c: c in FILES["platform/vp_diag.h"] or c[0] == "B" or (re.fullmatch(r"RP\d", c) is not None and "RP0 .. RP9" in FILES["platform/vp_diag.h"])
    require(len(codes) == len(set(codes)) and all(in_table(c) for c in codes)
            and '#define VP_BOOT(stage, text) vp_diag_stage("B" stage)' in FILES["platform/vp_diag.h"]
            and "#define VP_STAGE(code, text) vp_diag_stage(code)" in FILES["platform/vp_diag.h"] and "#define VP_STACK(code, text) vp_diag_log_stack(code)" in FILES["platform/vp_diag.h"],
            "2.0: every stage code is used once and is in the table of platform/vp_diag.h; the descriptive text stays in the source only")
    require("furi_thread_get_stack_space(" in diag_c, "the stack watermark comes from the firmware's own call")
    # The run trace: what the app can leave on the card when the firmware shows only the word "BusFault".
    trace_fn = function_body("platform/vp_diag.c", "static void trace_line(const char* text)")
    require(trace_fn.index("storage_file_write(diag.trace_file") < trace_fn.index("storage_file_sync(diag.trace_file)") and "trace_off(true)" in trace_fn and "FURI_LOG_E" not in trace_fn,
            "a trace line is written and FLUSHED before the code goes on; a failed write only switches the trace off")
    begin_fn = function_body("platform/vp_diag.c", "static bool trace_begin(bool open_new)")
    require(begin_fn.index("storage_common_exists(storage, TRACE_PATH)") < begin_fn.index("storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH)") < begin_fn.index("if(open_new)")
            < begin_fn.index("TRACE_PATH, FSOM_CREATE_ALWAYS"),
            "a trace.txt left by a run that never closed it is kept as crash_trace.txt BEFORE the trace of this run replaces it, whether this run traces or not (2.0)")
    require("diag.crash_trace_kept = trace_begin(false);" in function_body("platform/vp_diag.c", "void vp_diag_open(void)")
            and "(void)trace_begin(true);" in function_body("platform/vp_diag.c", "void vp_diag_start_trace(bool on)"),
            "2.0: the breadcrumb opens first and keeps a crashed run's trace; the trace of this run starts only when it is switched on")
    end_fn = function_body("platform/vp_diag.c", "static void trace_end(const char* last_line)")
    require(end_fn.index("trace_line(last_line)") < end_fn.index("storage_file_close(diag.trace_file)") < end_fn.index("storage_common_rename(diag.trace_storage, TRACE_PATH, LAST_TRACE_PATH)") < end_fn.index("storage_simply_remove(diag.trace_storage, TRACE_PATH)"),
            "a clean end writes its last line, closes the file and renames it to last_trace.txt (the file is removed when the rename fails, so a clean run never looks like a crash)")
    require(sorted(n for n, text in FILES.items() if re.search(r"\b(TRACE_PATH|CRASH_TRACE_PATH|LAST_TRACE_PATH)\b", text)) == ["core/vp_config.h", "platform/vp_diag.c"], "only the diagnostics module touches the trace files")
    close_fn = function_body("platform/vp_diag.c", "void vp_diag_close(void)")
    require(close_fn.index("diag_write(&diag.crumb)") < close_fn.index('trace_end("END")') < close_fn.index("diag.open = false"), "the breadcrumb is cleared, the trace is closed, and only then the module is closed")
    stage_fn = function_body("platform/vp_diag.c", "void vp_diag_stage(const char* text)")
    require(stage_fn.index('FURI_LOG_I(TAG, "%s", text)') < stage_fn.index("if(!diag.open) return;") < stage_fn.index("trace_line(text)"),
            "a stage line always reaches the serial log (the text is data, never a format string); the trace is written only while the diagnostics are open")
    ext_try_fn = function_body("platform/vp_radio_hal.c", "static bool ext_try(const Wiring* wiring, uint8_t* version)")
    require(ext_try_fn.index('VP_STAGE("RP1"') < ext_try_fn.index("furi_hal_spi_bus_handle_init(") and ext_try_fn.index('VP_STAGE("RP2"') < ext_try_fn.index("furi_hal_gpio_init_simple(") and ext_try_fn.index('VP_STAGE("RP3"') < ext_try_fn.index("vp_cc1101_spi_read(") < ext_try_fn.index('VP_STAGE("RP4"'),
            "every step of the external probe that touches the hardware is preceded by a stage line in the trace")
    bring_fn = function_body("platform/vp_radio_hal.c", "static bool ext_bring_up(const FuriHalSpiBusHandle* spi, uint8_t* version)")
    require(bring_fn.index('VP_STAGE("RP5"') < bring_fn.index("vp_cc1101_spi_strobe(spi, VP_CC1101_STROBE_SRES)") and bring_fn.index('VP_STAGE("RP6"') < bring_fn.index("vp_cc1101_spi_write_reg(spi, preset[") and bring_fn.index('VP_STAGE("RP7"') < bring_fn.index("vp_cc1101_spi_gdo0_selftest(spi)") < bring_fn.index('VP_STAGE("RP8"'),
            "the reset, the preset and the GDO0 / EXTI self-test of the bring-up are each preceded by a stage line")
    init_stage_fn = function_body("platform/vp_radio_hal.c", "VpRadioSource vp_radio_hal_init(")
    internal_fn = function_body("platform/vp_radio_hal.c", "static void internal_bring_up(void)")
    require(init_stage_fn.index('VP_STAGE("RP0"') < init_stage_fn.index("ext_power_on(app);") and internal_fn.index('VP_STAGE("RP9"') < internal_fn.index("furi_hal_subghz_load_custom_preset("),
            "the 5 V switch-on (1.1) and the preset of the internal chip are each preceded by a stage line")
    # two guards of the external chip that the system tests can no longer see fail, because a later guard catches the same
    # defect (a failed tune returns before the flush; RX is entered only when the status byte says RX). They stay as defence in
    # depth, and these contracts keep them (mutation rows hal-rssi-state-unchecked, hal-flush-after-failed-idle).
    rssi_fn = code(function_body("platform/vp_radio_hal.c", "int8_t vp_radio_hal_get_level(VineApp* app)"))
    flush_fn = code(function_body("platform/vp_radio_hal.c", "void vp_radio_hal_flush_rx(VineApp* app)"))
    require("(vp_cc1101_status_state(status) != VpCc1101StateRx)" in rssi_fn and rssi_fn.index("vp_cc1101_status_state(status)") < rssi_fn.index("return (int8_t)raw;"),
            "the RSSI of the external chip is taken only when its status byte says RX (a module that went away answers zeros: IDLE)")
    require(flush_fn.index("if(!hal.chip_idle) return;") < flush_fn.index("VP_CC1101_STROBE_SFRX"), "SFRX is sent only to a chip that is idle")
    print("PASS: all source-contract checks")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
