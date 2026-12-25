// ============================================================================
// THE RADIO: the Flipper's own CC1101 or a CC1101 module on the GPIO header (platform/vp_radio_hal.c)
// Included by scenarios.c after scenarios_csvlog.inc (it uses the helpers of the session log). tests/sim/sim_ext_radio.inc models the module
// with the protocol rules of the chip and of the firmware: a violation aborts the run, so every scenario below also proves that
// the app speaks the protocol. Run the whole suite with SIM_EXT=pa4 or SIM_EXT=pc3 to put every other scenario on the module.
// ============================================================================
#include "core/vp_cc1101.h"

enum { PIN_PA4_ID = 0, PIN_PB2_ID = 3, PIN_PC3_ID = 5 }; // the simulator's pin numbers (tests/sim/sim_ext_radio.inc)

static int internal_rssi_reads(void) { return sim_rssi_reads - sim_ext_stats.rssi_reads; }

static void radio_start(void) {
    write_cfg("VPL3\n381012500\n382512500\n");
    app_start();
    CHECK(start_in_tetra(7000), "start");
}

// Everything the app took from the GPIO header must be given back.
static void radio_pins_released(const char* what) {
    CHECK(!sim_spi_handle_initialised(0) && !sim_spi_handle_initialised(1), "%s: an SPI bus handle was not released", what);
    CHECK(sim_gpio_is_analog(PIN_PA4_ID) && sim_gpio_is_analog(PIN_PB2_ID) && sim_gpio_is_analog(PIN_PC3_ID),
          "%s: a GPIO pin was not given back (analog: PA4 %d, PB2 %d, PC3 %d)", what, sim_gpio_is_analog(PIN_PA4_ID), sim_gpio_is_analog(PIN_PB2_ID), sim_gpio_is_analog(PIN_PC3_ID));
    CHECK(!sim_gpio_callback_bound(PIN_PB2_ID), "%s: the GDO0 interrupt is still bound", what);
    CHECK(!sim_spi_held(), "%s: the SPI bus is still acquired", what);
}

// The settings list shows the chip in use, read-only, in ASCII (the screen font has no "ă").
// The "Antenna" row names the radio in the language of the world (Internal / External, Interna / Externa).
static void radio_check_antenna_row(VpRadioSource source) {
    const char* expected = vp_lang_antenna(g_lang, source);
    sim_hold(KOk, 0);
    CHECK(wait_view(VIEW_SETTINGS, 800), "the settings list did not open");
    const int row = row_of_item(SettingsItemAntenna);
    CHECK(row >= 0 && sim_list_values(row) == 1 && !strcmp(sim_list_text(row), expected), "the antenna row must read '%s' (row %d, text '%s')", expected, row, row >= 0 ? sim_list_text(row) : "-");
    if(row >= 0) {
        sim_list_set(row, 0);
        CHECK(!strcmp(sim_list_text(row), expected), "the antenna row is read-only");
    }
    sim_tap(KBack);
    CHECK(wait_view(VIEW_RADAR, 800), "Back in the settings must return to the radar");
}

// While the module measures, GDO2 is driven high (the receive position of an RF switch that follows GDO2, as the firmware's
// driver sets it in RX); it goes back to high impedance before the module sleeps (radio_check_module_registers).
static void radio_check_gdo2_receive(const char* what) {
    CHECK(sim_ext_regs()[VP_CC1101_REG_IOCFG2] == (uint8_t)(VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV), "%s: GDO2 must be high while the module receives (IOCFG2 %02X)", what, sim_ext_regs()[VP_CC1101_REG_IOCFG2]);
}

// The module was configured exactly as the preset says (IOCFG0 / IOCFG2 are released to high impedance at the end), with the
// PATABLE written; the chip is asleep. Called after the app exited: the registers stay readable in the model while it sleeps.
static void radio_check_module_registers(const char* what) {
    const uint8_t* preset = vp_cc1101_rssi_preset();
    const uint8_t* regs = sim_ext_regs();
    for(unsigned pair = 0; pair < VP_CC1101_PRESET_PAIRS; pair++) {
        const uint8_t reg = preset[2U * pair];
        const uint8_t want = (reg == VP_CC1101_REG_IOCFG0) ? VP_CC1101_IOCFG_HIGH_Z : preset[(2U * pair) + 1U];
        CHECK(regs[reg] == want, "%s: register %02X holds %02X, expected %02X", what, reg, regs[reg], want);
    }
    CHECK(regs[VP_CC1101_REG_IOCFG2] == VP_CC1101_IOCFG_HIGH_Z, "%s: IOCFG2 must be released (%02X)", what, regs[VP_CC1101_REG_IOCFG2]);
    const uint8_t* patable = preset + (2U * VP_CC1101_PRESET_PAIRS) + 2U;
    CHECK(!memcmp(sim_ext_patable(), patable, VP_CC1101_PATABLE_LEN), "%s: PATABLE differs from the preset", what);
    CHECK(sim_ext_state() == 0, "%s: the module must be in power-down after the exit (state %d)", what, sim_ext_state());
    // The synthesizer word of the last tune equals hz * 2^16 / 26 MHz (truncated), computed here independently.
    CHECK(sim_tune_count > 0, "%s: the app never tuned", what);
    if(sim_tune_count > 0) {
        const uint32_t hz = sim_tunes[sim_tune_count - 1].freq;
        const uint32_t word = (uint32_t)(((uint64_t)hz * 65536ULL) / 26000000ULL);
        CHECK(sim_ext_freq_word() == word, "%s: FREQ word %06X for %u Hz, expected %06X", what, sim_ext_freq_word(), hz, word);
    }
}

// A module on the header measures: the alert comes from its readings, none of the internal chip's.
static void radio_check_measures_on_module(const char* what) {
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "%s: no alert for the uplink burst", what);
    CHECK(sim_ext_stats.rssi_reads > 50, "%s: the module was read only %d times", what, sim_ext_stats.rssi_reads);
    CHECK(internal_rssi_reads() == 0, "%s: the internal chip was read %d times while the module measures", what, internal_rssi_reads());
    CHECK(sim_ext_stats.rssi_reads_outside_rx == 0, "%s: %d RSSI reads of the module outside RX", what, sim_ext_stats.rssi_reads_outside_rx);
    CHECK(sim_tune_count > 10, "%s: only %d tunes", what, sim_tune_count);
    // Every window on a locked synthesizer, the automatic choice of the VCO core left on (380 - 385 MHz needs the low core)
    CHECK(sim_ext_stats.rssi_reads_unlocked == 0 && (sim_ext_regs()[0x2E] & 0x02U) != 0U, "%s: %d RSSI reads without a PLL lock, TEST0 %02x", what,
          sim_ext_stats.rssi_reads_unlocked, sim_ext_regs()[0x2E]);
}

