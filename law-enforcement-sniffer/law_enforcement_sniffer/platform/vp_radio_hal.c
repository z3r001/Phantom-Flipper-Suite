#include "platform/vp_radio_hal.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_subghz.h>
#include <string.h>

#include "core/vp_cc1101.h"
#include "core/vp_config.h"
#include "platform/vp_cc1101_spi.h"
#include "platform/vp_diag.h"
#include "platform/vp_power.h"

// ============================================================================
// TIMING (the access times of the chip itself are in platform/vp_cc1101_spi.c)
// ============================================================================
#define RSSI_NONE_DBM ((float)RSSI_MIN_DBM) // "not measured": vp_rssi_to_dbm() maps it to RSSI_MIN_DBM
#define VCO_UNKNOWN   0U // after a failed write of TEST0 / FSCAL2 (and before the first bring-up)
#define VCO_LOW       1U // the reset values (SRES, furi_hal_subghz_load_custom_preset): the calibration picks the core
#define VCO_HIGH      2U

// ============================================================================
// MODULE STATE: one radio per process, touched by the radio worker thread only
// ============================================================================
typedef struct {
    const FuriHalSpiBusHandle* spi; // the external chip's bus handle; NULL while the internal radio is in use
    const GpioPin* other_cs; // the chip select of the other wiring, held high while this one is in use (may be NULL)
    bool rx_ready; // the external chip is in RX (an RSSI read is meaningful)
    bool chip_idle; // the external chip is KNOWN to be in IDLE: the last idle() reached it, nothing failed and rx() did not run since
    uint32_t failures; // external SPI accesses that failed since the init
    uint32_t failed_in_row; // ... since the last proof of life (ext_alive)
    uint32_t last_ok_tick; // the last proof of life of the external chip (the loss rule: vp_cc1101_link_lost)
    uint32_t unlocked; // 2.0: tunes given up because the synthesizer locked with neither VCO core
    uint8_t vco; // 2.0: the VCO core the active chip holds (VCO_*): TEST0 / FSCAL2 are written only when the choice changes
    bool int_blind; // 2.0: the internal chip's registers did not answer once: from then on the firmware tunes it alone (as in 1.x)
    bool power_held; // 2.0: the radio is one of the users of the 5 V of the header (platform/vp_power.h): it releases it once
} HalContext;

static HalContext hal;

typedef struct {
    const FuriHalSpiBusHandle* spi;
    const GpioPin* other_cs;
    const char* name;
} Wiring;

#define WIRING_COUNT 2U

static Wiring wiring_at(size_t index) {
    if(index == 0U) {
        // The default: CS = PA4. PC3 is left alone (some E07 modules use it to switch their amplifier).
        return (Wiring){&furi_hal_spi_bus_handle_external, NULL, "CS=PA4 (pin 4)"};
    }
    // The "SpiExtra" wiring: CS = PC3. PA4 is held high so another SPI device on the bus is not selected.
    return (Wiring){&furi_hal_spi_bus_handle_external_extra, &gpio_ext_pa4, "CS=PC3 (pin 7)"};
}

// An access of the running external chip failed: the radio is not receiving until the next successful rx().
static void ext_failed(const char* what) {
    hal.failures++;
    hal.failed_in_row++;
    hal.rx_ready = false;
    hal.chip_idle = false; // a failed access leaves the chip wherever it was (usually in RX): nothing may be assumed until idle() succeeds
    if(hal.failures == 1U) {
        FURI_LOG_E(TAG, "External CC1101: %s failed (no further access errors are logged)", what);
    }
}

// The chip gave an answer that only a live chip gives: the status byte said RX (rx(), an RSSI read), or the probe identified it.
// A successful idle() proves nothing: a module that lost its power answers zeros, and a zero status byte reads "ready, IDLE".
static void ext_alive(void) {
    hal.failed_in_row = 0U;
    hal.last_ok_tick = furi_get_tick();
}

