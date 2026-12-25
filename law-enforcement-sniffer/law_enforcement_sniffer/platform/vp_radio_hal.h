/**
 * vp_radio_hal.h - the radio the app measures with: the Flipper's own CC1101 or an external CC1101 on the GPIO header
 *
 * Layer: 1 (platform)
 * Owned by the radio worker thread; nothing else calls it. Receive only: the only HAL calls are idle / rx / tune / RSSI /
 * sleep, there is no transmit path.
 *
 * AUTO-DETECTION (vp_radio_hal_init, once, at the start of the radio worker):
 *   0. 5 V is switched on at pin 1 of the header when it is off: many modules are fed from it, and the firmware's
 *      own Sub-GHz app does the same before it looks for an external CC1101. It is switched off again when no module
 *      answered, at the exit and after a failover, but only when this app was the one that switched it on.
 *   1. The external SPI bus (MOSI PA7 = pin 2, MISO PA6 = pin 3, SCK PB3 = pin 5) is probed with the two chip-select
 *      wirings the firmware knows: CS = PA4 (pin 4, furi_hal_spi_bus_handle_external, the default) and CS = PC3 (pin 7,
 *      furi_hal_spi_bus_handle_external_extra, the "SpiExtra" wiring). GDO0 is PB2 (pin 6), as in the firmware driver.
 *   2. A probe only READS the VERSION status register (0x31). 0x14 or 0x04 = a CC1101 answered; 0x00 / 0xFF = nothing.
 *   3. Only a chip that answered gets the full bring-up: SRES (hardware reset), the RSSI preset written register by
 *      register and read back, PATABLE, GDO2 driven high (the receive path of modules whose RF switch follows GDO2, as
 *      the firmware's driver does in RX), a GDO0 self-test through the EXTI interrupt of PB2, GDO0 released.
 *   4. Anything else (no answer, wrong version, a register that does not read back as written) releases the pins again
 *      and the Flipper's own chip is used, loaded with the same preset.
 * The result is published in VineApp.active_radio / ext_chip_version.
 *
 * FAILOVER (vp_radio_hal_fail_over): a module that stops answering for good (EXT_LOST_MIN_FAILURES failed accesses in a
 * row and, for EXT_LOST_MS, no answer that only a live chip gives: an RX status; core/vp_cc1101.c vp_cc1101_link_lost) gives
 * its pins and its 5 V back and the Flipper's own chip measures from then on. An IDLE status proves nothing: a module without
 * power answers zeros, which read "ready, IDLE". A loose contact that answers again within that time keeps its module.
 *
 * The GDO0 self-test proves that PB2 sees the chip's GDO0 line (a rising edge reaches the interrupt). It does not decide
 * which radio is used (RSSI is read over SPI), and no interrupt stays bound afterwards: the measurement loop is
 * unchanged and pays nothing for it. A failed external transaction yields "no measurement" (-127 dBm, the value the
 * report rejects), never a stale or invented level.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/vp_cc1101.h"
#include "platform/vp_state.h"

// Decides which radio measures and leaves it in IDLE with the RSSI preset loaded. Publishes the decision under
// state_lock. Returns the radio chosen. Call it once, before the first measurement. `probe_external` = false skips the
// probe of the external CC1101 (safe mode after a crash in it); VP_ENABLE_EXTERNAL_CC1101_PROBE = 0 skips it for every build.
// Either way the internal radio is used and nothing on the GPIO header is touched.
VpRadioSource vp_radio_hal_init(VineApp* app, bool probe_external);

// Puts the radio that was chosen to sleep and gives the GPIO pins back.
void vp_radio_hal_deinit(VineApp* app);

// The external module is lost (see FAILOVER above): its pins and its 5 V are given back, the internal chip is loaded with the
// preset and published as the radio. True when that happened now; the caller must calibrate again (other antenna, other floor).
bool vp_radio_hal_fail_over(VineApp* app);

// The frequency test of the chosen radio (the same bands for both).
bool vp_radio_hal_is_frequency_valid(VineApp* app, uint32_t frequency);

void vp_radio_hal_idle(VineApp* app);

// Tunes (the radio must be in IDLE) and calibrates the synthesizer. Returns the frequency the chip really got; 0 when
// the frequency is not valid or the external chip did not answer.
uint32_t vp_radio_hal_set_frequency(VineApp* app, uint32_t frequency);

void vp_radio_hal_flush_rx(VineApp* app);

// Starts receiving and waits until the chip is in RX.
void vp_radio_hal_rx(VineApp* app);

// The RSSI in the chip's own steps (half a dB each, core/vp_burst.h). The lowest one when nothing could be measured.
int8_t vp_radio_hal_get_level(VineApp* app);