// The module on CS = PA4, answering VERSION 0x14: detected, reset, loaded, used; the session log says "External".
static void s_ext_pa4(void) {
    sim_ext_configure(true, 0);
    set_rtc(2026, 11, 5, 14, 7, 9);
    radio_start();
    CHECK(sim_log_contains("External CC1101 answered on CS=PA4 (pin 4): VERSION 14") && sim_log_contains("Radio: external CC1101"), "the detection must be logged");
    CHECK(sim_ext_stats.sres == 1, "the module must get exactly one hardware reset (%d)", sim_ext_stats.sres);
    CHECK(sim_ext_stats.empty_acquires == 0 && sim_ext_stats.empty_writes == 0, "nothing else may be probed once the first wiring answered");
    CHECK(sim_ext_stats.cs_conflicts == 0 && sim_ext_stats.pc3_driven == 0, "PC3 must stay untouched on the PA4 wiring (conflicts %d, driven %d)", sim_ext_stats.cs_conflicts, sim_ext_stats.pc3_driven);
    CHECK(sim_ext_stats.gdo0_callbacks == 1 && sim_log_contains("GDO0 on PB2 seen (EXTI ok)"), "the GDO0 self-test must see exactly one edge (%d)", sim_ext_stats.gdo0_callbacks);
    CHECK(!sim_gpio_callback_bound(PIN_PB2_ID) && sim_gpio_is_analog(PIN_PB2_ID), "no GDO0 interrupt may stay bound after the self-test");
    CHECK(sim_gpio_is_output(PIN_PA4_ID) && sim_gpio_is_analog(PIN_PC3_ID), "PA4 is the chip select, PC3 is not used");
    radio_check_gdo2_receive("ext_pa4");
    radio_check_measures_on_module("ext_pa4");
    radio_check_antenna_row(VpRadioExternal);
    app_quit_ms("ext_pa4", 3000U);
    radio_pins_released("ext_pa4");
    radio_check_module_registers("ext_pa4");
    CHECK(sim_ext_stats.power_downs == 1 && sim_ext_stats.cs_conflicts == 0 && sim_ext_stats.pc3_driven == 0, "ext_pa4: power-downs %d, conflicts %d, PC3 driven %d", sim_ext_stats.power_downs, sim_ext_stats.cs_conflicts, sim_ext_stats.pc3_driven);
    // A report exists only when the session had an alert; without one, no file at all
    if(!file_exists(LOG_REL "/" NAME_2026 ".csv")) { CHECK(log_entries() <= 0, "ext_pa4: no alert, no report (%d entries)", log_entries()); }
    else if(log_load("ext_pa4", NAME_2026 ".csv", "2026-11-05")) {
        int external = 0;
        for(int i = 0; i < g_log_rows; i++) external += !strcmp(g_log[i].f[COL_RADIO], log_radio(VpRadioExternal));
        CHECK(g_log_rows >= 3 && external == g_log_rows, "every line of the module's session names the external radio (%d of %d)", external, g_log_rows);
    }
}

// The module on CS = PC3 ("SpiExtra"): PA4 probed first (nothing there), then PC3 with PA4 held high.
static void s_ext_pc3(void) {
    sim_ext_configure(true, 1);
    radio_start();
    CHECK(sim_log_contains("External CC1101 answered on CS=PC3 (pin 7): VERSION 14") && sim_log_contains("Radio: external CC1101"), "the detection must be logged");
    CHECK(sim_ext_stats.empty_acquires == 1 && sim_ext_stats.probe_reads == 1 && sim_ext_stats.empty_writes == 0, "the PA4 probe must be a single read (acquires %d, reads %d, writes %d)", sim_ext_stats.empty_acquires, sim_ext_stats.probe_reads, sim_ext_stats.empty_writes);
    CHECK(sim_ext_stats.cs_conflicts == 0, "PA4 must be held high while the chip on PC3 is used (%d conflicts)", sim_ext_stats.cs_conflicts);
    CHECK(sim_ext_stats.sres == 1, "one hardware reset expected (%d)", sim_ext_stats.sres);
    CHECK(sim_gpio_is_output(PIN_PA4_ID) && sim_gpio_out(PIN_PA4_ID), "PA4 must be an output held high");
    radio_check_gdo2_receive("ext_pc3");
    radio_check_measures_on_module("ext_pc3");
    radio_check_antenna_row(VpRadioExternal);
    app_quit("ext_pc3");
    radio_pins_released("ext_pc3");
    radio_check_module_registers("ext_pc3");
    CHECK(sim_ext_stats.power_downs == 1 && sim_ext_stats.cs_conflicts == 0, "ext_pc3: power-downs %d, conflicts %d", sim_ext_stats.power_downs, sim_ext_stats.cs_conflicts);
}

// First silicon (VERSION 0x04) is a CC1101 too.
static void s_ext_version_04(void) {
    sim_ext_configure(true, 0);
    sim_ext.version = 0x04;
    radio_start();
    CHECK(sim_log_contains("VERSION 04") && sim_log_contains("Radio: external CC1101"), "VERSION 0x04 must be accepted");
    radio_check_antenna_row(VpRadioExternal);
    app_quit("ext_version_04");
    radio_pins_released("ext_version_04");
}

