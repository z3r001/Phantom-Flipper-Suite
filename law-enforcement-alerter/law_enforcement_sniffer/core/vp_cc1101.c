#include "core/vp_cc1101.h"

#define CRYSTAL_HZ          26000000ULL // the crystal of the chip on the Flipper and on the E07 module
#define FREQ_WORD_SCALE     0x10000ULL // FREQ word = hz * 2^16 / crystal
#define FREQ_WORD_MASK      0xFFFFFFULL // FREQ2:FREQ1:FREQ0 is 24 bits
#define CRYSTAL_ODD_PART    203125U // CRYSTAL_HZ / 2^7
_Static_assert((CRYSTAL_ODD_PART * 128ULL) == CRYSTAL_HZ && (FREQ_WORD_SCALE / 128ULL) == 512ULL, "26 MHz = 2^7 * 203125, 2^16 / 2^7 = 512");
#define ADDRESS_MASK        0x3FU // bits 5..0 of a header byte are the register address
#define STATUS_REGISTER_MIN 0x30U
#define STATUS_REGISTER_MAX 0x3DU
#define STATUS_NOT_READY    0x80U // CHIP_RDYn
#define STATUS_STATE_SHIFT  4U
#define STATUS_STATE_MASK   0x07U
#define VERSION_CURRENT     0x14U
#define VERSION_FIRST       0x04U

uint8_t vp_cc1101_header_write(uint8_t reg) {
    return (uint8_t)(reg & ADDRESS_MASK);
}

uint8_t vp_cc1101_header_write_burst(uint8_t reg) {
    return (uint8_t)(VP_CC1101_BURST | (reg & ADDRESS_MASK));
}

uint8_t vp_cc1101_header_read(uint8_t reg) {
    return (uint8_t)(VP_CC1101_READ | (reg & ADDRESS_MASK));
}

uint8_t vp_cc1101_header_read_status(uint8_t reg) {
    uint8_t address = reg;
    if(address < STATUS_REGISTER_MIN) address = STATUS_REGISTER_MIN;
    if(address > STATUS_REGISTER_MAX) address = STATUS_REGISTER_MAX;
    return (uint8_t)(VP_CC1101_READ | VP_CC1101_BURST | address);
}

bool vp_cc1101_status_ready(uint8_t status) {
    return (status & STATUS_NOT_READY) == 0U;
}

VpCc1101State vp_cc1101_status_state(uint8_t status) {
    return (VpCc1101State)((status >> STATUS_STATE_SHIFT) & STATUS_STATE_MASK);
}

bool vp_cc1101_version_valid(uint8_t version) {
    return (version == VERSION_CURRENT) || (version == VERSION_FIRST);
}

bool vp_power_switch_is_ours(bool requested, bool rail_on) {
    return !requested && !rail_on;
}

bool vp_cc1101_link_lost(uint32_t failed_in_row, uint32_t min_failures, uint32_t now_tick, uint32_t last_ok_tick, uint32_t lost_ticks) {
    return (failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks);
}

bool vp_cc1101_frequency_valid(uint32_t hz) {
    return ((hz >= 281000000UL) && (hz <= 361000000UL)) || ((hz >= 378000000UL) && (hz <= 481000000UL)) ||
           ((hz >= 749000000UL) && (hz <= 962000000UL));
}

uint32_t vp_cc1101_frequency_regs(uint32_t hz, uint8_t regs[3]) {
    if(!vp_cc1101_frequency_valid(hz)) return 0U;
    // word = hz * 2^16 / 26 MHz = hz * 2^9 / 203125 (26 MHz = 2^7 * 203125), split so that every step fits 32 bits (2.0: the
    // image carries no 64-bit division): q * 512 + (r * 512) / 203125 with hz = q * 203125 + r, the same truncation.
    const uint32_t q = hz / CRYSTAL_ODD_PART, r = hz % CRYSTAL_ODD_PART;
    const uint64_t word = ((uint64_t)q * 512U) + ((r * 512U) / CRYSTAL_ODD_PART);
    if((word & FREQ_WORD_MASK) != word) return 0U; // cannot happen for a valid frequency (962 MHz -> 0x25000A)
    regs[0] = (uint8_t)((word >> 16) & 0xFFU);
    regs[1] = (uint8_t)((word >> 8) & 0xFFU);
    regs[2] = (uint8_t)(word & 0xFFU);
    return (uint32_t)((word * CRYSTAL_HZ) / FREQ_WORD_SCALE);
}