// 5 V on pin 1 of the header. Many modules are fed from it through the regulator of their board, and the firmware's own Sub-GHz
// app switches it on before it looks for an external CC1101 and keeps it on while it uses one: this app does the same. 2.0: the
// rail is shared with the GPS (platform/vp_power.h: one count, the last user switches off what this app switched on).
static void ext_power_on(VineApp* app) {
    hal.power_held = true;
    const bool switched = vp_power_5v_acquire(&app->power5v);
    if(switched) furi_delay_ms(EXT_POWER_SETTLE_MS); // the boost converter and the regulator of the module ramp up
    FURI_LOG_I(TAG, "Ext module: 5 V %s", switched ? "switched on for the probe" : "was already on");
}

static void ext_power_off(VineApp* app) {
    if(!hal.power_held) return;
    hal.power_held = false;
    vp_power_5v_release(&app->power5v);
}

// ============================================================================
// DETECTION AND BRING-UP
// ============================================================================
// Hardware reset, the RSSI preset written and read back, PATABLE, GDO2 high, GDO0 self-test then released, IDLE.
static bool ext_bring_up(const FuriHalSpiBusHandle* spi, uint8_t* version) {
    const uint8_t* preset = vp_cc1101_rssi_preset();
    uint8_t value = 0U;

    VP_STAGE("RP5", "before the reset strobe");
    if(!vp_cc1101_spi_strobe(spi, VP_CC1101_STROBE_SRES)) {
        FURI_LOG_W(TAG, "Ext CC1101: SRES refused");
        return false;
    }
    // The next access waits for SO to fall, so the reset has finished when it runs; the chip must still be a CC1101.
    if(!vp_cc1101_spi_read(spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION), version, NULL) || !vp_cc1101_version_valid(*version)) {
        FURI_LOG_W(TAG, "Ext CC1101: bad VERSION after reset (%02X)", *version);
        return false;
    }
    // A chip that was left configured by another program (a Sub-GHz app, a crashed run) must be back at its reset values: IOCFG0
    // is 0x3F after SRES and almost never that afterwards. Without this proof a reset that did not run would go unnoticed.
    if(!vp_cc1101_spi_read(spi, vp_cc1101_header_read(VP_CC1101_REG_IOCFG0), &value, NULL) || (value != VP_CC1101_IOCFG0_RESET)) {
        FURI_LOG_W(TAG, "External CC1101: the reset did not take effect (IOCFG0 %02X/%02X)", value, VP_CC1101_IOCFG0_RESET);
        return false;
    }
    VP_STAGE("RP6", "before the preset is written");
    for(size_t pair = 0; pair < VP_CC1101_PRESET_PAIRS; pair++) {
        if(!vp_cc1101_spi_write_reg(spi, preset[2U * pair], preset[(2U * pair) + 1U])) {
            FURI_LOG_W(TAG, "Ext CC1101: reg %02X write failed", preset[2U * pair]);
            return false;
        }
    }
    for(size_t pair = 0; pair < VP_CC1101_PRESET_PAIRS; pair++) {
        const uint8_t reg = preset[2U * pair];
        if(!vp_cc1101_spi_read(spi, vp_cc1101_header_read(reg), &value, NULL) || (value != preset[(2U * pair) + 1U])) {
            FURI_LOG_W(TAG, "Ext CC1101: reg %02X = %02X, wrote %02X", reg, value, preset[(2U * pair) + 1U]);
            return false;
        }
    }
    // GDO2 constant high: on modules whose RF switch follows GDO2 (!TX/RX) that is the receive path; the firmware's own driver
    // drives it high in RX. The app never transmits, so it stays high until the module is put to sleep.
    if(!vp_cc1101_spi_write_burst(spi, VP_CC1101_REG_PATABLE, &preset[(2U * VP_CC1101_PRESET_PAIRS) + 2U], VP_CC1101_PATABLE_LEN) ||
       !vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)) {
        FURI_LOG_W(TAG, "Ext CC1101: PATABLE/IOCFG2 write failed");
        return false;
    }
    VP_STAGE("RP7", "before the GDO0 self-test (EXTI on PB2)");
    const bool gdo0 = vp_cc1101_spi_gdo0_selftest(spi);
    VP_STAGE("RP8", "the GDO0 self-test is over");
    if(!vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG0, VP_CC1101_IOCFG_HIGH_Z) || !vp_cc1101_spi_goto(spi, VP_CC1101_STROBE_SIDLE, VpCc1101StateIdle)) {
        FURI_LOG_W(TAG, "Ext CC1101: no IDLE");
        return false;
    }
    FURI_LOG_I(TAG, "External CC1101: GDO0 on PB2 %s", gdo0 ? "seen (EXTI ok)" : "NOT seen (RSSI works without it)");
    return true;
}