// No module: both wirings are probed with reads only, the pins are given back, the Flipper's own chip measures.
static void s_ext_absent(void) {
    sim_ext_configure(false, 0);
    radio_start();
    CHECK(sim_log_contains("Radio: internal CC1101 (no external module answered)"), "the fallback must be logged");
    CHECK(sim_ext_stats.empty_acquires == 2 && sim_ext_stats.probe_reads == 2, "both wirings must be probed once (acquires %d, reads %d)", sim_ext_stats.empty_acquires, sim_ext_stats.probe_reads);
    CHECK(sim_ext_stats.empty_writes == 0 && sim_ext_stats.accesses == 0 && sim_ext_stats.sres == 0, "an absent module must only be read (writes %d, answered accesses %d, resets %d)", sim_ext_stats.empty_writes, sim_ext_stats.accesses, sim_ext_stats.sres);
    CHECK(sim_ext_stats.cs_conflicts == 0 && sim_ext_stats.pc3_driven == 0, "PC3 must not be driven (driven %d)", sim_ext_stats.pc3_driven);
    CHECK(sim_gpio_is_analog(PIN_PA4_ID) && sim_gpio_is_analog(PIN_PB2_ID) && sim_gpio_is_analog(PIN_PC3_ID) && !sim_spi_handle_initialised(0) && !sim_spi_handle_initialised(1), "the probed pins must be given back at once");
    CHECK(sim_log_contains("Ext module: 5 V switched on for the probe") && sim_otg_switch_ons == 1 && sim_otg_switch_offs == 1 && !sim_otg_on,
          "1.1: the 5 V switched on for the probe must be off again when nothing answered (on %d, off %d, now %d)", (int)sim_otg_switch_ons, (int)sim_otg_switch_offs, (int)sim_otg_on);
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the internal chip must alert");
    CHECK(sim_ext_stats.rssi_reads == 0 && internal_rssi_reads() > 50, "only the internal chip may be read (module %d, internal %d)", sim_ext_stats.rssi_reads, internal_rssi_reads());
    radio_check_antenna_row(VpRadioInternal);
    app_quit("ext_absent");
    radio_pins_released("ext_absent");
}

// Something else answers on the bus (its VERSION byte is not a CC1101's): it is left alone, nothing is written to it.
static void s_ext_wrong_version(void) {
    sim_ext_configure(true, 0);
    sim_ext.version = 0x31;
    radio_start();
    CHECK(sim_log_contains("Radio: internal CC1101 (no external module answered)"), "a chip with another VERSION must not be used");
    CHECK(sim_ext_stats.sres == 0 && sim_ext_stats.accesses == 1, "only the VERSION read may reach the foreign chip (resets %d, accesses %d)", sim_ext_stats.sres, sim_ext_stats.accesses);
    CHECK(sim_ext_regs()[0x10] == 0x8C && sim_ext_stats.gdo0_callbacks == 0, "the foreign chip must not be configured");
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the internal chip must alert");
    CHECK(sim_ext_stats.rssi_reads == 0, "the foreign chip must not be read for RSSI");
    radio_check_antenna_row(VpRadioInternal);
    app_quit("ext_wrong_version");
    radio_pins_released("ext_wrong_version");
}

// A register that does not read back as written: the module is not trusted, it is put to sleep, the internal chip measures.
static void s_ext_corrupt_register(void) {
    sim_ext_configure(true, 0);
    sim_ext.corrupt_reg = 0x10;
    radio_start();
    CHECK(sim_log_contains("External CC1101: a register reads back wrong (10)") && sim_log_contains("Radio: internal CC1101"), "the readback failure must be logged");
    CHECK(sim_ext_stats.sres == 1 && sim_ext_stats.power_downs == 1 && sim_ext_stats.gdo0_callbacks == 0, "the module is reset, put to sleep, and its GDO0 never tested (resets %d, power-downs %d, edges %d)", sim_ext_stats.sres, sim_ext_stats.power_downs, sim_ext_stats.gdo0_callbacks);
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the internal chip must alert");
    CHECK(sim_ext_stats.rssi_reads == 0, "the rejected module must not be read for RSSI");
    radio_check_antenna_row(VpRadioInternal);
    app_quit("ext_corrupt_register");
    radio_pins_released("ext_corrupt_register");
}

// A module that another program left awake and configured: the reset brings it to a known state before the preset is written.
static void s_ext_foreign_config(void) {
    sim_ext_configure(true, 0);
    sim_ext_set_foreign();
    radio_start();
    CHECK(sim_log_contains("Radio: external CC1101"), "a module left running by another program must still be used");
    CHECK(sim_ext_stats.sres == 1, "one hardware reset expected (%d)", sim_ext_stats.sres);
    radio_check_measures_on_module("ext_foreign_config");
    app_quit("ext_foreign_config");
    radio_pins_released("ext_foreign_config");
    radio_check_module_registers("ext_foreign_config");
}

// A module that does not execute SRES while it holds a foreign configuration is not used (the reset is proven, not assumed).
static void s_ext_sres_ignored(void) {
    sim_ext_configure(true, 0);
    sim_ext_set_foreign();
    sim_ext.ignore_sres = true;
    radio_start();
    CHECK(sim_log_contains("External CC1101: the reset did not take effect") && sim_log_contains("Radio: internal CC1101"), "the missing reset must be detected and logged");
    CHECK(sim_ext_stats.sres == 1 && sim_ext_stats.power_downs == 1, "the module is reset once and put to sleep (resets %d, power-downs %d)", sim_ext_stats.sres, sim_ext_stats.power_downs);
    CHECK(sim_ext_regs()[0x10] == 0x12, "no register of a chip that did not reset may be written");
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the internal chip must alert");
    app_quit("ext_sres_ignored");
    radio_pins_released("ext_sres_ignored");
}

// SO held high (a stuck bus): the app never clocks bytes into it, the start is not blocked, the internal chip is used.
static void s_ext_stuck_bus(void) {
    sim_ext_configure(true, 0);
    sim_ext.so_stuck_high = true;
    const uint32_t t0 = sim_now_ms();
    radio_start();
    CHECK(sim_log_contains("Radio: internal CC1101 (no external module answered)"), "a stuck bus must fall back to the internal chip");
    CHECK(sim_ext_stats.sres == 0 && sim_ext_stats.accesses >= 1, "no command may be sent to a chip that is not ready (resets %d)", sim_ext_stats.sres);
    NOTE("start with a stuck bus: radar after %u ms", sim_now_ms() - t0);
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the internal chip must alert");
    app_quit("ext_stuck_bus");
    radio_pins_released("ext_stuck_bus");
}

