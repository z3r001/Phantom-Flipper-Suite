/**
 * vp_cc1101.h - what the app knows about the CC1101 radio chip (pure: no Furi, no heap)
 *
 * Layer: 0 (core)
 * One place for every number that describes the chip, so the platform layer (platform/vp_radio_hal.c) only moves
 * bytes and the host tests can check the numbers without a Flipper:
 *   - which radio measures (VpRadioSource) and the labels the screen and the Markdown report show for it
 *   - the SPI header bytes, the register / strobe / status addresses the app uses, the chip status byte
 *   - the RSSI preset (the same registers for the internal and for the external chip, so both read alike)
 *   - the frequency word, the RSSI byte -> dBm conversion, the chip version check, the supported bands
 * The addresses and values are checked against the firmware's lib/drivers/cc1101_regs.h by tests/check_cc1101_constants.py.
 * The app only receives: no transmit strobe, no PA control is defined here.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---- which radio measures ----
typedef enum {
    VpRadioInternal = 0, // the CC1101 inside the Flipper (furi_hal_subghz)
    VpRadioExternal, // a CC1101 module on the GPIO header (for example the AIO board), driven over the external SPI bus
} VpRadioSource;
// Its name is a text of the language tables (1.1): core/vp_lang.c for the screens, the Radio column of core/vp_csvlog.c for the log. A value
// outside the enum is named as the internal radio there, never as an invented third one.

// ---- SPI access ----
#define VP_CC1101_READ  0x80U // header bit 7: read access
#define VP_CC1101_BURST 0x40U // header bit 6: burst (auto-increment) access; REQUIRED to read a status register

// Header byte of a single write to a configuration register (0x00..0x2E).
uint8_t vp_cc1101_header_write(uint8_t reg);
// Header byte of a burst write that starts at `reg` (consecutive configuration registers, or PATABLE).
uint8_t vp_cc1101_header_write_burst(uint8_t reg);
// Header byte of a single read of a configuration register.
uint8_t vp_cc1101_header_read(uint8_t reg);
// Header byte of a read of a status register (0x30..0x3D). Without the burst bit the same address is a strobe.
uint8_t vp_cc1101_header_read_status(uint8_t reg);

// ---- registers, strobes, status registers (the ones the app uses) ----
#define VP_CC1101_REG_IOCFG2  0x00U
#define VP_CC1101_REG_IOCFG0  0x02U
#define VP_CC1101_REG_FREQ2   0x0DU
#define VP_CC1101_REG_FREQ1   0x0EU
#define VP_CC1101_REG_FREQ0   0x0FU
#define VP_CC1101_REG_FSCAL2  0x24U // 2.0: FSCAL2.VCO_CORE_H_EN (bit 5) forces the high VCO core
#define VP_CC1101_REG_FSCAL1  0x25U // 2.0: the result of the last calibration of the synthesizer
#define VP_CC1101_REG_TEST0   0x2EU // 2.0: TEST0.VCO_SEL_CAL_EN (bit 1) runs the VCO selection stage of a calibration
#define VP_CC1101_REG_PATABLE 0x3EU

// 2.0: FSCAL1 after a calibration that did not lock the PLL (datasheet SWRS061, "VCO": "the PLL is in lock if the register content
// is different from 0x3F"; errata SWRZ020). The TETRA uplinks (380 - 385 MHz) lie below the 387 - 464 MHz band TI specifies: the VCO
// runs at 4 x f, 1.52 - 1.54 GHz, at the bottom of its range.
#define VP_CC1101_FSCAL1_NO_LOCK 0x3FU

// 2.0: the VCO core per band, TI's rule (SmartRF Studio, TI E2E "CC1101 VCO selection"): from 322.88 MHz in 300 - 348, from 430.5 MHz
// in 387 - 464 and from 861 MHz in 779 - 928 the high core is forced (TEST0 = 0x09: no selection stage, FSCAL2 = 0x2A: high core);
// below, the calibration chooses the core itself (TEST0 = 0x0B, FSCAL2 = 0x0A: the reset values). The firmware bands that reach
// past TI's (281 - 361, 378 - 481, 749 - 962 MHz) use the rule of the TI band they extend. So the 380 - 385 and 390 - 395 MHz
// channels keep the reset values and PMR446 gets the high core.
#define VP_CC1101_FSCAL2_VCO_LOW  0x0AU
#define VP_CC1101_FSCAL2_VCO_HIGH 0x2AU
#define VP_CC1101_TEST0_VCO_LOW   0x0BU
#define VP_CC1101_TEST0_VCO_HIGH  0x09U
bool vp_cc1101_vco_high(uint32_t hz);

#define VP_CC1101_STROBE_SRES  0x30U // reset the chip
#define VP_CC1101_STROBE_SCAL  0x33U // calibrate the synthesizer, then IDLE
#define VP_CC1101_STROBE_SRX   0x34U // receive
#define VP_CC1101_STROBE_SIDLE 0x36U // idle
#define VP_CC1101_STROBE_SPWD  0x39U // power down (when CSn goes high)
#define VP_CC1101_STROBE_SFRX  0x3AU // flush the RX FIFO (IDLE only)
#define VP_CC1101_STROBE_SNOP  0x3DU // no operation: returns the status byte

#define VP_CC1101_STATUS_VERSION 0x31U
#define VP_CC1101_STATUS_RSSI    0x34U

// IOCFGx values: GDOx pin function. HIGH_Z = the pin is not driven, HW0 = constant 0 (inverted: constant 1).
#define VP_CC1101_IOCFG_HIGH_Z 0x2EU
#define VP_CC1101_IOCFG_HW0    0x2FU
#define VP_CC1101_IOCFG_INV    0x40U
#define VP_CC1101_IOCFG0_RESET 0x3FU // IOCFG0 right after SRES (datasheet SWRS061, "Configuration Register Details"): proves the reset ran

// ---- the status byte every SPI access returns first ----
typedef enum {
    VpCc1101StateIdle = 0,
    VpCc1101StateRx = 1,
    VpCc1101StateTx = 2,
    VpCc1101StateFsTxOn = 3,
    VpCc1101StateCalibrate = 4,
    VpCc1101StateSettling = 5,
    VpCc1101StateRxOverflow = 6,
    VpCc1101StateTxUnderflow = 7,
} VpCc1101State;

bool vp_cc1101_status_ready(uint8_t status); // CHIP_RDYn (bit 7) is 0
VpCc1101State vp_cc1101_status_state(uint8_t status); // bits 6..4

// ---- the chip ----
// VERSION register: 0x14 is the current silicon, 0x04 the first one. Anything else (0x00 and 0xFF are what an empty or
// stuck bus reads) is not a CC1101.
bool vp_cc1101_version_valid(uint8_t version);

// The bands the firmware accepts for the sub-GHz radio (281-361, 378-481, 749-962 MHz, both ends included), the same
// test furi_hal_subghz_is_frequency_valid() applies to the internal chip.
bool vp_cc1101_frequency_valid(uint32_t hz);

// The external module counts as lost when at least `min_failures` accesses in a row failed AND none has worked for
// `lost_ticks` (the unsigned difference of the two ticks: wrap-safe). A contact that flickers keeps its module.
bool vp_cc1101_link_lost(uint32_t failed_in_row, uint32_t min_failures, uint32_t now_tick, uint32_t last_ok_tick, uint32_t lost_ticks);

// The 5 V of the GPIO header (pin 1) is this app's to switch only when nobody else has it on: neither a request to the power
// service (`requested`: the owner's "5V on GPIO", another app) nor the rail itself (`rail_on`: the charger's OTG output, which a
// program may have switched on through the HAL without the service). A 5 V that was on before stays on when the app ends.
bool vp_power_switch_is_ours(bool requested, bool rail_on);

// FREQ2, FREQ1, FREQ0 for `hz` with the 26 MHz crystal (word = hz * 2^16 / 26 MHz, truncated, as the firmware does).
// Returns the frequency the synthesizer really gets, 0 (and no register written) when `hz` is not a valid frequency.
uint32_t vp_cc1101_frequency_regs(uint32_t hz, uint8_t regs[3]);

// RSSI status register -> dBm: two's complement, 0.5 dB per step, offset 74 dB (datasheet, section 17.3).
float vp_cc1101_rssi_dbm(uint8_t raw);

// ---- the RSSI preset ----
// 23 register pairs, then the terminator 0x00, 0x00, then the 8 bytes of PATABLE: the layout of
// furi_hal_subghz_load_custom_preset(). The internal chip takes the array as it is; the external chip is written pair by
// pair with the same values. The pairs are never a register above 0x2E.
#define VP_CC1101_PRESET_PAIRS 23U
#define VP_CC1101_PATABLE_LEN  8U
#define VP_CC1101_PRESET_BYTES ((VP_CC1101_PRESET_PAIRS * 2U) + 2U + VP_CC1101_PATABLE_LEN)

const uint8_t* vp_cc1101_rssi_preset(void);
