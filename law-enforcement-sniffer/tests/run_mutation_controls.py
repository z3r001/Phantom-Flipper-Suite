#!/usr/bin/env python3
"""Negative controls: proves that the checkers and tests can fail.

A test that has never been seen failing proves little. For every row of MUTATIONS this script copies
the project to a temporary directory, applies ONE deliberate defect (the text `old` must occur exactly
once in `file`), runs the tool that is supposed to catch it, and requires a NON-ZERO exit code. The
unmodified copy must pass the same tool first (the baseline), otherwise a "failure" could come from
the environment and not from the defect.

Usage (repository root):
    MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_mutation_controls.py [fast|sim]
`fast` runs only the tools that finish in seconds or minutes (architecture, contracts, API symbols, logic tests, CC1101 constants, stack
budget); `sim` runs only the rows that need the host simulation (about a minute each); without an argument both run.
MUT_ONLY=<prefix>[,<prefix>...] in the environment limits the run to the rows whose name starts with one of them (the others count as skipped).
MUT_JOBS=<n> runs n rows at a time (1 without it); the lines of the log keep the order of the table.
Exit code 0 = every defect was caught.
"""
from __future__ import annotations

import os
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# (id, tool, file inside the repository, text to replace, replacement, what the defect is)
# tool: "arch" | "contracts" | "api" | "logic" | "cc1101" | "fwfacts" | "stack" | ("sim", scenario)
MUTATIONS = [
    ("core-includes-furi", "arch", "law_enforcement_sniffer/core/vp_util.c", '#include "core/vp_util.h"',
     '#include "core/vp_util.h"\n#include <furi.h>', "a core/ file starts to depend on Furi"),
    ("core-includes-upward", "arch", "law_enforcement_sniffer/core/vp_detect.c", '#include "core/vp_detect.h"',
     '#include "core/vp_detect.h"\n#include "platform/vp_state.h"', "core/ includes a platform/ header"),
    ("platform-includes-ui", "arch", "law_enforcement_sniffer/platform/vp_alert.c", '#include "platform/vp_alert.h"',
     '#include "platform/vp_alert.h"\n#include "ui/vp_view_radar.h"', "a platform/ file includes a ui/ header (upward include)"),
    ("unexported-call", "api", "law_enforcement_sniffer/platform/vp_radio_hal.c", "furi_hal_subghz_flush_rx();",
     "furi_hal_subghz_flush_rx();\n    furi_hal_subghz_not_exported_function();", "a call to a symbol that the firmware does not export"),
    # ---- police siren ----
    ("siren-threshold-exclusive", "logic", "law_enforcement_sniffer/core/vp_detect.c", "return peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM;",
     "return peak_dbm > RSSI_EXTREME_THRESHOLD_DBM;", "exactly -65 dBm no longer counts as extreme"),
    ("siren-pause-too-short", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define SIREN_COOLDOWN_MS          (ALERT_SEQUENCE_MS + SIREN_END_SLACK_MS + ALERT_PAUSE_MS)",
     "#define SIREN_COOLDOWN_MS          (ALERT_PAUSE_MS)", "the 30 s pause is counted from the start of the sound, so it is shorter than 30 s of silence (the _Static_assert must stop the build)"),
    ("siren-not-wrap-safe", "logic", "law_enforcement_sniffer/core/vp_detect.c", "return vp_ticks_elapsed(now, last_start, cooldown_ticks);",
     "return now >= (last_start + cooldown_ticks);", "the pause compares ticks without a wrap-safe subtraction"),
    ("siren-literal-cooldown", "contracts", "law_enforcement_sniffer/core/vp_config.h", "#define ALERT_COOLDOWN_MS 1500U",
     "#define ALERT_COOLDOWN_MS (1200U + 30000U)", "the literal wording of the request: one 31.2 s gate that also silences the LED / vibration alert"),
    ("siren-delay-60", "contracts", "law_enforcement_sniffer/platform/vp_alert.c", "    &message_red_255,\n    &message_delay_250,\n    &message_delay_100,\n    &message_delay_50,\n    &message_red_0,\n\n    &message_blue_255,",
     "    &message_red_255,\n    &message_delay_250,\n    &message_delay_100,\n    &message_delay_60,\n    &message_red_0,\n\n    &message_blue_255,", "a delay that the firmware does not export (and a light sequence that no longer adds up to 1200 ms)"),
    ("siren-blocking-call", "contracts", "law_enforcement_sniffer/platform/vp_alert.c", "notification_message(app->notifier, &sequence_police_lights);",
     "notification_message_block(app->notifier, &sequence_police_lights);", "the siren blocks the radio worker for 1.2 s"),
    ("roger-never-sounds", ("sim", "roger_pmr"), "law_enforcement_sniffer/platform/vp_alert.c", "            if(siren) vp_sound_request(app, VpSoundRoger);", "            if(false) vp_sound_request(app, VpSoundRoger);",
     "a strong PMR transmission does not sound the roger beep"),
    ("roger-wrong-pitch", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define ROGER_HIGH_HZ              1500U", "#define ROGER_HIGH_HZ              1600U",
     "the second tone of the roger beep is not 1500 Hz"),
    ("ok-triple-no-stealth", ("sim", "ok_triple_stealth"), "law_enforcement_sniffer/ui/vp_view_radar.c", "        result.action = RadarActionStealthToggle;\n", "",
     "the third short OK toggles the mute once more instead of switching Stealth"),
    ("ok-triple-window-ignored", "logic", "law_enforcement_sniffer/core/vp_keys.c", "((uint32_t)(now_tick - taps->last_tick) > window_ticks)", "false",
     "three short OK switch Stealth however slowly they come"),
    ("ok-triple-long-kept", "logic", "law_enforcement_sniffer/core/vp_keys.c", "    if(press == VpPressLong) {\n        taps->count = 0U;\n        return false;\n    }\n", "",
     "a long OK does not end the row of short presses"),
    ("siren-while-muted", ("sim", "siren_mute_stealth"), "law_enforcement_sniffer/workers/vp_radio_tx.c", "const bool sound = (style == AlertStyleFull) && (siren_level != SirenOff) &&",
     "const bool sound = (siren_level != SirenOff) &&", "a muted or stealth period uses up the siren (the next audible extreme alert would be held back for 31 s)"),
    ("pmr-window-regression", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define PMR_WINDOW_MS     6U", "#define PMR_WINDOW_MS     16U",
     "the PMR window is back at 16 ms (the tour twice as slow, DMR bursts hard to confirm)"),
    ("pmr-window-visits", ("sim", "pmr_hybrid"), "law_enforcement_sniffer/core/vp_config.h", "#define PMR_WINDOW_MS     6U", "#define PMR_WINDOW_MS     16U",
     "the PMR window is back at 16 ms (visit rate of the PMR mode in the simulation)"),
    ("pmr-window-too-short", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define PMR_WINDOW_MS     6U", "#define PMR_WINDOW_MS     2U",
     "a PMR window with fewer samples than 2 x MIN_HITS (the static assert stops the build)"),
    # ---- Back short recalibration, Back long leaves, sonar, About screen, Easter egg removal ----
    ("back-short-navigates", "logic", "law_enforcement_sniffer/core/vp_keys.c", "            if(!busy) result.action = RadarActionCalibrateFull;\n",
     "            if(!busy) result.action = RadarActionCalibrateFull;\n            result.consumed = false;\n", "Back short is left to the dispatcher, which navigates on it and ends the app instead of recalibrating"),
    ("back-short-navigates-sim", ("sim", "back_keys"), "law_enforcement_sniffer/core/vp_keys.c", "            if(!busy) result.action = RadarActionCalibrateFull;\n",
     "            if(!busy) result.action = RadarActionCalibrateFull;\n            result.consumed = false;\n", "the same defect seen through the dispatcher model: Back short ends the application (simulation)"),
    ("back-short-queues-calibrations", "logic", "law_enforcement_sniffer/core/vp_keys.c", "            if(!busy) result.action = RadarActionCalibrateFull;\n",
     "            result.action = RadarActionCalibrateFull;\n", "Back short while a calibration is busy asks for another one"),
    ("back-long-consumed", "logic", "law_enforcement_sniffer/core/vp_keys.c", "        } else if(press != VpPressRepeat) {",
     "        } else if((press != VpPressRepeat) && (press != VpPressLong)) {", "Back long is swallowed: the app can no longer be left from the radar"),
    ("exit-beep-in-stealth", ("sim", "exit_beep_stealth"), "law_enforcement_sniffer/platform/vp_sound.c", "    if(quiet || (vp_siren_level_permille(level) == 0U)",
     "    if((vp_siren_level_permille(level) == 0U)", "the app beeps while leaving in stealth or muted"),
    ("exit-beep-missing", ("sim", "exit_beep"), "law_enforcement_sniffer/app/vp_app.c", "    vp_sound_exit_beep(exit_quiet, exit_level);",
     "    (void)exit_quiet; (void)exit_level;", "the double beep of leaving the app is gone"),
    ("exit-beep-single", "logic", "law_enforcement_sniffer/core/vp_siren.c", "(t_ms >= (EXIT_BEEP_ON_MS + EXIT_BEEP_GAP_MS))", "false",
     "the exit beep is a single beep, not a double one"),
    ("uplink-index-shifted", "logic", "law_enforcement_sniffer/core/vp_channels.c", "return vp_channel_frequency(KindUplink, list->uplink[i]);",
     "return vp_channel_frequency(KindUplink, list->uplink[i] + 1U);", "the byte list reads every uplink one grid channel too high"),
    ("config-text-max-short", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define CONFIG_TEXT_MAX     (80U + (MAX_FREQUENCIES * 10U))",
     "#define CONFIG_TEXT_MAX     (MAX_FREQUENCIES * 10U)", "the save buffer cannot hold a full list (the save would fail with 200 uplinks)"),
    ("note-asset-edited", "logic", "law_enforcement_sniffer/assets/report/note.txt", "never talk like a stiff robot.", "never talk like a robot.",
     "the note of the assets is no longer the owner's text (CSVLOG_NOTE)"),
    ("note-asset-not-copied", ("sim", "csvlog_session"), "law_enforcement_sniffer/platform/vp_csvlog_file.c",
     "vp_asset_copy(storage, ASSET_REPORT_NOTE, file, ASSET_NOTE_MAX)", "0U", "the report is written without its line 1 (the note)"),
    ("example-asset-not-copied", ("sim", "melody_example_fallback"), "law_enforcement_sniffer/platform/vp_melody_store.c",
     "failed = (vp_asset_copy(storage, ASSET_MELODY_EXAMPLE, file, MELODY_FILE_MAX) == 0U);", "failed = true;",
     "an empty sounds/ gets no example melody"),
    ("uplink-stride-5", "contracts", "law_enforcement_sniffer/core/vp_config.h", "#define CAL_FULL_UL_STRIDE  1U", "#define CAL_FULL_UL_STRIDE  5U",
     "the full calibration measures only 40 of the 200 uplink channels again"),
    ("uplink-stride-5-logic", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define CAL_FULL_UL_STRIDE  1U", "#define CAL_FULL_UL_STRIDE  5U",
     "the same defect for the logic tests and the compile-time assertion"),
    ("sonar-interval-grows", "logic", "law_enforcement_sniffer/core/vp_feedback.c", "return SONAR_START_INTERVAL_MS - ((range * progress) / 100U);",
     "return SONAR_END_INTERVAL_MS + ((range * progress) / 100U);", "the pulses get slower as the calibration progresses"),
    ("progress-not-monotonic", "logic", "law_enforcement_sniffer/core/vp_feedback.c", "reached += (weight * done) / of; // weight <= a few hundred: no overflow",
     "reached += (weight * (of - done)) / of; // weight <= a few hundred: no overflow", "the progress runs backwards inside a phase"),
    ("sonar-unsynchronized", "contracts", "law_enforcement_sniffer/platform/vp_alert.c",
     "    &message_vibro_on,\n    &message_note_a6,\n    &message_delay_50,\n    &message_sound_off,\n    &message_vibro_off,",
     "    &message_note_a6,\n    &message_delay_50,\n    &message_vibro_on,\n    &message_sound_off,\n    &message_vibro_off,",
     "the vibration no longer starts with the beep"),
    ("sonar-no-sound-off", "contracts", "law_enforcement_sniffer/platform/vp_alert.c",
     "    &message_note_a6,\n    &message_delay_50,\n    &message_sound_off,\n    &message_vibro_off,",
     "    &message_note_a6,\n    &message_delay_50,\n    &message_vibro_off,", "a sonar pulse leaves the speaker on"),
    ("sonar-no-vibro-off", "contracts", "law_enforcement_sniffer/platform/vp_alert.c",
     "    &message_note_a6,\n    &message_delay_50,\n    &message_sound_off,\n    &message_vibro_off,",
     "    &message_note_a6,\n    &message_delay_50,\n    &message_sound_off,", "a sonar pulse leaves the motor running"),
    ("sonar-blocking-call", "contracts", "law_enforcement_sniffer/platform/vp_alert.c", "notification_message(app->notifier, &sequence_sonar_full);",
     "notification_message_block(app->notifier, &sequence_sonar_full);", "the sonar blocks the radio worker for the whole pulse"),
    ("sonar-sleeps", "contracts", "law_enforcement_sniffer/workers/vp_calibration.c", "    vp_alert_sonar_pulse(run->app);",
     "    vp_alert_sonar_pulse(run->app);\n    furi_delay_ms(SONAR_PULSE_MS);", "the sonar sleeps in the radio worker between measurements"),
    ("sonar-stealth-plays", ("sim", "sonar_policy"), "law_enforcement_sniffer/platform/vp_alert.c", "    if(stealth) return;\n    // The sequences",
     "    // The sequences", "STEALTH no longer silences the sonar (simulation)"),
    ("sonar-mute-plays-sound", ("sim", "sonar_policy"), "law_enforcement_sniffer/platform/vp_alert.c",
     "    if(muted) {\n        notification_message(app->notifier, &sequence_sonar_haptic);",
     "    if(false) {\n        notification_message(app->notifier, &sequence_sonar_haptic);", "MUTE still plays the beep (simulation)"),
    ("easter-egg-remains", "contracts", "law_enforcement_sniffer/ui/vp_view_radar.c", '#include "ui/vp_view_radar.h"',
     '#include "ui/vp_view_radar.h"\nstatic const char* special_active = "BY CIOCANUL LUI KAL1N";', "a trace of the old Easter egg is back in the radar view"),
    ("accordion-kept-on-exit", ("sim", "about_accordion"), "law_enforcement_sniffer/ui/vp_view_settings.c", "        vp_melody_store_browse_end(app); // a melody shown and not applied is forgotten too\n    }\n    settings_accordion_close(app);\n", "        vp_melody_store_browse_end(app); // a melody shown and not applied is forgotten too\n    }\n",
     "leaving the settings keeps the About accordion open (2.3 KB of heap held on the radar)"),
    ("about-tap-window-ignored", "logic", "law_enforcement_sniffer/core/vp_settings_rows.c", "    if((taps->count == 0U) || ((uint32_t)(now_ms - taps->first_ms) > ABOUT_TAP_WINDOW_MS)) {", "    if(taps->count == 0U) {",
     "three OK opens the accordion however slowly they come (the 700 ms window is not kept)"),
    ("about-tap-window-ignored-sim", ("sim", "about_accordion"), "law_enforcement_sniffer/core/vp_settings_rows.c", "    if((taps->count == 0U) || ((uint32_t)(now_ms - taps->first_ms) > ABOUT_TAP_WINDOW_MS)) {", "    if(taps->count == 0U) {",
     "the same defect seen on the screen (simulation)"),
    ("about-row-order", "logic", "law_enforcement_sniffer/core/vp_settings_rows.h", "    SettingsItemMode = 0,\n    SettingsItemThreshold,", "    SettingsItemThreshold = 0,\n    SettingsItemMode,",
     "Mode is not the first row of the settings (the order of the rows is the order of the enum)"),
    ("about-row-order-sim", ("sim", "settings"), "law_enforcement_sniffer/core/vp_settings_rows.h", "    SettingsItemMode = 0,\n    SettingsItemThreshold,", "    SettingsItemThreshold = 0,\n    SettingsItemMode,",
     "the same defect seen on the screen (simulation)"),
    ("about-wrap-splits-utf8", "logic", "law_enforcement_sniffer/core/vp_text.c", "                piece += char_step(text, piece);\n                while((piece < word_end) &&\n                      (measure(&text[line_start], piece + char_step(text, piece) - line_start, context) <= max_px)) {\n                    piece += char_step(text, piece);\n                }",
     "                piece += 1U;\n                while((piece < word_end) &&\n                      (measure(&text[line_start], piece + 1U - line_start, context) <= max_px)) {\n                    piece += 1U;\n                }",
     "a long word is split between bytes: a Romanian letter can be cut in two"),
    # ---- The radio chip, the dual-radio HAL, the Antenna column ----
    ("cc1101-burst-bit-lost", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "return (uint8_t)(VP_CC1101_READ | VP_CC1101_BURST | address);",
     "return (uint8_t)(VP_CC1101_READ | address);", "a status register is read without the burst bit (the chip answers with a command strobe's byte instead)"),
    ("cc1101-crystal-27", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "#define CRYSTAL_HZ          26000000ULL",
     "#define CRYSTAL_HZ          27000000ULL", "the synthesizer word is computed for a 27 MHz crystal: every tune lands about 4 % off"),
    ("cc1101-crystal-27-firmware", "cc1101", "law_enforcement_sniffer/core/vp_cc1101.c", "#define CRYSTAL_HZ          26000000ULL",
     "#define CRYSTAL_HZ          27000000ULL", "the same defect seen by the comparison with the firmware's own constants"),
    ("cc1101-rssi-offset", "logic", "law_enforcement_sniffer/core/vp_burst.c", "((int32_t)steps - 149) / 2",
     "((int32_t)steps - 151) / 2", "the RSSI offset is 75 dB: every level reads 1 dB too weak"),
    ("cc1101-band-edge", "cc1101", "law_enforcement_sniffer/core/vp_cc1101.c", "((hz >= 749000000UL) && (hz <= 962000000UL))",
     "((hz >= 740000000UL) && (hz <= 962000000UL))", "the 800 MHz band starts 9 MHz lower than the firmware allows"),
    ("cc1101-band-edge-logic", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "((hz >= 749000000UL) && (hz <= 962000000UL))",
     "((hz >= 740000000UL) && (hz <= 962000000UL))", "the same defect seen by the host tests"),
    ("cc1101-preset-register", "cc1101", "law_enforcement_sniffer/core/vp_cc1101.c", "0x1D, 0x91, 0x1C, 0x40,", "0x1D, 0x90, 0x1C, 0x40,",
     "one more register of the preset differs from the firmware's reference preset (only the five documented ones may)"),
    ("cc1101-preset-filter-wide", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "0x11, 0x83, 0x10, 0xF5,", "0x11, 0x83, 0x10, 0x67,",
     "the channel filter is back at 270 kHz (about 11 TETRA channels wide)"),
    ("cc1101-version-accepts-any", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "return (version == VERSION_CURRENT) || (version == VERSION_FIRST);",
     "return version != 0x00U;", "any non-zero VERSION byte (a floating bus reads 0xFF) is taken for a CC1101"),
    ("cc1101-labels-swapped", "logic", "law_enforcement_sniffer/core/vp_lang.c",
     "return vp_str(language, (source == VpRadioExternal) ? VpStrAntennaExternal : VpStrAntennaInternal);",
     "return vp_str(language, (source == VpRadioExternal) ? VpStrAntennaInternal : VpStrAntennaExternal);", "the screens name the wrong antenna"),
    ("cc1101-invalid-frequency-tuned", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "    if(!vp_cc1101_frequency_valid(hz)) return 0U;\n",
     "", "a frequency outside the CC1101 bands gets a synthesizer word"),
    ("hal-no-reset", ("sim", "ext_foreign_config"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "vp_cc1101_spi_strobe(spi, VP_CC1101_STROBE_SRES)", "vp_cc1101_spi_strobe(spi, VP_CC1101_STROBE_SNOP)",
     "the module gets a NOP where the hardware reset belongs: a configuration left by another program survives"),
    ("hal-reset-not-proven", ("sim", "ext_sres_ignored"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "|| (value != VP_CC1101_IOCFG0_RESET)", "",
     "the reset is assumed, not verified: a module that kept a foreign configuration is accepted"),
    ("hal-version-unchecked", ("sim", "ext_wrong_version"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "    ok = ok && vp_cc1101_version_valid(seen);\n", "",
     "any device that answers on the bus is reset, written to and used as a radio"),
    ("hal-other-cs-not-held", ("sim", "ext_pc3"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "        furi_hal_gpio_write(wiring->other_cs, true);\n", "",
     "on the PC3 wiring the PA4 chip select is left low: two chips are selected at once"),
    ("hal-exti-left-bound", ("sim", "ext_pa4"), "law_enforcement_sniffer/platform/vp_cc1101_spi.c", "    furi_hal_gpio_remove_int_callback(&gpio_ext_pb2);\n", "",
     "the GDO0 interrupt stays bound after the self-test (it would fire for the whole run and outlive the app)"),
    ("hal-exti-left-bound-static", "contracts", "law_enforcement_sniffer/platform/vp_cc1101_spi.c", "    furi_hal_gpio_remove_int_callback(&gpio_ext_pb2);\n", "",
     "the same defect seen by the source contracts"),
    ("hal-no-power-down", ("sim", "ext_pa4"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "            ext_power_down(hal.spi);\n            const Wiring wiring", "            const Wiring wiring",
     "the module is left awake (and drawing current) when the app exits"),
    ("hal-rssi-state-unchecked", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c",
     " ||\n       (vp_cc1101_status_state(status) != VpCc1101StateRx)) {", ") {", "a module that went away reads as -74 dBm (raw 0) and raises alerts"),
    ("hal-error-logged-every-time", ("sim", "ext_dies_mid_run"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "    if(hal.failures == 1U) {", "    if(true) {",
     "every failed access of a lost module is logged (hundreds of lines per second)"),
    ("hal-pc3-driven", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c", "    memset(&hal, 0, sizeof(hal));\n    uint8_t version = 0U;",
     "    memset(&hal, 0, sizeof(hal));\n    furi_hal_gpio_init_simple(&gpio_ext_pc3, GpioModeOutputPushPull);\n    uint8_t version = 0U;",
     "PC3 (the E07 amplifier switch) is driven although it is not the chip select"),
    ("hal-pc3-driven-firmware", "cc1101", "law_enforcement_sniffer/platform/vp_radio_hal.c", "    memset(&hal, 0, sizeof(hal));\n    uint8_t version = 0U;",
     "    memset(&hal, 0, sizeof(hal));\n    furi_hal_gpio_init_simple(&gpio_ext_pc3, GpioModeOutputPushPull);\n    uint8_t version = 0U;",
     "the same defect seen by the comparison with the firmware's pin usage"),
    ("hal-second-init", "contracts", "law_enforcement_sniffer/workers/vp_radio_worker.c", "    const bool dev_board = vp_radio_hal_init(app, probe) == VpRadioExternal;\n",
     "    (void)vp_radio_hal_init(app, probe);\n    const bool dev_board = vp_radio_hal_init(app, probe) == VpRadioExternal;\n", "the radio is chosen twice"),
    ("antenna-row-says-status", "contracts", "law_enforcement_sniffer/core/vp_lang.c", 'X(VpStrRowAntenna, "Antena", "Antenna")',
     'X(VpStrRowAntenna, "Antena status", "Antenna")', "the word the owner excluded appears on the screen"),
    ("accordion-on-gui-stack", "stack", "law_enforcement_sniffer/ui/vp_settings_draw.c", "void vp_settings_draw(Canvas* canvas, SettingsModel* model) {\n    char text[SETTINGS_TEXT_CHARS];", "void vp_settings_draw(Canvas* canvas, SettingsModel* model) {\n    char text[SETTINGS_TEXT_CHARS + sizeof(SettingsAccordion)];",
     "the About accordion (2.3 KB) is laid out on the 2 KB stack of the GUI thread"),
    ("about-bio-dropped", "logic", "law_enforcement_sniffer/core/vp_about.c", "    about_push(b, AboutBlockBody, ABOUT_BIO);\n", "",
     "the biography is not shown"),
    ("author-name-is-site", "logic", "law_enforcement_sniffer/core/vp_about.c", "    if(ABOUT_AUTHOR_NAME[0] != '\\0') about_push(b, AboutBlockContact, ABOUT_AUTHOR_NAME);", "    if(ABOUT_AUTHOR_NAME[0] != '\\0') about_push(b, AboutBlockContact, ABOUT_SITE);",
     "the accordion carries the site where the author's name belongs"),
    ("date-min-year-dropped", "logic", "law_enforcement_sniffer/core/vp_datetime.c", "if(dt->year < REPORT_MIN_VALID_YEAR || dt->year > 2099U) return false;", "if(dt->year > 2099U) return false;", "an unset clock (year 2000) is written as a real date in the session log and its file name"),
    # ---- Crash diagnostics and safe mode ----
    ("diag-radio-quarantine-ignored", ("sim", "diag_crash_radio_probe"), "law_enforcement_sniffer/workers/vp_radio_worker.c", " && !vp_diag_quarantined(VpOpRadioProbe);", ";", "the external CC1101 is probed again after a crash in its probe"),
    ("diag-siren-quarantine-ignored", ("sim", "diag_crash_siren"), "law_enforcement_sniffer/platform/vp_sound.c", "    if(vp_diag_quarantined(VpOpSiren) && (kind != VpSoundConfirm)) {", "    if(false && (kind != VpSoundConfirm)) {", "the speaker is driven again after a crash while it was driven"),
    ("diag-boot-not-left", ("sim", "diag_clean_run"), "law_enforcement_sniffer/app/vp_app.c", "    vp_diag_leave(VpOpBoot); // the start-up is over: from here the operations enter and leave on their own\n", "", "the start is never left: the next run reports a crash that did not happen"),
    ("diag-close-not-clean", ("sim", "diag_clean_run"), "law_enforcement_sniffer/platform/vp_diag.c", "    diag.crumb.active = 0U; // a clean end: the next start finds nothing in flight\n", "", "a clean exit leaves the exit 'in flight'"),
    ("diag-siren-not-left", ("sim", "diag_live_siren"), "law_enforcement_sniffer/platform/vp_sound.c", "    if(sound_is_recorded(sound->kind)) vp_diag_leave(VpOpSiren);\n", "", "the siren stays 'in flight' after the sound ended"),
    ("diag-crash-not-counted", "logic", "law_enforcement_sniffer/core/vp_safemode.c", "    if(previous.crashes < VP_CRASH_COUNT_MAX) previous.crashes++;\n", "", "a recovered crash is not counted"),
    ("diag-quarantine-dropped", "logic", "law_enforcement_sniffer/core/vp_safemode.c", "(previous.quarantine | (died_in & VP_OP_QUARANTINABLE))", "(previous.quarantine)", "a crash does not switch the feature off"),
    ("diag-boot-quarantinable", "logic", "law_enforcement_sniffer/core/vp_safemode.h", "#define VP_OP_QUARANTINABLE ((uint8_t)(VpOpRadioProbe | VpOpSiren | VpOpLog))", "#define VP_OP_QUARANTINABLE ((uint8_t)(VpOpBoot | VpOpRadioProbe | VpOpSiren | VpOpLog))", "a crash in the start would switch off a feature that does not exist"),
    ("diag-radio-switch-ignored", "contracts", "law_enforcement_sniffer/workers/vp_radio_worker.c", "(VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && !vp_diag_quarantined", "!vp_diag_quarantined", "the build switch is not part of the decision to probe the module"),
    ("diag-mutex-nests-state-lock", "contracts", "law_enforcement_sniffer/platform/vp_diag.c", "    furi_mutex_acquire(diag.lock, FuriWaitForever);\n    diag.crumb.active = 0U;", "    furi_mutex_acquire(diag.lock, FuriWaitForever);\n    furi_mutex_acquire(state_lock, FuriWaitForever);\n    diag.crumb.active = 0U;", "the diagnostics mutex is no longer a leaf"),
    # ---- The rows of the settings list (a pointer to a row dies when the list grows) ----
    ("settings-lock-not-released", ("sim", "settings_view"), "law_enforcement_sniffer/ui/vp_view_settings.c", "    view_commit_model(app->settings_view, changed);\n}",
     "}", "the tick takes the model lock of the settings view and never gives it back: the GUI thread waits for ever and the screen freezes"),
    ("settings-lock-not-released-source", "fwfacts", "law_enforcement_sniffer/ui/vp_view_settings.c", "    view_commit_model(app->settings_view, changed);\n}",
     "}", "the same defect, seen in the source: a view_get_model() without its view_commit_model() in the same function"),
    ("settings-state-read-under-lock", "fwfacts", "law_enforcement_sniffer/ui/vp_view_settings.c", "    SettingsModel* model = view_get_model(app->settings_view);\n    // A language picked and not applied",
     "    SettingsModel* model = view_get_model(app->settings_view);\n    (void)vp_state_is_running(app);\n    // A language picked and not applied", "the shared state is read while the model lock of the view is held (the state is read first, the model after)"),
    ("settings-draw-reads-state", "fwfacts", "law_enforcement_sniffer/ui/vp_settings_draw.c", "    canvas_clear(canvas);\n    canvas_set_color(canvas, ColorBlack);\n    note_draw(", "    (void)vp_state_is_running(NULL);\n    canvas_clear(canvas);\n    canvas_set_color(canvas, ColorBlack);\n    note_draw(",
     "the draw callback of the settings screen reads the shared state (it draws from its model only; the firmware holds that lock already)"),
    ("settings-icons-transparent", "fwfacts", "law_enforcement_sniffer/ui/vp_settings_draw.c", "    canvas_draw_icon(canvas, ICON_X, top + CONTROL_DY, settings_row_icon(&model->values, item));\n",
     "    canvas_set_bitmap_mode(canvas, true);\n    canvas_draw_icon(canvas, ICON_X, top + CONTROL_DY, settings_row_icon(&model->values, item));\n", "the icons are drawn in the transparent bitmap mode: the simulator draws them solid, the device would not"),
    ("tune-before-check", "fwfacts", "law_enforcement_sniffer/platform/vp_radio.c", "    if(!vp_radio_hal_is_frequency_valid(app, freq)) return false;\n",
     "    (void)vp_radio_hal_set_frequency(app, freq);\n    if(!vp_radio_hal_is_frequency_valid(app, freq)) return false;\n", "the radio is tuned before the firmware's frequency check (a bad frequency would crash the device)"),
    ("rbox-below-u8g2-limit", ("sim", "settings_view"), "law_enforcement_sniffer/ui/vp_widgets.c", "#define SWITCH_R         4 // u8g2: 11 >= 2 * (4 + 1)\n",
     "#define SWITCH_R         6\n", "the switch is a rounded box smaller than 2 * (r + 1): u8g2 draws garbage on the device (the simulator's canvas reports it)"),
    # ---- The three modes in the order HYBRID, MONITOR_UL, PMR, no wrap, HYBRID at every start ----
    ("mode-right-wraps", "logic", "law_enforcement_sniffer/core/vp_channels.c", "    return (m + 1U < (uint32_t)ModeCount) ? (AppMode)(m + 1U) : mode; // the last mode stays\n",
     "    return (AppMode)((m + 1U) % (uint32_t)ModeCount);\n", "DOWN on the last mode goes back to HYBRID (the wrap the owner asked to remove)"),
    ("mode-left-wraps", "logic", "law_enforcement_sniffer/core/vp_channels.c", "    return (m > 0U) ? (AppMode)(m - 1U) : mode; // the first mode stays\n", "    return (AppMode)((m + (uint32_t)ModeCount - 1U) % (uint32_t)ModeCount);\n", "UP on HYBRID jumps to PMR"),
    ("mode-right-wraps-sim", ("sim", "pmr_hybrid"), "law_enforcement_sniffer/core/vp_channels.c", "    return (m + 1U < (uint32_t)ModeCount) ? (AppMode)(m + 1U) : mode; // the last mode stays\n",
     "    return (AppMode)((m + 1U) % (uint32_t)ModeCount);\n", "the same wrap, seen on the radar: DOWN on PMR shows HYBRID"),
    ("mode-start-not-hybrid", ("sim", "pmr_hybrid"), "law_enforcement_sniffer/app/vp_app.c", "    app->mode = vp_prefs_start_mode(&app->prefs);", "    app->mode = ModeMonitorUl;",
     "the app starts in MONITOR_UL instead of HYBRID"),
    ("mode-order-changed", "logic", "law_enforcement_sniffer/core/vp_channels.h", "    ModeHybrid = 0, // the saved uplinks and PMR446 in turns. The mode of the first start\n    ModeMonitorUl, // \"Tetra\": watch the saved uplinks, alert on activity\n",
     "    ModeMonitorUl = 0, // \"Tetra\": watch the saved uplinks, alert on activity\n    ModeHybrid, // the saved uplinks and PMR446 in turns. The mode of the first start\n", "the old order (Tetra, Hybrid, PMR) is back"),
    # ---- A start without a usable uplink list runs the discovery by itself, a start with one does not ----
    ("start-no-auto-discovery", ("sim", "fresh_start"), "law_enforcement_sniffer/app/vp_app.c", "    app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;\n", "    app->calibrate_request = CalibrateQuick;\n", "the first start on a card without a list finds no station until the owner knows about BACK long"),
    ("start-discovery-with-list", ("sim", "existing_list"), "law_enforcement_sniffer/app/vp_app.c", "    app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;\n", "    app->calibrate_request = CalibrateFull;\n", "every start runs the 16 s discovery, also with a saved list"),
    # ---- The radio is announced ready only after the radio's start-up probe is over and recorded (the GPS waits for it) ----
    ("radio-ready-early", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c", "    app->ext_chip_version = version;\n", "    app->ext_chip_version = version;\n    app->radio_ready = true;\n", "the GPS may start while the radio's start-up probe is still open (the defect of 0.9.x, then for the motion probe)"),
    # ---- The resting level of a channel, the Debug trace row ----
    ("baseline-ignored", "logic", "law_enforcement_sniffer/core/vp_detect.c", "    return (own > band_high_dbm) ? own : band_high_dbm;\n", "    return band_high_dbm;\n", "a source that is always there on a channel alerts for ever (the false TETRA alerts measured on the device)"),
    ("baseline-never-adopts", "logic", "law_enforcement_sniffer/core/vp_detect.c", "    } else if(vp_ticks_elapsed(now, state->steady_since, adopt_ticks)) {", "    } else if(false) {", "a carrier that appears later and never changes alerts for ever"),
    ("baseline-adopts-strong", "logic", "law_enforcement_sniffer/core/vp_detect.c", "    if(state->baseline_dbm > BASELINE_MAX_DBM) state->baseline_dbm = BASELINE_MAX_DBM;\n", "", "a strong steady signal (a handset lying next to the Flipper) is adopted as background and stops alerting"),
    ("baseline-first-window-not-background", "logic", "law_enforcement_sniffer/core/vp_detect.c", "        state->baseline_dbm = (int8_t)((peak > band_high_dbm + BASELINE_FIRST_SPAN_DB) ? neutral : capped);\n", "        state->baseline_dbm = (int8_t)neutral;\n", "what is on a channel when monitoring starts is not taken as its background: the hump alerts at every start"),
    # ---- The run trace on the card (flight recorder) ----
    ("trace-control-char-kept", "logic", "law_enforcement_sniffer/core/vp_trace.c", "out[length++] = (value < 0x20U || value == 0x7FU) ? '?' : (char)value;", "out[length++] = (char)value;", "a control character in a stage text splits one trace line into two"),
    ("trace-cut-not-marked", "logic", "law_enforcement_sniffer/core/vp_trace.c", "    if(cut) out[length - 1U] = '~';\n", "", "a text that was cut looks complete"),
    ("trace-limit-ignored", "logic", "law_enforcement_sniffer/core/vp_trace.c", "    if(trace->lines >= VP_TRACE_MAX_LINES) return 0U;\n", "", "a run that goes on for days fills the card with trace lines"),
    ("trace-line-too-long", "logic", "law_enforcement_sniffer/core/vp_trace.c", "const size_t room = VP_TRACE_LINE_MAX - 2U;", "const size_t room = VP_TRACE_LINE_MAX;", "a long text overruns the line buffer by the newline and the NUL"),
    ("trace-not-flushed", ("sim", "trace_clean_run"), "law_enforcement_sniffer/platform/vp_diag.c", "if(storage_file_write(diag.trace_file, line, length) != length || !storage_file_sync(diag.trace_file)) {", "if(storage_file_write(diag.trace_file, line, length) != length) {", "a line stays in the card's write buffer when the crash comes: the last stage is lost"),
    ("trace-stage-not-traced", ("sim", "trace_clean_run"), "law_enforcement_sniffer/platform/vp_diag.c", "    trace_line(text);\n    furi_mutex_release(diag.lock);\n}\n\nvoid vp_diag_log_stack(const char* place) {", "    furi_mutex_release(diag.lock);\n}\n\nvoid vp_diag_log_stack(const char* place) {", "the stage lines go to the serial log only: nothing reaches the card"),
    ("trace-crash-not-kept", ("sim", "trace_crash_run"), "law_enforcement_sniffer/platform/vp_diag.c", "kept = (storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH) == FSE_OK);", "kept = false;", "the trace of the run that died is overwritten by the new run before anybody can read it"),
    ("trace-clean-end-leaves-file", ("sim", "trace_rename_fails"), "law_enforcement_sniffer/platform/vp_diag.c", "        (void)storage_simply_remove(diag.trace_storage, TRACE_PATH);\n    }\n    trace_off(false);", "        (void)0;\n    }\n    trace_off(false);", "a clean run whose rename failed leaves a trace.txt: the next start reports a crash that did not happen"),
    ("trace-failed-trace-left", ("sim", "trace_unwritable"), "law_enforcement_sniffer/platform/vp_diag.c", "        if(discard) (void)storage_simply_remove(diag.trace_storage, TRACE_PATH);\n", "", "a trace that failed half way stays on the card and is taken for a crash"),
    ("trace-probe-stage-after-hardware", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c", "    VP_STAGE(\"RP3\", \"before the first SPI read (VERSION)\");\n    bool ok = vp_cc1101_spi_read(wiring->spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION), &seen, NULL);\n", "    bool ok = vp_cc1101_spi_read(wiring->spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION), &seen, NULL);\n    VP_STAGE(\"RP3\", \"before the first SPI read (VERSION)\");\n", "the stage line comes after the hardware access it should announce: a crash in the access leaves the line before it as the last one"),
    ("hal-tune-after-failed-idle", ("sim", "ext_bus_flapping"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "    if(external && !hal.chip_idle) return 0U;\n", "", "the chip is tuned while it may still be receiving after a failed idle: a window measures the wrong channel"),
    ("hal-flush-after-failed-idle", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c", "    if(!hal.chip_idle) return; // SFRX is only allowed in IDLE (or after an overflow): see vp_radio_hal_set_frequency()\n", "", "SFRX is sent to a chip that is still receiving"),
    # ---- The 5 V of the header, GDO2 in receive, the failover to the internal chip ----
    ("hal-no-5v", ("sim", "ext_needs_5v"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "        ext_power_on(app);\n", "",
     "the 5 V of the header is not switched on before the probe: a module fed from pin 1 is never found"),
    ("hal-5v-left-on-absent", ("sim", "ext_absent"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "        ext_power_off(app); // nothing answered: the radio does not need the 5 V any more\n", "",
     "the 5 V switched on for the probe stays on although no module answered (the battery feeds the header for the whole run)"),
    ("hal-5v-left-on-exit", ("sim", "ext_needs_5v"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "        ext_power_off(app);\n        FURI_LOG_I(TAG, \"External CC1101 released", "        FURI_LOG_I(TAG, \"External CC1101 released",
     "the 5 V stays on after the app ended"),
    ("hal-5v-foreign-switched-off", ("sim", "ext_power_already_on"), "law_enforcement_sniffer/platform/vp_power.c", "        power->ours = vp_power_switch_is_ours(power_is_otg_enabled(service), furi_hal_power_is_otg_enabled());\n", "        power->ours = true;\n",
     "the app switches off a 5 V that the owner (or another app) had switched on"),
    ("hal-5v-rail-ignored", ("sim", "ext_power_already_on"), "law_enforcement_sniffer/platform/vp_power.c", "        power->ours = vp_power_switch_is_ours(power_is_otg_enabled(service), furi_hal_power_is_otg_enabled());\n", "        power->ours = !power_is_otg_enabled(service);\n",
     "a 5 V that a program switched on in the charger directly (the rail is on, the service knows nothing) is taken over and switched off"),
    ("power-rule-rail-ignored", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "return !requested && !rail_on;", "return !requested;",
     "the pure rule ignores the rail itself"),
    ("hal-gdo2-floating", ("sim", "ext_pa4"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)",
     "vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HIGH_Z)", "GDO2 is left in high impedance while receiving : a module that switches its RF path with it sees an undefined level"),
    ("hal-gdo2-floating-static", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c", "vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)",
     "vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HIGH_Z)", "the same defect seen by the source contracts"),
    ("failover-never", ("sim", "ext_lost_fails_over"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "        if(worker_fail_over(app)) continue;\n", "",
     "a module lost for good is never replaced: the app measures nothing for the rest of the run"),
    ("failover-idle-proves-life", ("sim", "ext_lost_fails_over"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "    if(!hal.chip_idle) ext_failed(\"IDLE\"); // a success is no proof of life (ext_alive)\n",
     "    if(hal.chip_idle) {\n        ext_alive();\n    } else {\n        ext_failed(\"IDLE\");\n    }\n",
     "an IDLE answer counts as a sign of life: a module without power answers zeros, reads 'ready, IDLE', and is never declared lost"),
    ("failover-first-failure", ("sim", "ext_dies_mid_run"), "law_enforcement_sniffer/core/vp_cc1101.c", "    return (failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks);\n",
     "    (void)now_tick;\n    (void)last_ok_tick;\n    (void)lost_ticks;\n    return failed_in_row >= min_failures;\n", "a module that is silent for a moment (a contact on the road) is dropped at once"),
    ("failover-time-only", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "    return (failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks);\n",
     "    (void)failed_in_row;\n    (void)min_failures;\n    return (uint32_t)(now_tick - last_ok_tick) >= lost_ticks;\n", "the module is declared lost by the clock alone, without one failed access"),
    ("failover-not-wrap-safe", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "((uint32_t)(now_tick - last_ok_tick) >= lost_ticks)", "(now_tick >= last_ok_tick + lost_ticks)",
     "the loss rule compares ticks without a wrap-safe subtraction"),
    ("failover-no-recalibration", ("sim", "ext_lost_fails_over"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "    worker_requeue_calibration(app, CalibrateQuick);\n    return true;\n", "    return true;\n",
     "the internal chip measures with the noise floor of the external antenna (no calibration after the failover)"),
    ("failover-5v-left-on", ("sim", "ext_lost_fails_over"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "    wiring_release(&wiring); // no power-down strobe: the chip does not answer\n    ext_power_off(app);\n", "    wiring_release(&wiring); // no power-down strobe: the chip does not answer\n",
     "the 5 V of a lost module stays on"),
    # ---- Safe mode from the settings ----
    ("safe-mode-row-does-nothing", ("sim", "safe_mode_reset"), "law_enforcement_sniffer/ui/vp_view_settings.c", "        vp_diag_clear_safe_mode(); // the breadcrumb is written here, in the main thread\n",
     "", "the Safe mode row shows Off but the switched-off features stay off at the next start"),
    ("safe-mode-clear-keeps-quarantine", "logic", "law_enforcement_sniffer/core/vp_safemode.c", "    crumb.quarantine = 0U;\n    crumb.last_crash = 0U;\n", "    crumb.last_crash = 0U;\n",
     "clearing safe mode keeps the features switched off"),
    ("siren-dead-export", "arch", "law_enforcement_sniffer/core/vp_detect.c", "bool vp_signal_is_extreme(int32_t peak_dbm) {",
     "bool vp_unused_export(void) {\n    return true;\n}\n\nbool vp_signal_is_extreme(int32_t peak_dbm) {", "an exported function that no header declares and nobody calls"),
    # ---- The two languages, settings.cfg, the build stamp ----
    ("lang-default-ro", "logic", "law_enforcement_sniffer/core/vp_lang.h", "#define VP_LANGUAGE_DEFAULT VpLanguageEn", "#define VP_LANGUAGE_DEFAULT VpLanguageRo",
     "the first start speaks Romanian (English is the default)"),
    ("lang-default-ro-sim", ("sim", "lang_first_start_en"), "law_enforcement_sniffer/core/vp_lang.h", "#define VP_LANGUAGE_DEFAULT VpLanguageEn", "#define VP_LANGUAGE_DEFAULT VpLanguageRo",
     "the first start speaks Romanian (simulation)"),
    ("lang-en-not-title-case", "logic", "law_enforcement_sniffer/core/vp_lang.c", 'X(VpStrRowStealth, "Mod discret", "Stealth Mode")', 'X(VpStrRowStealth, "Mod discret", "Stealth mode")',
     "an English label of the settings list is not in Title Case"),
    ("lang-column-copied", "logic", "law_enforcement_sniffer/core/vp_lang.c", 'X(VpStrRowNoiseDl, "Fond DL", "Noise DL")', 'X(VpStrRowNoiseDl, "Noise DL", "Noise DL")',
     "a Romanian cell holds the English text"),
    ("lang-label-too-wide", ("sim", "lang_settings_fit"), "law_enforcement_sniffer/core/vp_lang.c", 'X(VpStrRowCalibrateFull, "Calibrare completa", "Full Calibration")',
     'X(VpStrRowCalibrateFull, "Calibrare completa a tuturor statiilor din banda", "Full Calibration")', "a Romanian label is wider than the screen (it would run under its control or off the screen)"),
    ("lang-label-wrong-language", ("sim", "lang_settings_fit"), "law_enforcement_sniffer/ui/vp_settings_draw.c", "vp_settings_label(item, model->values.language));",
     "vp_settings_label(item, VpLanguageEn));", "the settings screen draws its labels in English while the language of the screens is Romanian"),
    ("lang-switch-not-saved", ("sim", "lang_switch_persist"), "law_enforcement_sniffer/platform/vp_state.c",
     "        app->prefs.language = language;\n        app->prefs_save_request = true;\n", "        app->prefs.language = language;\n",
     "the chosen language is not written to settings.cfg: the next start forgets it"),
    ("lang-ui-literal", "contracts", "law_enforcement_sniffer/ui/vp_radar_draw.c", 'snprintf(text, cap, "--- (%s)", vp_str(snap->language, VpStrRadarNoUplinks));',
     'snprintf(text, cap, "--- (no uplinks)");', "a view writes an English word of its own: the Romanian screen shows it"),
    ("prefs-saved-after-exit-test", "contracts", "law_enforcement_sniffer/workers/vp_radio_worker.c",
     "        if(snap.save_prefs) (void)vp_storage_save_prefs(&snap.prefs); // before the exit test: a choice made just before Back is kept\n",
     "",
     "a choice made in the settings is never written to settings.cfg by the radio worker"),
    ("prefs-magic-ignored", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "        if(equals(line, length, \"vps1\")) { // the magic line (wherever it is, in any case)",
     "        if(false) { // the magic line (wherever it is, in any case)", "a file with the magic line alone is not taken for a settings file"),
    ("prefs-tmp-not-recovered", ("sim", "prefs_damaged"), "law_enforcement_sniffer/platform/vp_storage.c", "    if(!ok && storage_common_exists(storage, PREFS_TEMP_PATH)) {",
     "    if(false) {", "a save cut between the delete and the rename loses the language: the complete temporary copy is not read"),
    ("version-without-stamp", "contracts", "law_enforcement_sniffer/ui/vp_view_settings.c", "&accordion->info, APP_VERSION_FULL, APP_BUILD_STAMP,", "&accordion->info, APP_VERSION, APP_BUILD_STAMP,",
     "the About accordion shows the release without its build stamp"),
    # ---- The Custom (WAV) sound ----
    ("telemetry-wraps", "logic", "law_enforcement_sniffer/core/vp_telemetry.c",
     "    if(*counter < UINT16_MAX) (*counter)++; // saturates: a counter never wraps back to a small number\n",
     "    (*counter)++; // saturates: a counter never wraps back to a small number\n",
     "a counter that reaches 65535 goes back to 0"),
    ("telemetry-last-hit-frequency", "logic", "law_enforcement_sniffer/core/vp_telemetry.c",
     "    telemetry->last_hit_freq_hz = freq_hz;\n",
     "",
     "the LAST bar shows the frequency of an older event"),
    ("telemetry-thousands", "logic", "law_enforcement_sniffer/core/vp_telemetry.c",
     "    const bool thousands = (count > 999U);\n",
     "    const bool thousands = (count > 1000U);\n",
     "the count 1000 does not read 1k and no longer fits its pill"),
    ("telemetry-never-cools", "logic", "law_enforcement_sniffer/core/vp_telemetry.c",
     "    return !vp_ticks_elapsed(now, telemetry->last_hit_tick, hot_ticks);\n",
     "    return true;\n",
     "the LAST bar stays inverted for ever after a hit"),
    ("settings-nav-wrap-up", "logic", "law_enforcement_sniffer/core/vp_settings_nav.c", "    if(!wrap) return nav_show_row(g, *pos, top);\n    *pos = g->count - 1U;\n", "    if(!wrap) return nav_show_row(g, *pos, top);\n    *pos = 0U;\n",
     "UP on the first row does not go to the last one"),
    ("settings-nav-window", "logic", "law_enforcement_sniffer/core/vp_settings_nav.c", "    if(row + SETTINGS_ROW_H > top + SETTINGS_WINDOW_H) top = row + SETTINGS_ROW_H - SETTINGS_WINDOW_H;\n", "    if(row + SETTINGS_ROW_H > top + SETTINGS_WINDOW_H) top = row;\n",
     "the window jumps a whole screen instead of following the selection a row at a time"),
    ("telemetry-not-recorded", ("sim", "radar_telemetry"), "law_enforcement_sniffer/platform/vp_state.c",
     "        (void)vp_telemetry_record(&app->telemetry, band, freq_hz, rssi_dbm, now);\n",
     "",
     "the counters of the radar and its LAST bar never move"),
    # ---- The continuous carrier watchdog ----
    ("watchdog-mute-inclusive", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "(watchdog_age(now, entry->first_seen_tick) > spans->mute_after_ticks)",
     "(watchdog_age(now, entry->first_seen_tick) >= spans->mute_after_ticks)",
     "a carrier is muted at exactly 12 s instead of after them"),
    ("watchdog-release-inclusive", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "        } else if(absent > spans->release_ticks) {\n",
     "        } else if(absent >= spans->release_ticks) {\n",
     "a muted carrier is released after exactly 3 s instead of after more than 3 s"),
    ("watchdog-continuity-exclusive", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "            if(absent >= spans->continuity_ticks) memset(entry, 0, sizeof(*entry)); // the run is over\n",
     "            if(absent > spans->continuity_ticks) memset(entry, 0, sizeof(*entry)); // the run is over\n",
     "an absence of exactly 1.5 s does not end the run"),
    ("watchdog-absence-kept", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "            if(absent >= spans->continuity_ticks) memset(entry, 0, sizeof(*entry)); // the run is over\n",
     "            (void)absent; // the run is over\n",
     "no absence ever ends a run: a carrier that comes and goes is muted"),
    ("watchdog-heartbeat-off", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "    if(watchdog_age(now, watchdog->last_visit_tick) > spans->release_ticks) {\n",
     "    if(false) {\n",
     "a stop of the whole scan (a calibration) releases nothing"),
    ("watchdog-heartbeat-unrecorded", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "    watchdog->last_visit_tick = now;\n",
     "",
     "the heartbeat of the scan is never recorded: every window looks like the end of a long stop"),
    ("watchdog-not-wrap-safe", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "    return now - then;\n",
     "    return (now > then) ? (now - then) : 0U;\n",
     "the ages stop being right when the tick counter wraps"),
    ("watchdog-never-muted", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "    verdict.muted = entry->is_muted;\n    return verdict;\n",
     "    verdict.muted = false;\n    return verdict;\n",
     "the carrier is marked muted but its windows are still taken for detections"),
    ("watchdog-first-seen-lost", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "            entry->first_seen_tick = now;\n",
     "            entry->first_seen_tick = 0U;\n",
     "a new entry does not remember when its run began"),
    ("watchdog-evicts-muted", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "        if(muted_and_there) continue;\n",
     "",
     "a full table gives up a muted carrier that is still there for a new one"),
    ("watchdog-literal-gap", "logic", "law_enforcement_sniffer/core/vp_watchdog.c",
     "    entry->last_seen_tick = now;\n    if(!entry->is_muted && (watchdog_age(now, entry->first_seen_tick)",
     "    if(!entry->is_muted && (watchdog_age(now, entry->last_seen_tick) >= spans->continuity_ticks)) entry->first_seen_tick = now;\n    entry->last_seen_tick = now;\n    if(!entry->is_muted && (watchdog_age(now, entry->first_seen_tick)",
     "the time between two windows counts as an absence: with a rotation longer than 1.5 s no carrier is ever muted"),
    ("watchdog-spans-inverted", "logic", "law_enforcement_sniffer/core/vp_config.h",
     "#define WATCHDOG_RELEASE_MS    3000U",
     "#define WATCHDOG_RELEASE_MS    1000U",
     "the release span is shorter than the continuity span (the _Static_assert must stop the build)"),
    ("watchdog-mute-too-early", "logic", "law_enforcement_sniffer/core/vp_config.h",
     "#define WATCHDOG_MUTE_AFTER_MS 12000U",
     "#define WATCHDOG_MUTE_AFTER_MS 4000U",
     "a carrier is muted before its first re-alert (the _Static_assert must stop the build)"),
    ("watchdog-gate-alert", ("sim", "carrier_watchdog"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "const bool above = !worker_watchdog_muted(app, look, state, there && (was_active || muted), now, peak) && there;",
     "(void)worker_watchdog_muted(app, look, state, there && (was_active || muted), now, peak);\n            const bool above = there;", "a muted carrier still reaches the alerts (LED, vibration, banner) and the radar's events"),
    ("watchdog-verdict-ignored", "contracts", "law_enforcement_sniffer/workers/vp_radio_worker.c",
     "    return verdict.muted;\n",
     "    return false;\n",
     "the worker does not act on the verdict of the watchdog"),
    # ---- The session log (core/vp_csvlog.c, platform/vp_csvlog_file.c, workers/vp_radio_log.c) ----
    ("log-comma-not-quoted", "logic", "law_enforcement_sniffer/core/vp_csvlog.c", "        if((*c == ',') || (*c == '\"') || (*c == '\\r') || (*c == '\\n')) quoted = true;",
     "        if((*c == '\"') || (*c == '\\r') || (*c == '\\n')) quoted = true;", "a detail with a comma is not quoted: it splits into two columns"),
    ("log-quote-not-doubled", "logic", "law_enforcement_sniffer/core/vp_csvlog.c", "        const size_t need = (quoted && (*c == '\"')) ? 2U : 1U;", "        const size_t need = 1U;",
     "a double quote inside a quoted field is not doubled: the field ends there"),
    ("log-margin-reversed", "logic", "law_enforcement_sniffer/core/vp_csvlog.c", "const int64_t margin = (int64_t)row->rssi_dbm - (int64_t)row->threshold_dbm;",
     "const int64_t margin = (int64_t)row->threshold_dbm - (int64_t)row->rssi_dbm;", "the margin is the threshold minus the level: every alert reads below its threshold"),
    ("log-date-without-clock", "logic", "law_enforcement_sniffer/core/vp_csvlog.c", "    if(row->has_time && vp_datetime_valid(&row->when)) {", "    if(row->has_time) {",
     "a clock that was never set (2000-01-01) is written as the date of the line"),
    ("log-mhz-short", "logic", "law_enforcement_sniffer/core/vp_csvlog.c", '"%" PRIu32 ".%06" PRIu32, hz / 1000000U, hz % 1000000U', '"%" PRIu32 ".%" PRIu32, hz / 1000000U, hz % 1000000U',
     "the frequency loses its leading zeros: 381.012500 MHz reads 381.12500"),
    ("log-header-ro-in-en", "logic", "law_enforcement_sniffer/core/vp_csvlog.c", '"Date", "Time", "Uptime_s", "Event",', '"Date", "Time", "Uptime_s", "Eveniment",',
     "the English header names a column in Romanian"),
    ("log-no-bom", ("sim", "csvlog_session"), "law_enforcement_sniffer/platform/vp_csvlog_file.c", "static const char bom[] = CSVLOG_BOM;",
     "static const char bom[] = \"\";", "the file has no byte order mark: a spreadsheet shows the Romanian letters as garbage"),
    ("log-overwrites", "contracts", "law_enforcement_sniffer/platform/vp_csvlog_file.c", "if(!vp_data_file_open(storage, file, path, FSOM_CREATE_NEW, REPORT_DIR)) return false; // never another file",
     "if(!vp_data_file_open(storage, file, path, FSOM_CREATE_ALWAYS, REPORT_DIR)) return false; // never another file", "the first write may replace an existing file"),
    ("log-name-not-free", ("sim", "csvlog_names"), "law_enforcement_sniffer/platform/vp_csvlog_file.c", "        if(!storage_common_exists(storage, path)) return true;", "        if(true) return true;",
     "the name of the session is taken although a file has it: the log is never written"),
    ("log-half-line-kept", ("sim", "csvlog_card_failures"), "law_enforcement_sniffer/platform/vp_csvlog_file.c",
     "        if(!storage_file_seek(file, log->bytes, true) || !storage_file_truncate(file)) {\n            storage_file_close(file);\n            return false;\n        }",
     "        (void)0;", "the tail of a write cut short stays in the file: the next line starts in the middle of a half line"),
    ("log-half-line-not-cut-at-once", ("sim", "csvlog_card_failures"), "law_enforcement_sniffer/platform/vp_csvlog_file.c",
     "            if(storage_file_seek(file, log->bytes, true)) (void)storage_file_truncate(file);\n", "",
     "a write cut short is not cut back at once: the half line stays until the next write"),
    ("log-lost-not-counted", ("sim", "csvlog_card_failures"), "law_enforcement_sniffer/platform/vp_csvlog_file.c", "        log->lost += log->waiting;\n", "",
     "the lines the card refused are not counted: the last line says nothing was lost"),
    ("log-never-flushed", ("sim", "csvlog_session"), "law_enforcement_sniffer/platform/vp_csvlog_file.c", "furi_ms_to_ticks(CSVLOG_FLUSH_MS)", "furi_ms_to_ticks(600000U)",
     "the waiting lines reach the card only when the buffer is full or the app leaves: a crash loses the whole session"),
    ("log-switch-ignored", ("sim", "csvlog_toggle"), "law_enforcement_sniffer/workers/vp_radio_log.c", "    on = on && !vp_diag_quarantined(VpOpLog);",
     "    on = !vp_diag_quarantined(VpOpLog);", "the log is written while the CSV Log row says Off"),
    ("log-quarantine-ignored", ("sim", "diag_crash_log"), "law_enforcement_sniffer/workers/vp_radio_log.c", "    on = on && !vp_diag_quarantined(VpOpLog);",
     "    on = on && true;", "the log is written again after a run died inside one of its writes"),
    ("log-write-not-recorded", ("sim", "diag_live_log"), "law_enforcement_sniffer/platform/vp_csvlog_file.c",
     "    vp_diag_enter(VpOpLog); // a crash inside the write switches the log off for the next runs (platform/vp_diag.h)\n", "",
     "a write of the log is not on the breadcrumb: a crash inside it cannot switch the log off"),
    ("log-write-not-left", ("sim", "diag_live_log"), "law_enforcement_sniffer/platform/vp_csvlog_file.c", "    vp_diag_leave(VpOpLog);\n", "",
     "a write of the log stays 'in flight' after it ended: every clean run would look like a crash"),
    ("log-end-missing", ("sim", "csvlog_session"), "law_enforcement_sniffer/workers/vp_radio_worker.c",
     "    vp_radio_log_end(&app->session_log); // the last line of the session, then everything that waits is written\n", "",
     "the last line of the session is never written (and the lines that wait are lost)"),
    ("log-mute-keeps-activity", ("sim", "carrier_watchdog"), "law_enforcement_sniffer/workers/vp_radio_log.c", "    if((ended != NULL) && (ended->line == VpTxLineWritten)) {",
     "    if(false) {", "a muted carrier's transmission never ends in the log (the mute line has no duration, the totals do not match)"),
    # the next two guards are redundant at system level (the mute ends the activity, so the detector's own end finds none to write;
    # the app passes NULL for a clock that is not valid): equivalent in the simulation, held by the source contracts
    ("log-muted-windows-logged", "contracts", "law_enforcement_sniffer/workers/vp_radio_worker.c", "there && (was_active || muted), now, peak)",
     "there, now, peak)", "the watchdog learns from what nobody has confirmed: a motor that clicks for 12 s makes the scan deaf"),
    # one transmission = one alert (core/vp_txtrack.c)
    ("tx-hang-ignored", "logic", "law_enforcement_sniffer/core/vp_txtrack.c", "if(!s->active || !s->anchor_quiet || !vp_ticks_elapsed(now, s->last_seen_tick, spans->hang_ticks + spans->guard_ticks)) return false;",
     "if(!s->active || !s->anchor_quiet) return false;", "a transmission ends the moment its anchor is quiet (a TDMA gap or a DTX pause would end it and alert again)"),
    ("tx-guard-ignored", "logic", "law_enforcement_sniffer/core/vp_txtrack.c", "vp_ticks_elapsed(now, s->last_seen_tick, spans->hang_ticks + spans->guard_ticks)",
     "vp_ticks_elapsed(now, s->last_seen_tick, spans->hang_ticks)", "the end does not wait for the breath between two presses (a second alert, two ends in the report)"),
    ("tx-repeat-alerts", "logic", "law_enforcement_sniffer/core/vp_txtrack.c",
     'return (window->confirmed && window->repeat && anchor) ? VpTxRepeat : VpTxNone;',
     'return (window->confirmed && anchor) ? VpTxNew : VpTxNone;', "the detector's re-announcement of a held carrier is a new alert (one transmission, many alerts)"),
    ("tx-recenter-ignored", "logic", "law_enforcement_sniffer/core/vp_txtrack.c", "    if(louder && !anchor) {",
     "    if(false) {", "a stronger channel never becomes the centre (the banner stays on a neighbour)"),
    ("tx-mute-no-end", "logic", "law_enforcement_sniffer/core/vp_txtrack.c",
     'if((s == NULL) || !s->active || ((pick->freq != s->anchor_hz) && (pick->freq != s->center.freq))) return false;',
     '(void)now;\n    (void)ended;\n    return false;', 'a muted carrier does not end its transmission'),
    # every setting persistent, Auto Scan (core/vp_prefs.c, platform/vp_state.c, workers/vp_radio_worker.c)
    ("autoscan-period-wrong", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "{0U, 30U, 60U, 90U};", "{0U, 30U, 60U, 45U};",
     "the 90 m period of Auto Scan is 60"),
    ("prefs-range-ignored", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "    if((number < min) || (number > max)) return false;\n", "",
     "a sensitivity or a manual level out of its range is accepted from settings.cfg"),
    ("prefs-sync-off", ("sim", "settings_persist"), "law_enforcement_sniffer/platform/vp_state.c", "    if(!changed) return;\n    prefs->mode = app->mode;", "    return;\n    prefs->mode = app->mode;",
     "the mode, the levels, mute, stealth and the siren volume are not kept in settings.cfg"),
    ("autoscan-never-due", ("sim", "auto_scan"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "    if((period_ms == 0U) || ((uint32_t)(now - clock->since_tick) < furi_ms_to_ticks(period_ms))) return false;", "    if(true) return false;",
     "Auto Scan never starts a scan"),
    ("autoscan-clock-not-restarted", ("sim", "auto_scan"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "            auto_scan.since_tick = furi_get_tick(); // every calibration restarts the clocks of the automatic ones\n            auto_cal.since_tick = auto_scan.since_tick;\n", "",
     "a calibration does not restart the clock of Auto Scan (a scan right after a scan)"),
    ("tx-finish-noop", "logic", "law_enforcement_sniffer/core/vp_txtrack.c",
     'if((lane >= VpTxLaneCount) || !track->lane[lane].active) return false;',
     'return false;', 'the end of the session leaves a live transmission without its end'),
    ("log-fake-date-name", "contracts", "law_enforcement_sniffer/platform/vp_csvlog_file.c", "    if((start != NULL) && vp_datetime_valid(start)) {", "    if(start != NULL) {",
     "a log without a clock is named by the date the clock invents (2000-01-01)"),
    ("log-no-session-start-after-switch", ("sim", "csvlog_toggle"), "law_enforcement_sniffer/workers/vp_radio_log.c",
     "    const bool switched_on = on && !log->on; // the first pass with the log on, or the switch turned on again",
     "    const bool switched_on = on && !log->context_known;", "a log switched on during the session has no start line"),
    ("log-calibration-not-ticked", "contracts", "law_enforcement_sniffer/workers/vp_calibration.c",
     "    vp_radio_log_tick(&run->app->session_log); // a long calibration keeps the bound of CSVLOG_FLUSH_MS on the waiting lines\n", "",
     "the lines of a long calibration wait in RAM until it ends"),
    ("csvlog-default-off", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "    prefs->csv_log = true;\n", "    prefs->csv_log = false;\n", "the session log is off at the first start"),
    # ---- The run trace only when it is switched on ----
    ("trace-default-on", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "    prefs->debug_trace = false;\n", "    prefs->debug_trace = true;\n", "the debug trace is on at the first start"),
    ("debug-row-does-nothing", ("sim", "trace_debug_row"), "law_enforcement_sniffer/platform/vp_diag.c", "    } else if(!enabled && (diag.trace_file != NULL)) {", "    } else if(false) {",
     "the Debug Trace row shows Off and the trace goes on"),
    ("debug-row-not-kept", ("sim", "trace_debug_row"), "law_enforcement_sniffer/ui/vp_view_settings.c",
     "        vp_state_set_debug_trace(app, on); // kept in settings.cfg, Off by default (the trace costs RAM and card writes)\n", "",
     "the Debug Trace row is forgotten at the next start"),
    ("trace-started-after-first-stage", "contracts", "law_enforcement_sniffer/law_enforcement_sniffer.c",
     "    vp_diag_start_trace(prefs.debug_trace);\n    VP_BOOT(\"00\", \"entry\");\n", "    VP_BOOT(\"00\", \"entry\");\n    vp_diag_start_trace(prefs.debug_trace);\n",
     "the first stage of the start is not in the trace"),
    # ---- The GPS, the shared 5 V, the lock of the synthesizer, the heap ----
    ("gps-busy-retried-every-tick", ("sim", "gps_busy"), "law_enforcement_sniffer/app/vp_app.c", "        app->gps_moves_seen = moves;\n", "",
     "a USART held by another program is tried again at every tick (the expansion service is switched off and on ten times a second)"),
    ("gps-quick-toggle-lost", ("sim", "gps_busy"), "law_enforcement_sniffer/platform/vp_state.c", "    if(app->prefs.gps != on) app->gps_moves++;\n", "",
     "an Off and an On of the GPS between two ticks are lost: the row stays Busy although the USART is free"),
    ("gps-5v-kept", ("sim", "gps"), "law_enforcement_sniffer/workers/vp_gps.c", "    furi_stream_buffer_free(gps->rx);\n    vp_power_5v_release(&app->power5v);\n", "    furi_stream_buffer_free(gps->rx);\n",
     "switching the GPS off leaves its share of the 5 V taken (the rail stays on)"),
    ("gps-expansion-kept-off", ("sim", "gps"), "law_enforcement_sniffer/workers/vp_gps.c", "    furi_hal_serial_control_release(gps->serial);\n    expansion_enable(gps->expansion);\n", "    furi_hal_serial_control_release(gps->serial);\n",
     "the expansion service stays disabled after the GPS (expansion modules stop working until a reboot)"),
    ("gps-leaks", ("sim", "gps"), "law_enforcement_sniffer/workers/vp_gps.c", "    vp_power_5v_release(&app->power5v);\n    free(gps);\n    gps_reset_state(app, false);\n", "    vp_power_5v_release(&app->power5v);\n    gps_reset_state(app, false);\n",
     "the GPS block is not freed when it stops (the heap of the app grows at every Off)"),
    ("nmea-checksum-ignored", "logic", "law_enforcement_sniffer/core/vp_nmea.c", "    if(sum != (uint8_t)((high << 4) | low)) return VpNmeaBad;", "    (void)sum;",
     "a sentence with a wrong checksum (a byte lost on the wire) moves the position"),
    ("power-share-ignored", ("sim", "gps_shares_5v"), "law_enforcement_sniffer/platform/vp_power.c", "    if((power->users == 0U) && power->ours) {", "    if(power->ours) {",
     "the first user that lets the 5 V go switches it off under the other one (the GPS loses its power at the radio's failover)"),
    ("pll-lock-unchecked", ("sim", "ext_pll_no_lock"), "law_enforcement_sniffer/platform/vp_cc1101_spi.c", "    return (fscal1 == VP_CC1101_FSCAL1_NO_LOCK) ? VpCc1101LockNone : VpCc1101LockOk;", "    return VpCc1101LockOk;",
     "a channel the synthesizer did not lock on is measured (a false level, false alerts below 387 MHz)"),
    ("pll-no-retry", ("sim", "ext_pll_retry"), "law_enforcement_sniffer/platform/vp_cc1101_spi.c", "} while((fscal1 == VP_CC1101_FSCAL1_NO_LOCK) && (done < calibrations));", "} while((fscal1 == VP_CC1101_FSCAL1_NO_LOCK) && (done < 1U));",
     "a calibration that did not lock is not tried again: a window is given up that one more calibration would have saved"),
    ("untuned-peak-in-floor", "logic", "law_enforcement_sniffer/core/vp_detect.c", "        if(value == VP_PEAK_UNTUNED) continue;\n", "",
     "a window without a lock pulls the noise floor down to -128 dBm"),
    ("untuned-window-judged", ("sim", "ext_pll_lost_mid_activity"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "        if(heard->count == 0U) return; // nothing was measured (no PLL lock): the look keeps its state for the next tour\n",
     "        if(heard->count == 0U) memset(heard->level, INT8_MIN, sizeof(heard->level));\n", "an empty window (no lock) is judged as a quiet channel: an activity in progress ends, the resting level sinks"),
    # ---- The VCO core per band (TI), the fallback core, the lock of the internal chip ----
    ("vco-rule-430", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "    if(hz <= 481000000UL) return hz >= 430500000UL;\n", "    if(hz <= 481000000UL) return hz >= 387000000UL;\n",
     "the high VCO core is forced from 387 MHz on instead of TI's 430.5 MHz (the 390 - 395 MHz downlinks on the wrong core)"),
    ("vco-written-every-tune", ("sim", "vco_bands_internal"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "    if(hal.vco == want) return true;\n", "",
     "TEST0 / FSCAL2 are written at every tune, not only when the band changes"),
    ("vco-no-fallback", ("sim", "vco_fallback_internal"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "core < 2U; core++, high = !high", "core < 1U; core++, high = !high",
     "a channel that does not lock with TI's core is given up without trying the other core"),
    ("int-lock-unchecked", ("sim", "vco_fallback_internal"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "            if(selected) lock = vp_cc1101_spi_calibrate(spi, 0U);\n",
     "            if(selected) lock = VpCc1101LockOk;\n", "the internal chip's FSCAL1 is never read: an unlocked PMR channel is measured (a false level)"),
    ("int-blind-retries", ("sim", "vco_internal_blind"), "law_enforcement_sniffer/platform/vp_radio_hal.c", "        const bool selected = !hal.int_blind && vco_select(spi, high);",
     "        const bool selected = vco_select(spi, high);", "an internal chip whose registers do not answer is tried again at every tune (5 ms lost per window)"),
    ("mcsm0-autocal", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "0x18, 0x08,", "0x18, 0x18,",
     "the preset calibrates again on IDLE -> RX: the calibration the app checked is not the one it receives with"),
    ("preset-no-test2", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "0x2C, 0x81,", "0x2C, 0x88,", "TEST2 keeps its reset value: the ADC setting of the wide filter"),
    # ---- The GPS row locked without the dev board / in safe mode, the start that gives up after GPS_NMEA_WAIT_MS ----
    ("gps-unlocked-keys", "logic", "law_enforcement_sniffer/core/vp_settings_rows.c", "    if((which == SettingsItemGps) && values->gps_locked) return none;", "",
     "the keys of the locked GPS row still switch it"),
    ("gps-runs-without-board", ("sim", "gps_locked"), "law_enforcement_sniffer/app/vp_app.c", "app->prefs.gps && app->dev_board && app->app_running", "app->prefs.gps && app->app_running",
     "the GPS of settings.cfg starts without the dev board"),
    ("gps-runs-in-safe-mode", ("sim", "gps_safe_mode"), "law_enforcement_sniffer/app/vp_app.c", "    const bool safe_mode = vp_diag_safe_mode();", "    const bool safe_mode = false && vp_diag_safe_mode();",
     "the GPS runs in safe mode"),
    ("gps-no-auto-off", ("sim", "gps_silent_off"), "law_enforcement_sniffer/app/vp_app.c", "        if(mute) vp_state_set_gps(app, false);", "",
     "a silent module is stopped but its switch stays On (and settings.cfg keeps gps=on)"),
    ("gps-wait-long", ("sim", "gps_silent_off"), "law_enforcement_sniffer/app/vp_app.c", "furi_ms_to_ticks(GPS_NMEA_WAIT_MS)", "furi_ms_to_ticks(GPS_NMEA_WAIT_MS * 10U)",
     "a silent module keeps the USART, the thread and the RAM for 30 s"),
    ("gps-any-talker", ("sim", "gps_silent_off"), "law_enforcement_sniffer/workers/vp_gps.c", " || !vp_nmea_gnss_talker(&gps->reader)", "",
     "a GLONASS-only ($GL) talker counts as the GPS the app reads"),
    ("gps-note-always", ("sim", "gps"), "law_enforcement_sniffer/ui/vp_settings_draw.c", "        if((rows[at] == SettingsItemGps) && values->gps_locked) {", "        if(rows[at] == SettingsItemGps) {",
     "the note of the GPS row is drawn also when the row is usable (with the dev board)"),
    # ---- The disclaimer heads the settings list, the accordion without it ----
    ("head-not-first", ("sim", "settings_head"), "law_enforcement_sniffer/core/vp_settings_nav.c",
     "    uint32_t y = (blocks != NULL) ? ((uint32_t)blocks->head * SETTINGS_LINE_H) : 0U; // the head of the list", "    uint32_t y = 0U;",
     "the rows start at the top of the list: the first row is drawn over the disclaimer"),
    ("head-hidden-on-first-row", "logic", "law_enforcement_sniffer/core/vp_settings_nav.c", "    if(pos == 0U) return g->head_top;\n", "",
     "coming back to the first row leaves the disclaimer scrolled away"),
    ("disclaimer-in-accordion", "logic", "law_enforcement_sniffer/core/vp_about.c", "    about_facts(&b, language, info, version, stamp);",
     "    about_push(&b, AboutBlockBody, vp_str(language, VpStrDisclaimer));\n    about_facts(&b, language, info, version, stamp);",
     "the disclaimer is in the accordion again (it heads the settings list)"),
    ("lang-old-pack-kept", ("sim", "lang_packs"), "law_enforcement_sniffer/ui/vp_view_settings.c", "    vp_lang_store_free(old);\n", "",
     "a new language leaves the pack of the old one on the heap"),
    ("lang-pack-wrong-language", "logic", "law_enforcement_sniffer/core/vp_lang_pack.c", "if((pack == NULL) || (pack->language != language) ||", "if((pack == NULL) ||",
     "the screens of every pack language read the texts of the one pack loaded"),
    ("lang-row-wraps", "logic", "law_enforcement_sniffer/core/vp_settings_rows.c", "        if((action == SettingsActionLeft) && (at > 0U)) return", "        if(action == SettingsActionLeft) return",
     "LEFT on English goes past the first language of the list"),
    ("beep-every-language", ("sim", "easter_eggs"), "law_enforcement_sniffer/ui/vp_view_settings.c", "    if(language == VpLanguageRo) vp_alert_confirm_beep(app);", "    vp_alert_confirm_beep(app);",
     "the confirmation beep sounds for every language, not only for Romanian"),
    ("vibro-on-close", ("sim", "easter_eggs"), "law_enforcement_sniffer/ui/vp_view_settings.c", "static void settings_accordion_close(VineApp* app) {\n", "static void settings_accordion_close(VineApp* app) {\n    vp_alert_vibrate_once(app);\n",
     "the accordion vibrates when it closes too"),
    # ---- The sound without a thread, the retired bit of the breadcrumb, the narrow-band AGC, the stage codes,
    #      the start on the radar ----
    ("sound-acquire-waits", "contracts", "law_enforcement_sniffer/platform/vp_sound.c", "        if(!furi_hal_speaker_acquire(0U)) {", "        if(!furi_hal_speaker_acquire(FuriWaitForever)) {",
     "the timer callback waits for the speaker: the firmware's timer service (every timer of the system) stalls while another program holds it"),
    ("sound-reap-without-flush", "contracts", "law_enforcement_sniffer/platform/vp_sound.c", "    furi_timer_stop(sound->timer);\n    furi_timer_flush();\n", "    furi_timer_stop(sound->timer);\n",
     "the next sound may start while the timer service still runs a callback of the last one (furi_timer_stop only queues a command)"),
    ("sound-not-reaped", ("sim", "siren_volume"), "law_enforcement_sniffer/app/vp_app.c", "    vp_sound_tick(app); // a sound whose last frame has played is reaped, the one that waited starts\n", "",
     "a sound that ended is never reaped: every later siren and preview stays silent"),
    ("sound-mute-ignored", ("sim", "siren_mute_mid"), "law_enforcement_sniffer/platform/vp_sound.c",
     "    sound->silent = !app->app_running || app->stealth || (alerts && app->muted);", "    sound->silent = !app->app_running;",
     "mute and stealth no longer stop a siren that sounds"),
    ("retired-bit-kept", "logic", "law_enforcement_sniffer/core/vp_safemode.c", "    parsed.quarantine &= (uint8_t)~VP_OP_RETIRED;\n", "",
     "a lastrun.txt of an earlier version (the accelerometer probe switched off) is refused whole: every other switched-off feature comes back on"),
    ("preset-agc-firmware", "logic", "law_enforcement_sniffer/core/vp_cc1101.c", "0x1C, 0x40, 0x1B, 0x03,", "0x1C, 0x00, 0x1B, 0x07,",
     "the AGC is back at the firmware's values (the owner chose SmartRF's narrow-band AGC)"),
    ("stage-code-twice", "contracts", "law_enforcement_sniffer/platform/vp_radio_hal.c", 'VP_STAGE("RP4", "the first SPI read is over");', 'VP_STAGE("RP3", "the first SPI read is over");',
     "two stages of the probe share one code: the last line of a crashed run no longer names the step"),
    ("start-not-on-radar", ("sim", "fresh_start"), "law_enforcement_sniffer/app/vp_app.c", "view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar);",
     "view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdSettings);", "the app does not start on the radar"),
    # ---- The .fmf melodies ----
    ("fmf-dot-doubles", "logic", "law_enforcement_sniffer/core/vp_melody_fmf.c", "(centi <= FMF_CENTI_MAX); i++) centi += centi / 2U;",
     "(centi <= FMF_CENTI_MAX); i++) centi += centi;", "a dot on a note adds the whole length instead of half of it (the Music Player's rule)"),
    ("fmf-no-gap-between-equal", "logic", "law_enforcement_sniffer/core/vp_melody_fmf.c", "(last->duration_ms >= (2U * SIREN_FRAME_MS));",
     "(last->duration_ms >= (2U * SIREN_FRAME_MS) + 60000U);", "two equal notes in a row are heard as one long note (no silence between them)"),
    ("fmf-name-not-valid", "logic", "law_enforcement_sniffer/core/vp_melody.c", 'return name_ends_in(name, len, "csv") || name_ends_in(name, len, "fmf");',
     'return name_ends_in(name, len, "csv");', "a .fmf file is not listed in sounds/ at all"),
    ("fmf-long-song-refused", "logic", "law_enforcement_sniffer/core/vp_melody_fmf.c", "        build->full = true;\n        return MelodyOk;",
     "        return MelodyErrTooLong;", "a song longer than 10 s / 96 steps is refused whole instead of being cut where it stops fitting"),
    # ---- the direction keys of the radar: UP / DOWN the modes, LEFT / RIGHT the sensitivity ----
    ("keys-not-turned", "logic", "law_enforcement_sniffer/core/vp_keys.c", "    [VpKeyUp] = {RadarActionModePrev, RadarActionShowKeys},\n    [VpKeyDown] = {RadarActionModeNext, RadarActionStealthToggle},\n    [VpKeyRight] = {RadarActionHitNewer, RadarActionLevelUp},\n    [VpKeyLeft] = {RadarActionHitOlder, RadarActionLevelDown},\n",
     "    [VpKeyUp] = {RadarActionHitNewer, RadarActionLevelUp},\n    [VpKeyDown] = {RadarActionHitOlder, RadarActionLevelDown},\n    [VpKeyRight] = {RadarActionModeNext, RadarActionStealthToggle},\n    [VpKeyLeft] = {RadarActionModePrev, RadarActionShowKeys},\n", "LEFT / RIGHT walk the modes and UP / DOWN the detections, as before the owner turned them"),
    ("keys-long-not-turned", ("sim", "radar_keys"), "law_enforcement_sniffer/core/vp_keys.c", "    [VpKeyDown] = {RadarActionModeNext, RadarActionStealthToggle},\n    [VpKeyRight] = {RadarActionHitNewer, RadarActionLevelUp},\n",
     "    [VpKeyDown] = {RadarActionModeNext, RadarActionLevelUp},\n    [VpKeyRight] = {RadarActionHitNewer, RadarActionStealthToggle},\n", "the held keys are mixed up: DOWN raises the sensitivity, RIGHT switches Stealth"),
    # ---- the beeps of the settings ----
    ("settings-open-silent", ("sim", "settings_beep"), "law_enforcement_sniffer/ui/vp_view_settings.c", "    vp_sound_request(app, VpSoundSettingsOpen);\n", "",
     "the settings open without their beep"),
    ("settings-close-silent", ("sim", "settings_beep"), "law_enforcement_sniffer/ui/vp_view_settings.c",
     "        vp_sound_request(app, VpSoundSettingsClose); // before the card is read, so the beep does not wait for it\n", "", "the settings close without their beep"),
    ("settings-beeps-same-tone", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define SETTINGS_BEEP_CLOSE_HZ     1500U", "#define SETTINGS_BEEP_CLOSE_HZ     2000U",
     "opening and closing sound the same (the static assertion stops the build)"),
    ("settings-beep-while-muted", ("sim", "settings_beep_quiet"), "law_enforcement_sniffer/platform/vp_sound.c",
     "(kind == VpSoundRoger) ||\n           sound_is_settings_beep(kind);", "(kind == VpSoundRoger);", "the beeps of the settings ignore mute and the Siren Volume"),
    ("settings-beep-writes-card", "contracts", "law_enforcement_sniffer/platform/vp_sound.c",
     "    return (kind != VpSoundConfirm) && !sound_is_settings_beep(kind);", "    return kind != VpSoundConfirm;", "every visit of the settings writes lastrun.txt four times"),
    ("settings-beep-after-siren", ("sim", "settings_beep_alert"), "law_enforcement_sniffer/platform/vp_sound.c",
     "    if(sound_is_settings_beep(kind) && (radio_sounds || ((sound->pending & from_radio) != 0U))) {", "    if(false) {",
     "a beep asked for while the siren sounds is played after it"),
    ("siren-waits-for-melody", ("sim", "siren_cuts_audition"), "law_enforcement_sniffer/platform/vp_sound.c",
     "!radio_sounds && (sound_is_from_radio(kind) || sound_answers_key(kind));", "!radio_sounds && sound_answers_key(kind);",
     "the siren waits until the melody the owner listens to has ended"),
    ("flipper-stealth-ignored", ("sim", "flipper_stealth"), "law_enforcement_sniffer/platform/vp_sound.c", "    if(sound_flipper_stealth()) return false;\n", "",
     "the speaker sounds in the Flipper's own Stealth Mode"),
    ("teardown-uses-freed-sound", ("sim", "closed_from_outside"), "law_enforcement_sniffer/ui/vp_view_settings.c",
     "    if(vp_state_is_running(app)) {\n        vp_sound_request(app, VpSoundSettingsClose);", "    if(true) {\n        vp_sound_request(app, VpSoundSettingsClose);",
     "the app closed from outside with the settings open asks the freed sound for a beep"),
    # ---- the way from a transmission to its alert ----
    ("mode-change-ends-everything", ("sim", "mode_change_keeps_activity"), "law_enforcement_sniffer/workers/vp_radio_tx.c", "    if(!vp_tx_lane_scanned(VpTxLaneTetra, mode)) {", "    if(mode != ModeCount) {",
     "HYBRID to TETRA in the middle of a transmission writes its end into the report: 0 s for a call of three"),
    ("left-band-stays-latched", ("sim", "mode_change_keeps_activity"), "law_enforcement_sniffer/workers/vp_radio_tx.c", "        vp_detect_unlatch(app->uplink_detect, UPLINK_LOOKS_MAX);\n",
     "", "back in TETRA, a handset on the air raises no alert: its look still thinks it is active"),
    ("unlatch-forgets-resting-level", "logic", "law_enforcement_sniffer/core/vp_detect.c", "        states[i].confirm = 0U;\n        states[i].active = false;\n", "        states[i] = (DetectState){0};\n",
     "a mode change forgets the resting level of the channels: every steady carrier of the place alerts again"),
    ("hybrid-scans-one-band", "logic", "law_enforcement_sniffer/core/vp_txtrack.c", "    if(mode == ModeHybrid) return lane < VpTxLaneCount;\n", "    if(mode == ModeHybrid) return lane == VpTxLaneTetra;\n",
     "HYBRID is taken for a mode without PMR446: a walkie-talkie on the air is dropped at the switch"),
    ("refused-clear-ends-activity", ("sim", "clear_uplinks_refused"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "            if(vp_radio_files_reset_uplinks(app)) {", "            if(vp_radio_files_reset_uplinks(app) || true) {",
     "the card refuses to delete the list and the transmission on the air ends in the report all the same"),
    ("pause-shared-by-bands", ("sim", "bands_apart"), "law_enforcement_sniffer/workers/vp_radio_tx.c",
     "&app->alert_pause[(lane < VpTxLaneCount) ? lane : VpTxLaneTetra];", "&app->alert_pause[VpTxLaneTetra];", "a walkie-talkie costs the police siren its turn for 31 s"),
    ("search-before-alert", ("sim", "alert_latency"), "law_enforcement_sniffer/workers/vp_radio_tx.c", "    const bool sounded = (verdict != VpTxRepeat) && tx_alert(",
     "    if(first) (void)tx_locate(app, look);\n    const bool sounded = (verdict != VpTxRepeat) && tx_alert(", "the owner waits for the search for the channel"),
    ("log-before-alert", "contracts", "law_enforcement_sniffer/workers/vp_radio_tx.c", "    const bool sounded = (verdict != VpTxRepeat) && tx_alert(",
     "    if(before.anchor_hz != 0U) vp_radio_log_ended(&app->session_log, &before);\n    const bool sounded = (verdict != VpTxRepeat) && tx_alert(", "the alert waits for a line of the report, which may have to write the card"),
    ("scan-side-by-side", "logic", "law_enforcement_sniffer/core/vp_look.c", "(twice < looks) ? twice : ((twice - looks) | 1U)",
     "s->uplink", "neighbouring looks are visited one after the other: a short press falls between two tours"),
    ("scan-pmr-half", "logic", "law_enforcement_sniffer/core/vp_look.c", "    s->pmr = (s->pmr + 1U) % PMR_LOOKS;",
     "    s->pmr = (s->pmr + 2U) % PMR_LOOKS;", "half of the PMR446 channels are never listened to"),
    ("scan-pmr-look-too-wide", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define PMR_LOOK_CHANNELS 4U",
     "#define PMR_LOOK_CHANNELS 5U", "a PMR look wider than the filter (the static assertion stops the build)"),
    ("search-believes-the-last-burst", "logic", "law_enforcement_sniffer/core/vp_look.c", "    if(!listed && (search->tilt > 0) && ((below ? below_side : above_side) <= search->quiet + TX_GONE)) {", "    if(false) {",
     "a press that ends with its alert is named one channel too low"),
    ("search-takes-silence-for-the-end", "logic", "law_enforcement_sniffer/core/vp_look.c", "        if(tilt > TX_BALANCE) search->channel--;\n        return false;\n", "        return false;\n",
     "a faint handset, silent on both sides of its own channel, is named one channel too high"),
    ("search-doubts-the-list", "logic", "law_enforcement_sniffer/core/vp_look.c", "    if(!listed && (search->tilt > 0) &&", "    if((search->tilt > 0) &&",
     "a handset on the next channel of the list that stops talking gets the name of its neighbour"),
    ("late-tune-not-waited", ("sim", "late_tunes"), "law_enforcement_sniffer/platform/vp_radio.c", "    while(!furi_hal_cortex_timer_is_expired(valid)) furi_delay_tick(1U); // a tune that was held up\n", "",
     "a tune that began late in its tick: its first level is the one of the frequency before"),
    ("calibration-one-gain-step", ("sim", "late_tunes"), "law_enforcement_sniffer/platform/vp_radio.c", "!radio_listen(app, freq, RSSI_EXACT_US, samples, level, &tick)", "!radio_listen(app, freq, RSSI_VALID_US, samples, level, &tick)",
     "a calibration compares neighbours whose gain has not settled"),
    ("spi-clock-decides-at-wake", ("sim", "ext_processor_taken"), "law_enforcement_sniffer/platform/vp_cc1101_spi.c", "        late = furi_hal_cortex_timer_is_expired(timer);\n    }\n    return true;\n",
     "        late = furi_hal_cortex_timer_is_expired(timer);\n        if(late) {\n            furi_hal_spi_release(spi);\n            return false;\n        }\n    }\n    return true;\n", "a module that woke up while another thread ran counts as absent"),
    ("spi-clock-decides-on-state", ("sim", "ext_processor_taken"), "law_enforcement_sniffer/platform/vp_cc1101_spi.c", "            late = furi_hal_cortex_timer_is_expired(timer);\n            if(!spi_exchange(spi, &tx, &rx, 1U)) break;\n            reached = vp_cc1101_status_ready(rx) && (vp_cc1101_status_state(rx) == want);\n",
     "            if(!spi_exchange(spi, &tx, &rx, 1U)) break;\n            reached = vp_cc1101_status_ready(rx) && (vp_cc1101_status_state(rx) == want);\n            late = furi_hal_cortex_timer_is_expired(timer);\n", "a calibration that ended while another thread ran counts as failed"),
    ("no-lock-no-sleep", ("sim", "no_lock_leaves_time"), "law_enforcement_sniffer/platform/vp_radio.c", "        furi_delay_tick(1U);\n        return false;\n",
     "        return false;\n", "a radio that locks nowhere keeps the processor for itself: no long press, no way out of the app"),
    ("clear-reports-orphan", ("sim", "clear_reports_live"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "    vp_radio_tx_unlog(app);\n", "",
     "the new report begins with the end of an activity whose alert was deleted"),
    # ---- the card and the screen that is not shown ----
    ("folders-made-every-write", ("sim", "card_lookups"), "law_enforcement_sniffer/platform/vp_datadir.c",
     "    if(storage_file_open(file, path, FSAM_WRITE, mode)) return true;\n", "    (void)vp_data_dir(storage);\n    if(storage_file_open(file, path, FSAM_WRITE, mode)) return true;\n",
     "every write looks for its folders first"),
    ("failed-open-not-closed", ("sim", "fresh_start"), "law_enforcement_sniffer/platform/vp_datadir.c",
     "    (void)storage_file_close(file); // storage.h wants it after a failed open too: the service keeps an entry for the file until then\n", "",
     "the file is opened again without closing the failed attempt"),
    ("folder-read-twice", ("sim", "melody_one_pass"), "law_enforcement_sniffer/platform/vp_melody_store.c",
     "        const Entry* target = (step < 0) ? &work->scan.prev : &work->scan.next;\n",
     "        const Entry* target = (step < 0) ? &work->scan.prev : &work->scan.next;\n        FolderScan again;\n        (void)folder_scan(storage, work->dir, target, &again);\n",
     "a key on the Custom File row reads the folder twice"),
    ("hidden-radar-refreshed", ("sim", "only_the_shown_screen"), "law_enforcement_sniffer/ui/vp_view_radar.c", "    if(!app->settings_shown) radar_refresh(app);\n", "    radar_refresh(app);\n",
     "the radar is copied ten times a second behind the settings"),
    ("radar-stale-after-settings", ("sim", "only_the_shown_screen"), "law_enforcement_sniffer/ui/vp_view_radar.c", "    view_set_enter_callback(view, radar_enter_callback);\n", "",
     "the radar comes back with the picture it had before the settings"),
    ("diag-question-waits", "contracts", "law_enforcement_sniffer/platform/vp_diag.c",
     "bool vp_diag_safe_mode(void) {\n    return __atomic_load_n(&diag.quarantine, __ATOMIC_ACQUIRE) != 0U;",
     "bool vp_diag_safe_mode(void) {\n    furi_mutex_acquire(diag.lock, FuriWaitForever);\n    furi_mutex_release(diag.lock);\n    return __atomic_load_n(&diag.quarantine, __ATOMIC_ACQUIRE) != 0U;",
     "a question asked ten times a second waits for the card"),
    ("turns-shorter-than-frame", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define TURNS        4U",
     "#define TURNS        3U", "the turns of two looks do not fill the frame: bursts pass unheard (the static assertion stops the build)"),
    ("turn-too-short", "logic", "law_enforcement_sniffer/core/vp_config.h", "#define TURN_SAMPLES 5U",
     "#define TURN_SAMPLES 4U", "the turns are too short: a gap longer than a burst (the static assertion stops the build)"),
    ("full-calibration-whole-windows", ("sim", "full_calibration"), "law_enforcement_sniffer/workers/vp_calibration.c",
     "const uint32_t uplink_group = full ? CAL_FULL_UL_GROUP : 1U;", "const uint32_t uplink_group = 1U;", "a full calibration blinds the radar for 16 seconds"),
    ("short-peaks-not-grouped", "logic", "law_enforcement_sniffer/core/vp_detect.c", "    if(group < 2U) return count;", "    if(group < 200U) return count;",
     "the floor of a full calibration is too low: the threshold sinks into the noise"),
    ("peaks-taken-as-measured", "logic", "law_enforcement_sniffer/core/vp_detect.c", "        } else if(peaks[i] > peaks[groups - 1U]) {", "        } else if(peaks[i] < peaks[groups - 1U]) {",
     "the weakest look of a group stands for it, a channel that was not measured included"),
    ("grouping-forgotten", "contracts", "law_enforcement_sniffer/workers/vp_calibration.c", "        count = vp_peaks_group(peaks, count, uplink_group);\n", "",
     "the short looks of the full calibration are taken for whole windows"),
    ("gps-wakes-for-each-byte", ("sim", "gps"), "law_enforcement_sniffer/core/vp_config.h", "#define GPS_RX_TRIGGER       32U", "#define GPS_RX_TRIGGER       1U",
     "the GPS thread wakes 960 times a second"),
    ("burst-loudness-counts", "logic", "law_enforcement_sniffer/core/vp_burst.c", "        out += (excess < most) ? excess : most;",
     "        out += excess;", "a loud click of a few milliseconds passes for a faint handset"),
    ("burst-ring-cut", "logic", "law_enforcement_sniffer/core/vp_burst.c", "    for(uint32_t i = 1U; i < FRAME_SAMPLES; i++) {\n        run +=",
     "    for(uint32_t i = 1U; i <= (FRAME_SAMPLES - BURST_RUN); i++) {\n        run +=", "a burst that is cut by the end of the frame is not seen: one handset in five has to wait"),
    ("burst-faint-in-manual", "logic", "law_enforcement_sniffer/core/vp_burst.c", "    if(manual) return 0;\n",
     "    (void)manual;\n", "MANUAL alerts for signals under the owner's threshold"),
    ("burst-any-slot", "logic", "law_enforcement_sniffer/core/vp_burst.c", "    return (off <= 3U * BURST_JITTER_MS) || (off >= 170U - (3U * BURST_JITTER_MS));",
     "    return off <= 170U;", "bursts in any place of their frames confirm one another"),
    ("sight-decides-alone", ("sim", "clicks_are_no_handset"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "        if((round == 0U) && there && !muted) {",
     "        if(false) {", "clicks keep the looks above the threshold at first sight: false alerts, or a carrier that is muted"),
    ("clicks-hold-the-look", ("sim", "clicks_are_no_handset"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "(look->kind == KindPmr) ? 1U : (heard->count / 2U)", "1U",
     "while a motor clicks nearby, the next press of a handset passes for the one before it and nobody is told"),
    ("sight-counts-for-nothing", ("sim", "alert_latency"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "            if(!was_active) state->confirm = ((verdict == VpBurstClear) || (burst != 0U)) ? 1U : 0U;",
     "            if(!was_active) state->confirm = 0U;", "every alert comes a frame later than it could"),
    ("station-shadows-listed", ("sim", "neighbour_smear"), "law_enforcement_sniffer/core/vp_detect.c", "    if((index > 0U) && (peaks[index - 1U] > peaks[index])) return false;\n",
     "", "a base station is registered on the channel above its own too: longer tours, wrong entries"),
    ("station-shadows-unseen", "logic", "law_enforcement_sniffer/core/vp_detect.c", "    return ((index + 1U) >= count) || (peaks[index + 1U] <= peaks[index]);",
     "    return ((index + 1U) >= count) || (peaks[index + 1U] < peaks[index]);", "two stations of the same level side by side: one of them is dropped"),
    ("channel-not-searched", ("sim", "the_right_channel"), "law_enforcement_sniffer/workers/vp_radio_tx.c", "        const ChannelPick center = tx_locate(app, look);",
     "        const ChannelPick center = pick;", "the banner and the report name a frequency between two channels"),
    ("search-wrong-way", "logic", "law_enforcement_sniffer/core/vp_look.c", "    const bool below = (tilt > 0);",
     "    const bool below = (tilt < 0);", "the search walks away from the transmitter"),
    ("siren-not-when-close", ("sim", "siren_when_close"), "law_enforcement_sniffer/core/vp_txtrack.c", "    if(louder) return VpTxLouder;\n",
     "", "a car that comes round the corner gets no siren when its first burst was weak"),
    ("close-walkie-flashes-again", ("sim", "siren_when_close"), "law_enforcement_sniffer/platform/vp_alert.c", "            if(!again) notification_message(app->notifier, &sequence_alert_pmr_full);",
     "            notification_message(app->notifier, &sequence_alert_pmr_full);", "a walkie-talkie that comes close flashes and vibrates a second time"),
    ("alert-line-at-once", "contracts", "law_enforcement_sniffer/workers/vp_radio_tx.c", "vp_ticks_elapsed(now, s->start_tick, furi_ms_to_ticks(TX_NAMED_MS))",
     "true", "the report names the look that heard it first, not the loudest"),
    ("replaced-end-untold", ("sim", "two_handsets"), "law_enforcement_sniffer/workers/vp_radio_tx.c", "    if(before.anchor_hz != 0U) vp_radio_log_ended(&app->session_log, &before);\n",
     "", "a transmission that another one follows closely never ends in the report"),
    ("list-grows-looks-kept", ("sim", "list_grows_live"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "            if(added > 0U) vp_radio_tx_new_looks(app); // a longer list: every look covers other channels now\n",
     "", "a transmission waits for a look that does not exist any more: it never ends"),
    ("history-not-followed", "logic", "law_enforcement_sniffer/core/vp_history.c", "    hit->freq_hz = freq_hz;\n",
     "", "the list keeps the frequency between two channels"),
    ("history-one-too-far", "logic", "law_enforcement_sniffer/core/vp_history.c", "    return (at < count) ? (at + 1U) : at;",
     "    return at + 1U;", "LEFT walks past the oldest detection into nothing"),
    ("page-hides-alert", ("sim", "keys_page"), "law_enforcement_sniffer/ui/vp_view_radar.c", "    if((app->alert_active && vp_keys_yield(app->keys_page)) || old) vp_state_close_pages_locked(app);",
     "    if(old) vp_state_close_pages_locked(app);", "an alert goes on behind the list of the keys that the owner opened"),
    ("page-stays", ("sim", "hits_list"), "law_enforcement_sniffer/ui/vp_view_radar.c", "    if((app->alert_active && vp_keys_yield(app->keys_page)) || old) vp_state_close_pages_locked(app);",
     "    if(app->alert_active && vp_keys_yield(app->keys_page)) vp_state_close_pages_locked(app);", "a detection that was opened covers the radar for ever"),
    ("keys-page-acts", "logic", "law_enforcement_sniffer/core/vp_keys.c", "((page == VpPageKeys) || ((page == VpPageHit) && (key >= VpKeyOk)))",
     "((page != VpPageNone) && (key == VpKeyBack))", "the OK that turns the pages of the keys mutes the app as well"),
    ("calibration-gap", ("sim", "calibration_no_gap"), "law_enforcement_sniffer/workers/vp_radio_worker.c", "    if(snap->calibrate != CalibrateNone) {\n        app->calibrating = true;",
     "    if(snap->calibrate != CalibrateNone) {\n        app->calibrating = false;", "while the card is written the keys of the radar work again, although a calibration is about to begin"),
    ("first-start-no-keys", ("sim", "keys_page"), "law_enforcement_sniffer/app/vp_app.c", "    app->keys_page = prefs->keys_page ? KeysFirstShort : KeysHidden;",
     "    app->keys_page = KeysHidden;", "the first start does not show what the keys do"),
    ("first-list-torn-away", ("sim", "keys_page"), "law_enforcement_sniffer/app/vp_app.c", "    app->keys_page = prefs->keys_page ? KeysFirstShort : KeysHidden;",
     "    app->keys_page = prefs->keys_page ? KeysShort : KeysHidden;", "an alert closes the list of the first start while the owner reads it, and it never comes back"),
    ("list-at-every-start", ("sim", "keys_page"), "law_enforcement_sniffer/app/vp_app.c", "    app->prefs.keys_page = false;\n", "",
     "settings.cfg never says that the list was shown: it comes up at every start"),
    ("list-not-after-update", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "    prefs->keys_page = true;\n", "    prefs->keys_page = false;\n",
     "a file of 2.4 counts as one that knows the new keys: nobody who updates sees the list"),
    ("list-second-page-lost", "logic", "law_enforcement_sniffer/core/vp_keys.c", "    if(page == KeysShort) return KeysLong;\n", "",
     "the list ends after the short presses"),
    ("page-key-counts-as-tap", ("sim", "keys_page"), "law_enforcement_sniffer/ui/vp_view_radar.c", "    if(result.action == RadarActionTurnPage) {\n        app->ok_taps.count = 0U;\n    } else if(", "    if(",
     "the OK presses that go through the list count towards the triple one: Stealth instead of the mute"),
    ("prefs-words-swapped", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "threshold_words[] = {\"auto\", \"manual\"}",
     "threshold_words[] = {\"manual\", \"auto\"}", "settings.cfg says manual for auto and the other way round"),
    ("prefs-wild-value-written", "logic", "law_enforcement_sniffer/core/vp_prefs.c", "    return ((value >= row->min) && (value <= row->max)) ? value : row->min;",
     "    return value;", "a field without a valid value reads a word from behind its list"),
]


# A defect that deadlocks the app (a lock never released) hangs the simulation: the whole process group is killed then and the run
# counts as failed (the defect was seen). The unmodified project shows how long a step takes; one with a defect may take HANG_FACTOR
# times as long and HANG_SPARE_S on top (a defect in a header compiles everything again) before it is called a hang.
RUN_TIMEOUT_S = 1200
HANG_FACTOR = 3
HANG_SPARE_S = 180
HANG = 124


def run(command: list[str], cwd: Path, env: dict[str, str], limit_s: float = RUN_TIMEOUT_S) -> int:
    proc = subprocess.Popen(command, cwd=cwd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    try:
        return proc.wait(timeout=limit_s)
    except subprocess.TimeoutExpired:
        os.killpg(proc.pid, signal.SIGKILL)
        proc.wait()
        return HANG


class Baselines:
    """What the unmodified project answers to a tool (it must pass), asked once per tool, and how long the same run may take with a defect."""

    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.known: dict[object, dict] = {}

    def ask(self, key: object, command: list[str], cwd: Path, env: dict[str, str]) -> tuple[bool, float]:
        with self.lock:
            entry = self.known.setdefault(key, {"lock": threading.Lock()})
        with entry["lock"]:
            if "passes" not in entry:
                started = time.monotonic()
                entry["passes"] = run(command, cwd, env) == 0
                entry["limit"] = min(RUN_TIMEOUT_S, HANG_FACTOR * (time.monotonic() - started) + HANG_SPARE_S)
        return entry["passes"], entry["limit"]


def command_for(tool, work: Path, env: dict[str, str]) -> tuple[list[str], dict[str, str]]:
    py = [sys.executable, "-I"]
    if tool == "arch":
        return py + ["tests/check_architecture.py"], env
    if tool == "contracts":
        return py + ["tests/check_source_contracts.py"], env
    if tool == "api":
        return py + ["tests/check_api_symbols.py"], env
    if tool == "logic":
        return py + ["tests/run_logic_tests.py"], env
    if tool == "cc1101":
        return py + ["tests/check_cc1101_constants.py"], env
    if tool == "fwfacts":
        return py + ["tests/check_firmware_facts.py"], env
    if tool == "stack":
        return py + ["tests/check_stack_frames.py"], env
    kind, scenario = tool
    # the build-switch scenario exists in its own build (-DVP_ENABLE_EXTERNAL_CC1101_PROBE=0), the others in the sanitizer build
    return py + ["tests/run_simulation.py", "noprobe" if scenario == "probes_off" else "asan"], dict(env, SIM_SCENARIO=scenario)


def control(row: tuple, folder: Path, env: dict[str, str], baselines: Baselines) -> tuple[str, str]:
    """One defect in a copy of the project: (`caught`, `escaped` or `void`, the line for the log)."""
    ident, tool, rel, old, new, what = row
    work = folder / ident
    shutil.copytree(ROOT, work, ignore=shutil.ignore_patterns(".git", "dist", "__pycache__", "build"))
    try:
        command, run_env = command_for(tool, work, env)
        passes, limit_s = baselines.ask(tool[1] if isinstance(tool, tuple) else tool, command, work, run_env)
        if not passes:
            return "void", f"FAIL: {ident}: the unmodified project does not pass {tool} (baseline), control is void"
        target = work / rel
        text = target.read_text(encoding="utf-8")
        if text.count(old) != 1:
            return "void", f"FAIL: {ident}: the text to mutate occurs {text.count(old)} times in {rel} (expected 1)"
        target.write_text(text.replace(old, new), encoding="utf-8")
        code = run(command, work, run_env, limit_s)
        label = tool if isinstance(tool, str) else "simulation " + tool[1]
        if code == 0:
            return "escaped", f"FAIL: {ident}: {what} -> {label} still passes: the control is blind"
        how = f"a hang, stopped after {limit_s:.0f} s" if code == HANG else f"exit {code}"
        return "caught", f"PASS: {ident}: {what} -> {label} fails as it must ({how})"
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main() -> int:
    mode = sys.argv[1] if len(sys.argv) > 1 else "all"
    env = dict(os.environ)
    if not env.get("MOMENTUM_DIR"):
        env["MOMENTUM_DIR"] = "/root/Momentum-Firmware"
    only = tuple(name for name in env.get("MUT_ONLY", "").split(",") if name)
    rows, skipped = [], 0
    for row in MUTATIONS:
        simulated = isinstance(row[1], tuple)
        if (only and not row[0].startswith(only)) or (mode == "fast" and simulated) or (mode == "sim" and not simulated):
            skipped += 1
        else:
            rows.append(row)
    baselines = Baselines()
    count = {"caught": 0, "escaped": 0, "void": 0}
    with tempfile.TemporaryDirectory(prefix="vine-mut-") as tmp, ThreadPoolExecutor(int(env.get("MUT_JOBS", "1"))) as pool:
        for verdict, line in pool.map(lambda row: control(row, Path(tmp), env, baselines), rows):
            count[verdict] += 1
            print(line, flush=True)
    print(f"{count['caught']} defects caught, {count['escaped']} escaped, {count['void']} void, {skipped} skipped")
    return 0 if count["escaped"] == 0 and count["void"] == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