// GDO0 not wired to PB2: the module is still the radio (RSSI is read over SPI), the missing edge is logged.
static void s_ext_no_gdo0(void) {
    sim_ext_configure(true, 0);
    sim_ext.gdo0_wired = false;
    radio_start();
    CHECK(sim_log_contains("GDO0 on PB2 NOT seen") && sim_log_contains("Radio: external CC1101"), "a missing GDO0 must be logged, not fatal");
    CHECK(sim_ext_stats.gdo0_callbacks == 0 && !sim_gpio_callback_bound(PIN_PB2_ID), "no edge, no bound interrupt");
    radio_check_measures_on_module("ext_no_gdo0");
    radio_check_antenna_row(VpRadioExternal);
    app_quit("ext_no_gdo0");
    radio_pins_released("ext_no_gdo0");
}

// The module stops answering while the app runs (pulled out, a broken wire): no invented levels, no alerts, one error line,
// the app stays usable and measures again as soon as the module answers.
static void s_ext_dies_mid_run(void) {
    sim_ext_configure(true, 0);
    radio_start();
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the module must alert before it is lost");
    sleep_ms(400);
    sim_set_carrier(0, 381012500, -72, true, false);
    sleep_ms(500);
    sim_ext_kill();
    sleep_ms(300);
    const int alerts = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(1, 382512500, -60, true, true); // a strong carrier that a working radio would report
    sleep_ms(2500);
    CHECK(sim_count_notifications(TETRA_FULL) == alerts, "a lost module must not produce alerts (%d -> %d)", alerts, sim_count_notifications(TETRA_FULL));
    CHECK(sim_log_contains("External CC1101: ") && sim_log_contains(" failed (said once)"), "the loss must be logged");
    CHECK(sim_log_errors == 1, "the loss is logged once, not once per access (%d error lines)", sim_log_errors);
    CHECK(sim_current_view() == VIEW_RADAR && frame_mode(ModeMonitorUl), "the radar must stay alive");
    CHECK(!sim_log_contains("External CC1101 lost"), "a module silent for less than EXT_LOST_MS must be kept (1.1)");
    sim_ext_revive();
    CHECK(wait_notifs(TETRA_FULL, alerts + 1, 4000), "the measurement must resume when the module answers again");
    sim_log_errors = 0; // the single line is the expected one (asserted above); the exit check wants a clean log
    app_quit("ext_dies_mid_run");
    radio_pins_released("ext_dies_mid_run");
}

// The module dies in the MIDDLE of a window: the tune succeeded, one RSSI read was served, then the chip is gone and every
// read returns zeros. Raw 0 would decode as -74 dBm, a believable level; the status byte (IDLE, never RX) is what exposes the
// loss. No window may record such a level: no line of the session log may reach above the noise the model produces.
static void s_ext_dies_mid_window(void) {
    sim_ext_configure(true, 0);
    set_rtc(2026, 11, 5, 14, 7, 9);
    radio_start();
    sleep_ms(400); // clean windows on the module first (noise only: no carrier is set)
    sim_ext_kill_after_rssi();
    const uint32_t t = sim_now_ms();
    while(sim_ext_stats.deaths_after_rssi == 0 && sim_now_ms() - t < 3000U) usleep(2000);
    CHECK(sim_ext_stats.deaths_after_rssi == 1, "the module did not die inside a window (%d)", sim_ext_stats.deaths_after_rssi);
    sleep_ms(1500);
    CHECK(sim_log_contains("External CC1101: ") && sim_log_contains(" failed (said once)"), "the loss must be logged");
    CHECK(sim_log_errors == 1, "the loss is logged once (%d error lines)", sim_log_errors);
    sim_ext_revive(); // a module that answers again is put to sleep at the exit (the scenario's own exit check wants that)
    sleep_ms(300);
    sim_log_errors = 0; // the single line is the expected one (asserted above); the exit check wants a clean log
    app_quit_ms("ext_dies_mid_window", 3000U);
    radio_pins_released("ext_dies_mid_window");
    // The dead module's zeros raised no alert, so no report was made at all (the strongest form of the check)
    CHECK(!file_exists(LOG_REL "/" NAME_2026 ".csv") && log_entries() <= 0, "ext_dies_mid_window: a report exists, so something alerted");
    if(file_exists(LOG_REL "/" NAME_2026 ".csv") && log_load("ext_dies_mid_window", NAME_2026 ".csv", "2026-11-05")) {
        int loudest = -127;
        for(int i = 0; i < g_log_rows; i++) if(g_log[i].f[COL_RSSI][0] && atoi(g_log[i].f[COL_RSSI]) > loudest) loudest = atoi(g_log[i].f[COL_RSSI]);
        CHECK(log_count(VpLogAlert, NULL) == 0 && loudest <= -85, "a line reaches %d dBm (%d alerts): the dead module's zeros were taken for a measurement", loudest, log_count(VpLogAlert, NULL));
    }
}

// SO stuck high mid-run (every access waits for the chip and gives up): the app stays responsive and exits promptly; when
// the bus is back the measurement resumes and the module goes to sleep at the exit.
static void s_ext_bus_stuck_mid_run(void) {
    sim_ext_configure(true, 1);
    radio_start();
    sim_ext.so_stuck_high = true;
    sleep_ms(300);
    const int alerts = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(1, 382512500, -60, true, true);
    sleep_ms(2000);
    CHECK(sim_count_notifications(TETRA_FULL) == alerts, "nothing can be measured while the bus is stuck");
    CHECK(sim_current_view() == VIEW_RADAR && frame_mode(ModeMonitorUl), "the radar must stay alive while the bus is stuck");
    const uint32_t t = sim_now_ms(); sim_tap(KModeNext);
    CHECK(wait_mode(ModePmr, 1500), "the keys must still work while the bus is stuck (%u ms)", sim_now_ms() - t);
    sim_tap(KModePrev);
    sleep_ms(300);
    sim_ext.so_stuck_high = false;
    CHECK(wait_notifs(TETRA_FULL, alerts + 1, 5000) || sim_wait_frame_text("Mode: ", 500), "the app must keep running when the bus returns");
    CHECK(sim_log_errors == 1, "one error line expected for the lost bus (%d)", sim_log_errors);
    sim_log_errors = 0;
    app_quit("ext_bus_stuck_mid_run");
    radio_pins_released("ext_bus_stuck_mid_run");
}