// SPWD is accepted in IDLE only. The chip sleeps (and its crystal stops) when CS goes high at the end of the strobe. GDO2 is
// released to high impedance first, as the firmware's driver does in IDLE.
static void ext_power_down(const FuriHalSpiBusHandle* spi) {
    vp_cc1101_spi_goto(spi, VP_CC1101_STROBE_SIDLE, VpCc1101StateIdle);
    vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HIGH_Z);
    vp_cc1101_spi_strobe(spi, VP_CC1101_STROBE_SPWD);
}

static void wiring_release(const Wiring* wiring) {
    furi_hal_spi_bus_handle_deinit(wiring->spi); // CS back to analog
    if(wiring->other_cs != NULL) furi_hal_gpio_init_simple(wiring->other_cs, GpioModeAnalog);
}

// Probes one wiring; true = a CC1101 answered, was reset and loaded, and is now the radio. Otherwise the pins are free again.
static bool ext_try(const Wiring* wiring, uint8_t* version) {
    uint8_t seen = 0U;
    // The stage lines of the probe repeat for every wiring (PA4 first, then PC3): the trace shows which one was being probed.
    VP_STAGE("RP1", "before the SPI bus handle init");
    furi_hal_spi_bus_handle_init(wiring->spi); // CS output, high
    if(wiring->other_cs != NULL) {
        VP_STAGE("RP2", "before the GPIO setup of the other chip select");
        furi_hal_gpio_init_simple(wiring->other_cs, GpioModeOutputPushPull);
        furi_hal_gpio_write(wiring->other_cs, true);
    }
    VP_STAGE("RP3", "before the first SPI read (VERSION)");
    bool ok = vp_cc1101_spi_read(wiring->spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION), &seen, NULL);
    VP_STAGE("RP4", "the first SPI read is over");
    if(!ok) seen = 0U;
    ok = ok && vp_cc1101_version_valid(seen);
    if(ok) {
        FURI_LOG_I(TAG, "External CC1101 answered on %s: VERSION %02X", wiring->name, seen);
        ok = ext_bring_up(wiring->spi, &seen);
        if(!ok) ext_power_down(wiring->spi);
    }
    *version = seen;
    if(ok) {
        hal.spi = wiring->spi;
        hal.other_cs = wiring->other_cs;
        hal.vco = VCO_LOW; // the bring-up began with SRES
        ext_alive();
    } else {
        wiring_release(wiring);
    }
    return ok;
}

// The radio that measures. Not "ready" yet: the internal chip may still get its preset and the probe operation is still open; the
// radio worker sets radio_ready itself once all of that is over (workers/vp_radio_worker.c, worker_start_radio).
static void publish_radio(VineApp* app, VpRadioSource source, uint8_t version) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->active_radio = source;
    app->ext_chip_version = version;
    furi_mutex_release(app->state_lock);
}

// The Flipper's own chip, with the same preset: at the start when no module answered, and when the module is lost.
static void internal_bring_up(void) {
    VP_STAGE("RP9", "before the preset of the internal chip is loaded");
    furi_hal_subghz_load_custom_preset(vp_cc1101_rssi_preset()); // resets the internal chip itself
    furi_hal_subghz_idle();
    hal.vco = VCO_LOW;
}

VpRadioSource vp_radio_hal_init(VineApp* app, bool probe_external) {
    memset(&hal, 0, sizeof(hal));
    uint8_t version = 0U;
    bool external = false;
    // The build switch is a constant condition, not an #if: the probe code is compiled and type-checked in every build.
    const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && probe_external;
    if(probe) {
        VP_STAGE("RP0", "before the 5 V of the GPIO header is switched on");
        ext_power_on(app);
        VP_STAGE("RPE", "before the external SPI probe");
    } else {
        FURI_LOG_W(
            TAG, "RADIO: ext probe skipped (%s)",
            (VP_ENABLE_EXTERNAL_CC1101_PROBE == 0) ? "switched off at build time" : "safe mode after a crash");
    }
    for(size_t index = 0; probe && (index < WIRING_COUNT) && !external; index++) {
        const Wiring wiring = wiring_at(index);
        uint8_t seen = 0U;
        external = ext_try(&wiring, &seen);
        if(external || (version == 0U)) version = seen; // keep the first non-zero version a probe read
    }
    const VpRadioSource source = external ? VpRadioExternal : VpRadioInternal;
    publish_radio(app, source, version);
    if(!external) {
        ext_power_off(app); // nothing answered: the radio does not need the 5 V any more
        internal_bring_up();
    }
    FURI_LOG_I(TAG, "Radio: %s CC1101%s", external ? "external" : "internal", external ? "" : " (no external module answered)");
    return source;
}