bool vp_cc1101_vco_high(uint32_t hz) {
    if(hz <= 361000000UL) return hz >= 322880000UL;
    if(hz <= 481000000UL) return hz >= 430500000UL;
    return hz >= 861000000UL;
}

float vp_cc1101_rssi_dbm(uint8_t raw) {
    const float steps = (raw >= 128U) ? ((float)raw - 256.0f) : (float)raw;
    return (steps / 2.0f) - 74.0f;
}

// ============================================================================
// CC1101 PRESET
//
// Based on Flipper's subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs
// (lib/subghz/devices/cc1101_configs.c), defined locally so that it can differ from the official array:
//
//   MDMCFG4 (0x10) 0x67 -> 0xF5: CHANBW_E[7:6] CHANBW_M[5:4] DRATE_E[3:0]
//     BW = 26 MHz / (8 * (4 + CHANBW_M) * 2^CHANBW_E)   (CC1101 datasheet, SWRS061)
//     0x67 -> E=1, M=2 -> 270.8 kHz  (official preset, ~11 TETRA channels wide)
//     0xF5 -> E=3, M=3 ->  58.0 kHz  (minimum CC1101 filter: still passes one 25 kHz channel, ~6.7 dB less noise, far better
//                                     selectivity; also fine for a 12.5 kHz PMR channel). DRATE_E 5 with MDMCFG3 0x83: 1.2 kBaud,
//                                     SmartRF's narrow-band pair (the data rate is unused: RSSI only).
//   MDMCFG2 (0x12) 0x04 -> 0x00 (2.0): 2-FSK, SYNC_MODE 000: no preamble, no sync word, no carrier-sense qualifier.
//   AGCCTRL2 (0x1B) 0x07 -> 0x03, AGCCTRL1 (0x1C) 0x00 -> 0x40 (2.0, owner's choice): SmartRF's narrow-band AGC: every LNA / DVGA
//     gain step allowed, MAGN_TARGET 33 dB, the LNA gain is lowered first (AGC_LNA_PRIORITY). The RSSI stays input-referred (the
//     chip subtracts its gain); the noise floor is measured at every start, so no saved level goes stale.
//   MCSM0 (0x18) 0x18 -> 0x08 (2.0): FS_AUTOCAL 01 -> 00. Every window tunes (FREQ + SCAL, platform/vp_radio_hal.c) right before SRX;
//     the automatic calibration on IDLE -> RX ran a second one (~720 us per window) that nobody checked for a lock. Now the
//     calibration whose FSCAL1 the app reads is the one the chip receives with. PO_TIMEOUT (10) is unchanged.
//   appended (2.0), SmartRF Studio for a receive filter below 325 kHz (datasheet, FIFOTHR.ADC_RETENTION):
//     TEST2 (0x2C) 0x88 -> 0x81, TEST1 (0x2D) 0x31 -> 0x35: the ADC settings of the narrow filter (sensitivity);
//     FIFOTHR (0x03) 0x07 -> 0x47: ADC_RETENTION, so a chip that slept wakes with those two values (FIFO thresholds unused);
//     FSCTRL0 (0x0C) = 0x00 (no frequency offset, the reset value, written so that no earlier user of the chip leaves one);
//     FSCAL3 (0x23) 0xA9 -> 0xE9: CHP_CURR_CAL_EN = 11, the charge-pump current is calibrated with the VCO (SmartRF).
// The deviation only matters for demodulation, which this app never does (RSSI only), so it is left untouched. AGCCTRL0 keeps 0x91. TEST0 / FSCAL2 (the VCO core) are not in the preset: they depend on the frequency (vp_cc1101_vco_high).
//
// Layout expected by furi_hal_subghz_load_custom_preset():
//   { reg, value, ..., 0x00, 0x00, PATABLE[8] }
// ============================================================================
static const uint8_t rssi_preset[VP_CC1101_PRESET_BYTES] = {
    0x02, 0x0D, 0x0B, 0x06, 0x08, 0x32, 0x07, 0x04, 0x14, 0x00, 0x13, 0x02, 0x12, 0x00, 0x11, 0x83, 0x10, 0xF5,
    0x15, 0x47, 0x18, 0x08, 0x19, 0x16, 0x1D, 0x91, 0x1C, 0x40, 0x1B, 0x03, 0x20, 0xFB, 0x22, 0x10, 0x21, 0x56,
    0x03, 0x47, 0x2C, 0x81, 0x2D, 0x35, 0x0C, 0x00, 0x23, 0xE9, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

const uint8_t* vp_cc1101_rssi_preset(void) {
    return rssi_preset;
}