// A loose wire: at a third of the accesses SO is held high for the whole access (the model decides at CS fall, so no transfer is cut in
// the middle). An access that fails leaves the chip where it was, usually in RX: the HAL must not tune, flush or receive until an
// idle() has reached IDLE again. The chip model aborts on SCAL, SFRX or a configuration write outside IDLE, so one such access
// ends the run.
static void s_ext_bus_flapping(void) {
    sim_ext_configure(true, 1);
    radio_start();
    sim_ext.flap_percent = 35;
    sleep_ms(3000);
    CHECK(sim_ext_stats.flapped > 20, "the bus must have failed many accesses (%d)", sim_ext_stats.flapped);
    CHECK(sim_current_view() == VIEW_RADAR && frame_mode(ModeMonitorUl), "the radar must stay alive while the wire is loose");
    sim_ext.flap_percent = 0;
    sleep_ms(200);
    const int alerts = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(1, 382512500, -60, true, true);
    CHECK(wait_notifs(TETRA_FULL, alerts + 1, 5000), "the module must measure again as soon as the wire holds");
    CHECK(sim_log_errors >= 1, "the first failed access is logged as an error (%d)", sim_log_errors);
    CHECK(!sim_log_contains("External CC1101 lost") && sim_ext_stats.rssi_reads > 0, "a loose wire that keeps answering must keep its module (1.1)");
    sim_log_errors = 0;
    app_quit("ext_bus_flapping");
    radio_pins_released("ext_bus_flapping");
}

// Two runs in a row: the second finds the module asleep again and brings it up again (nothing is left over from the first).
static void s_ext_restart(void) {
    sim_ext_configure(true, 0);
    radio_start();
    app_quit("ext_restart (first run)");
    CHECK(sim_ext_stats.power_downs == 1 && sim_ext_stats.sres == 1, "first run: power-downs %d, resets %d", sim_ext_stats.power_downs, sim_ext_stats.sres);
    radio_pins_released("ext_restart (first run)");
    sim_log_clear();
    radio_start();
    CHECK(sim_log_contains("Radio: external CC1101"), "the second run must find the module again");
    radio_check_measures_on_module("ext_restart (second run)");
    app_quit("ext_restart (second run)");
    CHECK(sim_ext_stats.power_downs == 2 && sim_ext_stats.sres == 2 && sim_ext_stats.wakes == 2, "second run: power-downs %d, resets %d, wake-ups %d", sim_ext_stats.power_downs, sim_ext_stats.sres, sim_ext_stats.wakes);
    radio_pins_released("ext_restart (second run)");
}

// Another thread has the processor for 12 ms just while the module wakes up or its synthesizer calibrates. The time of the wait is over
// then, but the module has long been ready: it is asked once more before it counts as lost.
static void s_ext_processor_taken(void) {
    sim_ext_configure(true, 0);
    sim_ext_hiccups = 2;
    radio_start();
    CHECK(sim_ext_hiccups == 0 && sim_log_contains("Radio: external CC1101"), "the module is found although the processor was away while it woke up (%d left)", (int)sim_ext_hiccups);
    for(int i = 0; i < 10; i++) { sim_ext_hiccups = 1; sleep_ms(120); CHECK(sim_ext_hiccups == 0, "the processor was taken away during a calibration"); }
    CHECK(sim_log_errors == 0, "no access counts as failed: %s", sim_log_last_error);
    radio_check_measures_on_module("ext_processor_taken");
    app_quit("ext_processor_taken");
    radio_pins_released("ext_processor_taken");
}

// Every tune begins at another moment of its tick, as when the screen is being drawn at the same time. The level of the frequency before must not
// pass for the one of the next, not even with the gain two steps down (-70 dBm everywhere): a base station would bring its neighbour along.
static void s_late_tunes(void) {
    sim_tunes_late = true; sim_noise_dbm = -70.0;
    app_start();
    int early = 0;
    CHECK(sim_wait_frame_text("CALIBRATING", 1500), "a start without a list calibrates everything");
    while(frame_percent() < 90 && sim_now_ms() - app_started_ms < 20000U) { early = sim_levels_early; usleep(5000); }
    CHECK(early == 0 && frame_percent() >= 90, "%d levels of the calibration belong to the channel before", early);
    CHECK(wait_gone("CALIBRATING", 6000) && wait_mode(ModeHybrid, 1500), "start");
    sim_noise_dbm = -104.0; sleep_ms(200); early = sim_levels_early;
    sleep_ms(1500);
    CHECK(sim_levels_early == early, "%d levels of the radar belong to the frequency before", sim_levels_early - early);
    sim_set_carrier(0, 391012500, -62, false, true);
    sim_tap(KBack);
    CHECK(sim_wait_frame_text("CALIBRATING", 1500) && wait_gone("CALIBRATING", 20000), "BACK calibrates everything again");
    char b[1024], want[256]; snprintf(want, sizeof want, "%s381012500\n", HDR);
    CHECK(wait_cfg_contains("381012500", 2000) && read_cfg(b, sizeof b) && !strcmp(b, want), "one base station is one uplink:\n%s", b);
    app_quit("late_tunes");
}

// A board that feeds the module from the 5 V of pin 1. Without OTG the module does not answer at all; the app switches the
// 5 V on before the probe (as the firmware's Sub-GHz app does), keeps it on while the module measures and switches it off at the exit.
static void s_ext_needs_5v(void) {
    sim_ext_configure(true, 0);
    sim_ext.needs_5v = true;
    radio_start();
    CHECK(sim_log_contains("Ext module: 5 V switched on for the probe") && sim_log_contains("Radio: external CC1101"), "the module fed from 5 V must be found");
    CHECK(sim_otg_on && sim_otg_switch_ons == 1 && sim_otg_switch_offs == 0, "the 5 V must stay on while the module measures (on %d, off %d)", (int)sim_otg_switch_ons, (int)sim_otg_switch_offs);
    radio_check_gdo2_receive("ext_needs_5v");
    radio_check_measures_on_module("ext_needs_5v");
    app_quit("ext_needs_5v");
    radio_pins_released("ext_needs_5v");
    CHECK(!sim_otg_on && sim_otg_switch_offs == 1, "the 5 V this app switched on must be off after the exit (now %d, off %d)", (int)sim_otg_on, (int)sim_otg_switch_offs);
    CHECK(sim_ext_stats.power_downs == 1, "the module must be put to sleep before its 5 V goes (%d)", sim_ext_stats.power_downs);
}