void vp_radio_hal_deinit(VineApp* app) {
    if(app->active_radio == VpRadioExternal) {
        if(hal.spi != NULL) {
            ext_power_down(hal.spi);
            const Wiring wiring = {hal.spi, hal.other_cs, ""};
            wiring_release(&wiring);
        }
        ext_power_off(app);
        FURI_LOG_I(TAG, "External CC1101 released, %lu failed", hal.failures);
    } else {
        furi_hal_subghz_idle();
        furi_hal_subghz_sleep();
    }
    FURI_LOG_I(TAG, "Radio released, %lu tunes without a PLL lock", hal.unlocked);
    memset(&hal, 0, sizeof(hal));
}

bool vp_radio_hal_fail_over(VineApp* app) {
    if((app->active_radio != VpRadioExternal) || (hal.spi == NULL)) return false;
    const uint32_t now = furi_get_tick();
    if(!vp_cc1101_link_lost(hal.failed_in_row, EXT_LOST_MIN_FAILURES, now, hal.last_ok_tick, furi_ms_to_ticks(EXT_LOST_MS))) return false;
    FURI_LOG_E(
        TAG,
        "External CC1101 lost: %lu failed, none OK for %u ms; internal from now",
        hal.failed_in_row,
        (unsigned)EXT_LOST_MS);
    const Wiring wiring = {hal.spi, hal.other_cs, ""};
    wiring_release(&wiring); // no power-down strobe: the chip does not answer
    ext_power_off(app);
    memset(&hal, 0, sizeof(hal));
    publish_radio(app, VpRadioInternal, app->ext_chip_version);
    internal_bring_up();
    return true;
}

// ============================================================================
// THE CALLS OF THE MEASUREMENT LOOP
// ============================================================================
static bool is_external(const VineApp* app) {
    return (app->active_radio == VpRadioExternal) && (hal.spi != NULL);
}

bool vp_radio_hal_is_frequency_valid(VineApp* app, uint32_t frequency) {
    if(is_external(app)) return vp_cc1101_frequency_valid(frequency);
    return furi_hal_subghz_is_frequency_valid(frequency);
}

void vp_radio_hal_idle(VineApp* app) {
    if(!is_external(app)) {
        furi_hal_subghz_idle();
        return;
    }
    hal.rx_ready = false;
    hal.chip_idle = vp_cc1101_spi_goto(hal.spi, VP_CC1101_STROBE_SIDLE, VpCc1101StateIdle);
    if(!hal.chip_idle) ext_failed("IDLE"); // a success is no proof of life (ext_alive)
}

// 2.0: the VCO core `high` in the chip behind `spi` (IDLE). Nothing is written when it holds that core already.
static bool vco_select(const FuriHalSpiBusHandle* spi, bool high) {
    const uint8_t want = high ? VCO_HIGH : VCO_LOW;
    if(hal.vco == want) return true;
    hal.vco = VCO_UNKNOWN;
    if(!vp_cc1101_spi_vco(spi, high)) return false;
    hal.vco = want;
    return true;
}