// The 5 V was already on (another app, the owner's choice): the app uses it and leaves it on.
static void s_ext_power_already_on(void) {
    // Twice: the owner switched the 5 V on through the power service ("5V on GPIO"), then another program switched the rail on through
    // the HAL without telling the service. Either way the app must leave it alone, during the run and after it.
    for(int foreign = 0; foreign <= 1; foreign++) {
        reset_world("ext_power_already_on");
        sim_ext_configure(true, 0);
        sim_ext.needs_5v = true;
        sim_otg_set(foreign == 0, foreign == 1);
        radio_start();
        CHECK(sim_log_contains("Ext module: 5 V was already on") && sim_log_contains("Radio: external CC1101"), "the module must be found on the 5 V that was already on (%s)", foreign ? "the rail" : "the service");
        app_quit("ext_power_already_on");
        radio_pins_released("ext_power_already_on");
        CHECK(sim_otg_on && (sim_otg_requested == (foreign == 0)) && sim_otg_switch_ons == 0 && sim_otg_switch_offs == 0,
              "a 5 V this app did not switch on must stay on (%s: rail %d, request %d, on %d, off %d)", foreign ? "the rail" : "the service",
              (int)sim_otg_on, (int)sim_otg_requested, (int)sim_otg_switch_ons, (int)sim_otg_switch_offs);
    }
}

// The module is lost for good (pulled out on the road). After EXT_LOST_MS without one access that worked the internal chip
// measures, with a quick calibration first (another antenna, another floor), its pins and its 5 V are given back, the settings say
// "Interna", the trace and the session log say what happened. Not before EXT_LOST_MS: a module that comes back in time is kept.
static void s_ext_lost_fails_over(void) {
    sim_ext_configure(true, 0);
    sim_ext.needs_5v = true;
    set_rtc(2026, 11, 5, 14, 7, 9);
    world_prefs("debug_trace=on\n"); // the trace is read below
    radio_start();
    sim_set_carrier(0, 381012500, -72, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the module must alert before it is lost");
    sleep_ms(400);
    sim_set_carrier(0, 381012500, -72, true, false);
    sleep_ms(300);
    sim_log_clear();
    const uint32_t t_kill = sim_now_ms();
    sim_ext_kill();
    sleep_ms(EXT_LOST_MS - 1500U);
    CHECK(!sim_log_contains("External CC1101 lost"), "no failover before EXT_LOST_MS (%u ms after the loss)", sim_now_ms() - t_kill);
    uint32_t t = sim_now_ms();
    while(!sim_log_contains("External CC1101 lost") && sim_now_ms() - t < 6000U) usleep(20000);
    const uint32_t lost_after = sim_now_ms() - t_kill;
    NOTE("failover %u ms after the module stopped answering", lost_after);
    CHECK(sim_log_contains("External CC1101 lost") && lost_after >= EXT_LOST_MS && lost_after < EXT_LOST_MS + 3000U, "the failover must come after EXT_LOST_MS (%u ms)", lost_after);
    t = sim_now_ms();
    while(!sim_log_contains("Calibration (quick) started") && sim_now_ms() - t < 2000U) usleep(20000);
    CHECK(sim_log_contains("Calibration (quick) started"), "the internal chip must be calibrated before it alerts (another antenna, another floor)");
    CHECK(!sim_spi_handle_initialised(0) && !sim_spi_handle_initialised(1) && !sim_spi_held() && sim_gpio_is_analog(PIN_PA4_ID), "the pins of the lost module must be given back");
    CHECK(!sim_otg_on && sim_otg_switch_offs == 1, "the 5 V this app switched on for the module must be off after the failover");
    CHECK(wait_mode(ModeMonitorUl, 6000), "the radar must come back after the calibration");
    const int internal_before = internal_rssi_reads();
    const int alerts = sim_count_notifications(TETRA_FULL);
    sim_set_carrier(1, 382512500, -60, true, true);
    CHECK(wait_notifs(TETRA_FULL, alerts + 1, 5000), "the internal chip must alert after the failover");
    sleep_ms(400); // the radio looks for the channel after the alert: the handset is still there
    CHECK(internal_rssi_reads() > internal_before + 20, "the internal chip must be the one that measures (%d reads)", internal_rssi_reads() - internal_before);
    sim_set_carrier(1, 382512500, -60, true, false);
    radio_check_antenna_row(VpRadioInternal);
    static char trace[65536];
    CHECK(read_named("/apps_data/law_enforcement_sniffer/trace.txt", trace, sizeof trace) && strstr(trace, "] R02\n") != NULL,
          "the failover must be a line of the trace");
    sim_log_errors = 0; // the loss and the failover are the expected error lines
    app_quit_ms("ext_lost_fails_over", 3000U);
    radio_pins_released("ext_lost_fails_over");
    // The session log: the lines of the module, the failover, then the lines of the internal chip
    if(log_load("ext_lost_fails_over", NAME_2026 ".csv", "2026-11-05")) {
        const int over = log_find(0, VpLogFailover, NULL);
        bool before_ext = over > 0, after_int = over > 0;
        for(int i = 0; i < over; i++) before_ext = before_ext && !strcmp(g_log[i].f[COL_RADIO], log_radio(VpRadioExternal));
        for(int i = (over < 0 ? g_log_rows : over); i < g_log_rows; i++) after_int = after_int && !strcmp(g_log[i].f[COL_RADIO], log_radio(VpRadioInternal));
        CHECK(over > 0 && log_count(VpLogFailover, NULL) == 1 && before_ext && after_int, "one failover line, the module's lines before it, the internal chip's after it (row %d)", over + 1);
        CHECK(log_find(over, VpLogAlert, "382.512500") > over && log_find(0, VpLogAlert, "381.012500") < over, "the alert of the module before, the alert of the internal chip after");
    }
}
// The same failover in a Romanian world: the session log says it in Romanian.
static void s_ext_lost_fails_over_ro(void) {
    world_language(VpLanguageRo);
    s_ext_lost_fails_over();
}

// The synthesizer of the module did not lock at the first calibrations (FSCAL1 = 0x3F): the app calibrates again, up to
// EXT_PLL_CAL_TRIES times per tune, and measures only once it has locked; a module that locks in the end loses no window.
static void s_ext_pll_retry(void) {
    sim_ext_configure(true, 0);
    radio_start();
    const int reads = sim_ext_stats.rssi_reads;
    sim_ext.pll_fail_next = (int)EXT_PLL_CAL_TRIES - 1;
    {   const uint32_t t = sim_now_ms(); while(sim_ext.pll_fail_next > 0 && sim_now_ms() - t < 2000U) usleep(5000); }
    sleep_ms(500);
    CHECK(sim_ext.pll_fail_next == 0 && sim_ext_stats.unlocked_cals == (int)EXT_PLL_CAL_TRIES - 1, "the failed calibrations happened (%d)", sim_ext_stats.unlocked_cals);
    CHECK(!sim_log_contains("no PLL lock"), "a synthesizer that locks at the last calibration gives no window up");
    CHECK(sim_ext_stats.rssi_reads > reads && sim_ext_stats.rssi_reads_unlocked == 0, "the module measures on, only locked (%d reads without a lock)", sim_ext_stats.rssi_reads_unlocked);
    radio_check_measures_on_module("ext_pll_retry");
    app_quit("ext_pll_retry");
    radio_pins_released("ext_pll_retry");
}

// A module whose synthesizer does not lock below 387 MHz (the TETRA uplinks, 380 - 385 MHz, lie below the band TI specifies):
// those channels are never measured (no RSSI is read on an unlocked PLL: the model would hear a strong false level there, a false
// alert), their floor keeps the value in force, the log says so a few times only; the PMR channels go on alerting.
static void s_ext_pll_no_lock(void) {
    sim_ext_configure(true, 0);
    sim_ext.pll_lock_min_hz = 387000000U;
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start on the module");
    CHECK(wait_log("CC1101: no PLL lock at 381012500 Hz with either VCO core", 6000), "the uplink is given up after both VCO cores, and the log says it");
    sim_set_carrier(0, 381012500, -60, true, true);
    sleep_ms(3000);
    CHECK(sim_count_notifications(TETRA_FULL) == 0, "no alert from a channel that cannot be measured (and no false one)");
    sim_set_carrier(0, 381012500, -60, true, false);
    CHECK(sim_ext_stats.rssi_reads_unlocked == 0 && sim_ext_stats.unlocked_cals > 0, "no RSSI read on an unlocked PLL (%d), %d calibrations without a lock",
          sim_ext_stats.rssi_reads_unlocked, sim_ext_stats.unlocked_cals);
    {   const int lines = sim_log_count("no PLL lock");
        const int gave_up = sim_ext_stats.unlocked_cals / (2 * (int)EXT_PLL_CAL_TRIES); // TI's core, then the other one
        int bound = 1; for(int n = gave_up; n > 1; n >>= 1) bound++;
        CHECK(lines >= 1 && lines <= bound, "%d log lines for %d tunes given up (at most %d)", lines, gave_up, bound); }
    sim_set_carrier(1, 446006250, -60, false, true);
    CHECK(wait_notifs("green_255", 1, 8000), "the PMR channels (446 MHz, locked) still alert");
    sim_set_carrier(1, 446006250, -60, false, false);
    CHECK(sim_ext_stats.rssi_reads_unlocked == 0, "never an RSSI read without a lock (%d)", sim_ext_stats.rssi_reads_unlocked);
    app_quit("ext_pll_no_lock");
    CHECK(sim_log_contains("tunes without a PLL lock"), "the release counts the tunes given up");
    radio_pins_released("ext_pll_no_lock");
}

// The synthesizer stops locking on a channel in the middle of an activity (the module warms up, the 380 MHz edge drifts):
// its windows are given up, never judged as a quiet channel, so the activity is not ended by a window that measured nothing.
static void s_ext_pll_lost_mid_activity(void) {
    sim_ext_configure(true, 0);
    set_rtc(2026, 11, 25, 10, 0, 0);
    radio_start(); // TETRA, two uplinks
    sim_set_carrier(0, 381012500, -60, true, true);
    CHECK(wait_notifs(TETRA_FULL, 1, 3000), "the activity starts on the locked channel");
    sim_ext.pll_lock_min_hz = 387000000U; // from now on nothing below 387 MHz locks
    CHECK(wait_log("no PLL lock at 38", 3000), "the uplinks are given up (the first one may be a side of the channel: the search for it follows the alert)");
    sleep_ms(4000); // longer than an activity waits for its end
    sim_set_carrier(0, 381012500, -60, true, false);
    CHECK(sim_ext_stats.rssi_reads_unlocked == 0, "no RSSI read without a lock");
    app_quit_ms("ext_pll_lost_mid_activity", 3000U);
    if(log_load("ext_pll_lost_mid_activity", "2026-11-25_10-00-00.csv", "2026-11-25")) {
        // The activity stays on through the blind windows (it would end TX_HANG_MS + TX_POST_GUARD_MS after the last good window); its only end is the one of
        // the session's end (vp_radio_tx_finish), so it is written at least as long as the blind span after the alert (its duration is the span of the windows above a threshold).
        const int end = log_find(0, VpLogEnd, "381.012500");
        CHECK(log_count(VpLogAlert, "381.012500") == 1 && log_count(VpLogEnd, "381.012500") == 1 && end >= 0 && atof(g_log[end].f[COL_UPTIME]) - atof(g_log[log_find(0, VpLogAlert, "381.012500")].f[COL_UPTIME]) >= 3.0,
              "the activity is not ended by windows that measured nothing (alerts %d, ends %d, the end %s s after the start of the app, the alert at %s)", log_count(VpLogAlert, "381.012500"), log_count(VpLogEnd, "381.012500"), end >= 0 ? g_log[end].f[COL_UPTIME] : "-", g_log[log_find(0, VpLogAlert, "381.012500")].f[COL_UPTIME]);
    }
}

// ============================================================================
// THE VCO CORE PER BAND (core/vp_cc1101.h, TI's rule) and the fallback to the other core when the PLL does not lock
// ============================================================================
// The tunes since `first` that cross TI's switch point (the reset values are the low setting: a first tune above it counts).
static int vco_switches_since(int first) {
    int switches = 0;
    bool high = false;
    for(int i = first; i < sim_tune_count && i < SIM_MAX_TUNES; i++) {
        const bool want = vp_cc1101_vco_high(sim_tunes[i].freq);
        if(want != high) switches++;
        high = want;
    }
    return switches;
}

// The internal chip in Hybrid mode (TETRA uplinks below 387 MHz, PMR446 above 430.5 MHz): TEST0 / FSCAL2 are written over the
// firmware's own SPI handle at every band change and only then (two writes each time), always TI's pair, FSCAL1 is read after
// every tune, no other register of the internal chip is touched, no RSSI is read without a lock, PMR alerts as before.
static void s_vco_bands_internal(void) {
    sim_ext_configure(false, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: internal CC1101", 3000), "start on the internal chip");
    sim_set_carrier(1, 446006250, -60, false, true);
    CHECK(wait_notifs("green_255", 1, 8000), "PMR446 (the high core) alerts");
    sim_set_carrier(1, 446006250, -60, false, false);
    sleep_ms(1500);
    app_quit("vco_bands_internal");
    const int tunes = sim_int.tunes_auto + sim_int.tunes_high, switches = vco_switches_since(0);
    CHECK(sim_int.tunes_auto > 0 && sim_int.tunes_high > 0, "both settings were used (auto %d, high %d)", sim_int.tunes_auto, sim_int.tunes_high);
    CHECK(sim_int.tunes_off_rule == 0 && sim_int.unlocked_cals == 0, "every tune with TI's setting (%d off the rule), every one locked (%d not)",
          sim_int.tunes_off_rule, sim_int.unlocked_cals);
    CHECK(switches > 1 && sim_int.vco_writes == 2 * switches, "TEST0 / FSCAL2 written at the %d band changes only (%d writes)", switches, sim_int.vco_writes);
    CHECK(sim_int.fscal1_reads == tunes && sim_int.other_writes == 0, "FSCAL1 read after each of the %d tunes (%d), %d other registers written",
          tunes, sim_int.fscal1_reads, sim_int.other_writes);
    CHECK(sim_int.rssi_reads_unlocked == 0 && !sim_log_contains("no PLL lock") && sim_log_contains("Radio released, 0 tunes without a PLL lock"),
          "no unlocked window, the release says so");
}

// The internal chip's high core never locks (a part at the edge of its range): every PMR tune falls back to the calibration's own
// choice, which locks, so PMR446 still alerts; nothing is given up and nothing is measured unlocked.
static void s_vco_fallback_internal(void) {
    sim_ext_configure(false, 0);
    sim_int.pll_bad_core = SIM_CORE_HIGH_BAD;
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    sim_set_carrier(1, 446006250, -60, false, true);
    CHECK(wait_notifs("green_255", 1, 8000), "PMR446 alerts on the other core");
    sim_set_carrier(1, 446006250, -60, false, false);
    app_quit("vco_fallback_internal");
    CHECK(sim_int.unlocked_cals > 0 && sim_int.tunes_off_rule == sim_int.unlocked_cals, "each failed high-core tune was followed by the other core (%d failed, %d fallbacks)",
          sim_int.unlocked_cals, sim_int.tunes_off_rule);
    CHECK(sim_int.rssi_reads_unlocked == 0 && !sim_log_contains("no PLL lock"), "no unlocked window, nothing given up (%d)", sim_int.rssi_reads_unlocked);
}

// The internal chip's registers do not answer the app (its own SPI accesses time out): logged once, the firmware tunes it alone from
// then on (as in 1.x), no further access is tried, PMR446 still alerts.
static void s_vco_internal_blind(void) {
    sim_ext_configure(false, 0);
    sim_int.spi_dead = true;
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000), "start");
    sim_set_carrier(1, 446006250, -60, false, true);
    CHECK(wait_notifs("green_255", 1, 8000), "PMR446 alerts without the lock check");
    sim_set_carrier(1, 446006250, -60, false, false);
    app_quit("vco_internal_blind");
    CHECK(sim_log_count("Internal CC1101: no register access") == 1, "logged once (%d)", sim_log_count("Internal CC1101: no register access"));
    CHECK(sim_int.vco_writes == 0 && sim_int.fscal1_reads == 0, "nothing reached the chip (%d writes, %d reads)", sim_int.vco_writes, sim_int.fscal1_reads);
    CHECK(sim_int.spi_attempts == 1, "one access was tried, never another (%d)", sim_int.spi_attempts);
}