// Tunes the active chip and returns the frequency the synthesizer really gets; 0 = this window is not measured.
// 2.0, per tune: TI's VCO core for the frequency (core/vp_cc1101.h), then the frequency and the calibration, then FSCAL1; when the PLL
// did not lock with that core, the same once more with the other core. The internal chip is tuned by the firmware (FREQ, SCAL, RF
// path); the external one gets FREQ2..0 and up to EXT_PLL_CAL_TRIES calibrations. A channel locked by neither core is not measured.
uint32_t vp_radio_hal_set_frequency(VineApp* app, uint32_t frequency) {
    const bool external = is_external(app);
    // SCAL (and a safe write of FREQ2..0) needs the chip in IDLE. After a failed idle() the external chip may still be receiving on
    // the old frequency: tuning it now would leave the registers of one channel and the PLL of another. Nothing is tuned until
    // idle() has succeeded again. (The internal chip's idle() blocks until IDLE.)
    if(external && !hal.chip_idle) return 0U;
    uint8_t regs[3] = {0U, 0U, 0U};
    uint32_t real = vp_cc1101_frequency_regs(frequency, regs);
    if(real == 0U) return 0U;
    const FuriHalSpiBusHandle* spi = external ? hal.spi : &furi_hal_spi_bus_handle_subghz;
    bool high = vp_cc1101_vco_high(frequency);
    for(uint32_t core = 0U; core < 2U; core++, high = !high) {
        const bool selected = !hal.int_blind && vco_select(spi, high); // int_blind: never set for the external chip
        VpCc1101Lock lock = VpCc1101LockFailed;
        if(!external) {
            real = furi_hal_subghz_set_frequency_and_path(frequency);
            if(selected) lock = vp_cc1101_spi_calibrate(spi, 0U);
            // The firmware did tune it: a register access of the internal chip that failed costs the lock check, not the window.
            if(lock == VpCc1101LockFailed) {
                if(!hal.int_blind) FURI_LOG_W(TAG, "Internal CC1101: no register access");
                hal.int_blind = true;
                return real;
            }
        } else {
            if(selected && vp_cc1101_spi_write_burst(spi, VP_CC1101_REG_FREQ2, regs, sizeof(regs))) {
                lock = vp_cc1101_spi_calibrate(spi, EXT_PLL_CAL_TRIES);
            }
            if(lock == VpCc1101LockFailed) {
                ext_failed("tune");
                return 0U;
            }
        }
        if(lock == VpCc1101LockOk) return real;
    }
    hal.unlocked++;
    if((hal.unlocked & (hal.unlocked - 1U)) == 0U) { // the 1st, 2nd, 4th, 8th ... time: the log stays short
        FURI_LOG_W(TAG, "CC1101: no PLL lock at %lu Hz with either VCO core (%lu so far)", frequency, hal.unlocked);
    }
    return 0U;
}

void vp_radio_hal_flush_rx(VineApp* app) {
    if(!is_external(app)) {
        furi_hal_subghz_flush_rx();
        return;
    }
    if(!hal.chip_idle) return; // SFRX is only allowed in IDLE (or after an overflow): see vp_radio_hal_set_frequency()
    if(!vp_cc1101_spi_strobe(hal.spi, VP_CC1101_STROBE_SFRX)) ext_failed("flush");
}

void vp_radio_hal_rx(VineApp* app) {
    if(!is_external(app)) {
        furi_hal_subghz_rx();
        return;
    }
    hal.rx_ready = false;
    if(!hal.chip_idle) return; // the window of a failed idle() or tune is not measured (get_rssi() returns "no measurement")
    hal.chip_idle = false; // from here the chip is receiving (or in an unknown state when the strobe fails)
    hal.rx_ready = vp_cc1101_spi_goto(hal.spi, VP_CC1101_STROBE_SRX, VpCc1101StateRx);
    if(hal.rx_ready) {
        ext_alive();
    } else {
        ext_failed("RX");
    }
}

float vp_radio_hal_get_rssi(VineApp* app) {
    if(!is_external(app)) return furi_hal_subghz_get_rssi();
    if(!hal.rx_ready) return RSSI_NONE_DBM;
    uint8_t raw = 0U;
    uint8_t status = 0U;
    // A chip that went away answers with zeros: the status byte then says "IDLE", never "RX". Only a chip that reports RX
    // has a measurement worth returning (otherwise a removed module would read as -74 dBm, the level of raw value 0).
    if(!vp_cc1101_spi_read(hal.spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI), &raw, &status) ||
       (vp_cc1101_status_state(status) != VpCc1101StateRx)) {
        ext_failed("RSSI read");
        return RSSI_NONE_DBM;
    }
    ext_alive();
    return vp_cc1101_rssi_dbm(raw);
}