// The module, Hybrid mode: the same rule over the external bus (two writes per band change, TI's pair at every calibration); then a
// module whose own choice of the core never locks: the downlinks of the scan would fall back to the forced high core, the uplinks
// below 387 MHz lock with neither core and are given up after both, PMR446 keeps alerting on its (high) core.
static void s_vco_bands_external(void) {
    sim_ext_configure(true, 0);
    write_cfg("VPL3\n381012500\n");
    app_start();
    CHECK(wait_mode(ModeHybrid, 9000) && wait_log("Radio: external CC1101", 3000), "start on the module");
    const int first = sim_tune_count, writes0 = sim_ext_stats.vco_writes;
    sleep_ms(2500);
    const int writes = sim_ext_stats.vco_writes - writes0, switches = vco_switches_since(first);
    CHECK(sim_ext_stats.cals_off_rule == 0 && sim_ext_stats.unlocked_cals == 0 && sim_ext_stats.cals_high > 0 && sim_ext_stats.cals_auto > 0,
          "TI's pair at every calibration (%d off, %d unlocked, high %d, auto %d)", sim_ext_stats.cals_off_rule, sim_ext_stats.unlocked_cals,
          sim_ext_stats.cals_high, sim_ext_stats.cals_auto);
    CHECK(switches > 1 && writes >= 2 * switches && writes <= 2 * (switches + 1), "%d writes for %d band changes", writes, switches);
    sim_ext.pll_bad_core = SIM_CORE_AUTO_BAD;
    CHECK(wait_log("CC1101: no PLL lock at 381012500 Hz with either VCO core", 6000), "the uplink is given up after both cores");
    sim_set_carrier(1, 446006250, -60, false, true);
    CHECK(wait_notifs("green_255", 1, 8000), "PMR446 still alerts");
    sim_set_carrier(1, 446006250, -60, false, false);
    CHECK(sim_ext_stats.rssi_reads_unlocked == 0 && sim_ext_stats.cals_off_rule > 0, "fallbacks happened (%d), nothing measured unlocked (%d)",
          sim_ext_stats.cals_off_rule, sim_ext_stats.rssi_reads_unlocked);
    app_quit("vco_bands_external");
    radio_pins_released("vco_bands_external");
}
