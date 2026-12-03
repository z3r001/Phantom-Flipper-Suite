/* ---------------------------------------------------------------------------------------------------------------- */
/* core/vp_cc1101: everything the app knows about the radio chip, checked without a Flipper.
   The constants are checked against the firmware's own header by tests/check_cc1101_constants.py. */

#include "core/vp_cc1101.h"

_Static_assert(VP_CC1101_PRESET_BYTES == 56U, "23 register pairs + terminator + 8 PATABLE bytes");

static void test_cc1101(void) {
    /* ---- the names of the two radios (1.1: texts of the language tables; the session log has its own in UTF-8, test_csvlog.inc) ---- */
    CHECK(!strcmp(vp_lang_antenna(VpLanguageRo, VpRadioInternal), "Interna") && !strcmp(vp_lang_antenna(VpLanguageRo, VpRadioExternal), "Externa"));
    CHECK(!strcmp(vp_lang_antenna(VpLanguageEn, VpRadioInternal), "Internal") && !strcmp(vp_lang_antenna(VpLanguageEn, VpRadioExternal), "External"));
    CHECK(!strcmp(vp_lang_antenna(VpLanguageRo, (VpRadioSource)7), "Interna") && !strcmp(vp_lang_antenna(VpLanguageEn, (VpRadioSource)-1), "Internal")); /* never an invented third radio */
    for(int lang = 0; lang < (int)VpLanguageCount; lang++) {
        CHECK(strcmp(vp_lang_antenna((VpLanguage)lang, VpRadioInternal), vp_lang_antenna((VpLanguage)lang, VpRadioExternal)) != 0);
    }

    /* ---- SPI header bytes: every register address, against the datasheet's bit layout ---- */
    for(unsigned reg = 0; reg <= 0xFFU; reg++) {
        const uint8_t r = (uint8_t)reg;
        CHECK(vp_cc1101_header_write(r) == (r & 0x3FU));                                  /* R/W = 0, burst = 0 */
        CHECK(vp_cc1101_header_write_burst(r) == (0x40U | (r & 0x3FU)));                  /* burst only */
        CHECK(vp_cc1101_header_read(r) == (0x80U | (r & 0x3FU)));                         /* read only */
        const uint8_t status = vp_cc1101_header_read_status(r);
        CHECK((status & 0xC0U) == 0xC0U && (status & 0x3FU) >= 0x30U && (status & 0x3FU) <= 0x3DU); /* a status register is read WITH the burst bit, inside 0x30..0x3D */
        if(reg >= 0x30U && reg <= 0x3DU) CHECK(status == (0xC0U | reg));
    }
    CHECK(vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION) == 0xF1U && vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI) == 0xF4U);
    CHECK(vp_cc1101_header_write(VP_CC1101_REG_IOCFG0) == 0x02U && vp_cc1101_header_write_burst(VP_CC1101_REG_FREQ2) == 0x4DU && vp_cc1101_header_write_burst(VP_CC1101_REG_PATABLE) == 0x7EU);
    CHECK(vp_cc1101_header_read(VP_CC1101_REG_IOCFG0) == 0x82U);

    /* ---- the strobes the app may send: no TX, no wake-on-radio, nothing that is not in the list ---- */
    CHECK(VP_CC1101_STROBE_SRES == 0x30U && VP_CC1101_STROBE_SCAL == 0x33U && VP_CC1101_STROBE_SRX == 0x34U && VP_CC1101_STROBE_SIDLE == 0x36U);
    CHECK(VP_CC1101_STROBE_SPWD == 0x39U && VP_CC1101_STROBE_SFRX == 0x3AU && VP_CC1101_STROBE_SNOP == 0x3DU);
    CHECK(VP_CC1101_IOCFG_HIGH_Z == 0x2EU && VP_CC1101_IOCFG_HW0 == 0x2FU && VP_CC1101_IOCFG_INV == 0x40U && VP_CC1101_IOCFG0_RESET == 0x3FU);
    CHECK(VP_CC1101_REG_IOCFG2 == 0x00U && VP_CC1101_REG_IOCFG0 == 0x02U && VP_CC1101_REG_FREQ2 == 0x0DU && VP_CC1101_REG_FREQ1 == 0x0EU && VP_CC1101_REG_FREQ0 == 0x0FU && VP_CC1101_REG_PATABLE == 0x3EU);

    /* ---- the status byte: CHIP_RDYn is bit 7, the state is bits 6..4 ---- */
    for(unsigned status = 0; status <= 0xFFU; status++) {
        CHECK(vp_cc1101_status_ready((uint8_t)status) == ((status & 0x80U) == 0U));
        CHECK((unsigned)vp_cc1101_status_state((uint8_t)status) == ((status >> 4) & 7U));
    }
    CHECK(vp_cc1101_status_state(0x10U) == VpCc1101StateRx && vp_cc1101_status_state(0x00U) == VpCc1101StateIdle && vp_cc1101_status_state(0x40U) == VpCc1101StateCalibrate);
    CHECK(!vp_cc1101_status_ready(0x80U) && vp_cc1101_status_ready(0x7FU));

    /* ---- the VERSION register: exactly the two values of real silicon; an empty (0x00) or floating (0xFF) bus is not a chip ---- */
    for(unsigned v = 0; v <= 0xFFU; v++) CHECK(vp_cc1101_version_valid((uint8_t)v) == (v == 0x14U || v == 0x04U));
    /* 1.1: the external module is lost only when enough accesses in a row failed AND none worked for the whole time */
    {
        const uint32_t LOST = EXT_LOST_MS, MIN = EXT_LOST_MIN_FAILURES;
        CHECK(MIN == 5U && LOST == 5000U);
    /* 1.1: the 5 V of the header is this app's to switch only when neither the power service holds a request nor the rail is up */
    CHECK(vp_power_switch_is_ours(false, false));
    CHECK(!vp_power_switch_is_ours(true, false));  /* the owner's "5V on GPIO", or another app through the service */
    CHECK(!vp_power_switch_is_ours(false, true));  /* a program switched the rail on through the HAL */
    CHECK(!vp_power_switch_is_ours(true, true));
        CHECK(!vp_cc1101_link_lost(0U, MIN, 100000U, 0U, LOST));                 /* nothing failed: never lost */
        CHECK(!vp_cc1101_link_lost(MIN - 1U, MIN, 100000U, 0U, LOST));           /* one failure short of the count */
        CHECK(!vp_cc1101_link_lost(1000U, MIN, 1000U + LOST - 1U, 1000U, LOST)); /* one tick short of the time */
        CHECK(vp_cc1101_link_lost(MIN, MIN, 1000U + LOST, 1000U, LOST));         /* both reached exactly */
        CHECK(vp_cc1101_link_lost(UINT32_MAX, MIN, 1000U + LOST * 9U, 1000U, LOST));
        /* around the 32-bit wrap the answer depends on the elapsed ticks only */
        const uint32_t oks[] = {0u, 1u, 0xFFFFF000u, 0xFFFFFFFFu, 0x7FFFFFFFu};
        for(size_t i = 0; i < sizeof oks / sizeof oks[0]; i++) {
            for(uint32_t e = 0; e <= LOST + 50U; e += 25U) {
                CHECK(vp_cc1101_link_lost(MIN, MIN, oks[i] + e, oks[i], LOST) == (e >= LOST));
                CHECK(!vp_cc1101_link_lost(MIN - 1U, MIN, oks[i] + e, oks[i], LOST));
            }
        }
    }

    /* ---- the bands: the ranges of furi_hal_subghz_is_frequency_valid(), both ends included ---- */
    {   static const uint32_t edges[][2] = {{281000000UL, 361000000UL}, {378000000UL, 481000000UL}, {749000000UL, 962000000UL}};
        for(size_t i = 0; i < 3U; i++) {
            CHECK(vp_cc1101_frequency_valid(edges[i][0]) && vp_cc1101_frequency_valid(edges[i][1]));
            CHECK(!vp_cc1101_frequency_valid(edges[i][0] - 1U) && !vp_cc1101_frequency_valid(edges[i][1] + 1U));
            CHECK(vp_cc1101_frequency_valid(edges[i][0] + 1U) && vp_cc1101_frequency_valid(edges[i][1] - 1U));
        }
        CHECK(!vp_cc1101_frequency_valid(0U) && !vp_cc1101_frequency_valid(UINT32_MAX) && !vp_cc1101_frequency_valid(370000000UL) && !vp_cc1101_frequency_valid(600000000UL) && !vp_cc1101_frequency_valid(1000000000UL));
        CHECK(vp_cc1101_frequency_valid(380012500UL) && vp_cc1101_frequency_valid(394987500UL) && vp_cc1101_frequency_valid(446006250UL) && vp_cc1101_frequency_valid(446193750UL));
        /* a sweep from 0 Hz to just above the last band, in steps that land everywhere, against the same bands written again */
        for(uint64_t hz = 0; hz < 4000000000ULL; hz += 124999ULL) {
            const uint64_t khz = hz / 1000ULL;
            const bool want = ((hz >= 281000000ULL) && (hz <= 361000000ULL)) || ((hz >= 378000000ULL) && (hz <= 481000000ULL)) || ((hz >= 749000000ULL) && (hz <= 962000000ULL));
            CHECK(vp_cc1101_frequency_valid((uint32_t)hz) == want);
            if(khz > 962000ULL) break;
        }
    }

    /* ---- the synthesizer word: hz * 2^16 / 26 MHz, truncated; golden values computed outside the C code ---- */
    {   static const struct { uint32_t hz; uint8_t regs[3]; uint32_t real; } golden[] = {
            {281000000UL, {0x0A, 0xCE, 0xC4}, 280999633UL}, {361000000UL, {0x0D, 0xE2, 0x76}, 360999938UL}, {378000000UL, {0x0E, 0x89, 0xD8}, 377999755UL},
            {380012500UL, {0x0E, 0x9D, 0xA9}, 380012359UL}, {390012500UL, {0x0F, 0x00, 0x1F}, 390012298UL}, {394987500UL, {0x0F, 0x31, 0x1B}, 394987274UL},
            {446006250UL, {0x11, 0x27, 0x72}, 446006164UL}, {446193750UL, {0x11, 0x29, 0x4A}, 446193420UL}, {433920000UL, {0x10, 0xB0, 0x71}, 433919830UL},
            {481000000UL, {0x12, 0x80, 0x00}, 481000000UL}, {749000000UL, {0x1C, 0xCE, 0xC4}, 748999633UL}, {868000000UL, {0x21, 0x62, 0x76}, 867999938UL},
            {962000000UL, {0x25, 0x00, 0x00}, 962000000UL}, {315000000UL, {0x0C, 0x1D, 0x89}, 314999664UL}};
        for(size_t i = 0; i < sizeof golden / sizeof golden[0]; i++) {
            uint8_t regs[3] = {0xA5U, 0xA5U, 0xA5U};
            CHECK(vp_cc1101_frequency_regs(golden[i].hz, regs) == golden[i].real && !memcmp(regs, golden[i].regs, 3U));
        }
        /* invalid frequencies: 0 and the registers are not touched */
        static const uint32_t invalid[] = {0UL, 1UL, 280999999UL, 361000001UL, 377999999UL, 481000001UL, 748999999UL, 962000001UL, UINT32_MAX};
        for(size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++) {
            uint8_t regs[3] = {0xA5U, 0xA5U, 0xA5U};
            CHECK(vp_cc1101_frequency_regs(invalid[i], regs) == 0U && regs[0] == 0xA5U && regs[1] == 0xA5U && regs[2] == 0xA5U);
        }
        /* every 6.25 kHz step of the TETRA and PMR grids: the chip sits below the request by less than one synthesizer step (396.7 Hz),
           and a higher request never gets a lower word */
        uint32_t last_word = 0;
        for(uint32_t hz = 378000000UL; hz <= 481000000UL; hz += 6250UL) {
            uint8_t regs[3] = {0U, 0U, 0U};
            const uint32_t real = vp_cc1101_frequency_regs(hz, regs);
            const uint32_t word = ((uint32_t)regs[0] << 16) | ((uint32_t)regs[1] << 8) | regs[2];
            CHECK(real != 0U && real <= hz && hz - real < 397UL && word >= last_word);
            CHECK((uint64_t)word == ((uint64_t)hz * 65536ULL) / 26000000ULL);
            last_word = word;
        }
    }

    /* ---- RSSI: two's complement, 0.5 dB steps, offset 74 dB (the formula of furi_hal_subghz_get_rssi) ---- */
    CHECK(fabsf(vp_cc1101_rssi_dbm(0x00U) - (-74.0f)) < 1e-6f && fabsf(vp_cc1101_rssi_dbm(0x01U) - (-73.5f)) < 1e-6f && fabsf(vp_cc1101_rssi_dbm(0x7FU) - (-10.5f)) < 1e-6f);
    CHECK(fabsf(vp_cc1101_rssi_dbm(0x80U) - (-138.0f)) < 1e-6f && fabsf(vp_cc1101_rssi_dbm(0xFFU) - (-74.5f)) < 1e-6f && fabsf(vp_cc1101_rssi_dbm(0xE0U) - (-90.0f)) < 1e-6f);
    for(unsigned raw = 0; raw <= 0xFFU; raw++) {
        const int steps = (raw >= 128U) ? ((int)raw - 256) : (int)raw;
        CHECK(fabsf(vp_cc1101_rssi_dbm((uint8_t)raw) - ((float)steps * 0.5f - 74.0f)) < 1e-6f);
    }

    /* ---- the RSSI preset: layout of furi_hal_subghz_load_custom_preset(), one 25 kHz-class filter ---- */
    {   const uint8_t* p = vp_cc1101_rssi_preset();
        CHECK(p != NULL && p[2U * VP_CC1101_PRESET_PAIRS] == 0x00U && p[(2U * VP_CC1101_PRESET_PAIRS) + 1U] == 0x00U); /* the terminator */
        bool seen[0x30] = {false}; bool mdmcfg4 = false;
        for(unsigned pair = 0; pair < VP_CC1101_PRESET_PAIRS; pair++) {
            const uint8_t reg = p[2U * pair];
            CHECK(reg <= 0x2EU && !seen[reg]); /* a configuration register, listed once, and no pair is the terminator */
            seen[reg] = true;
            if(reg == 0x10U) { CHECK(p[(2U * pair) + 1U] == 0xF5U); mdmcfg4 = true; } /* MDMCFG4: the narrowest channel filter (58 kHz) */
            CHECK(reg != 0x0DU && reg != 0x0EU && reg != 0x0FU); /* the frequency is never part of the preset */
        }
        CHECK(mdmcfg4);
        const uint8_t* patable = p + (2U * VP_CC1101_PRESET_PAIRS) + 2U;
        static const uint8_t expect_patable[8] = {0xC0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U};
        CHECK(!memcmp(patable, expect_patable, 8U)); /* the receiver never transmits: PATABLE holds the firmware's default entry */
        static const uint8_t golden[VP_CC1101_PRESET_BYTES] = {
            0x02, 0x0D, 0x0B, 0x06, 0x08, 0x32, 0x07, 0x04, 0x14, 0x00, 0x13, 0x02, 0x12, 0x00, 0x11, 0x83, 0x10, 0xF5, 0x15, 0x47, 0x18, 0x08, 0x19, 0x16,
            0x1D, 0x91, 0x1C, 0x40, 0x1B, 0x03, 0x20, 0xFB, 0x22, 0x10, 0x21, 0x56, 0x03, 0x47, 0x2C, 0x81, 0x2D, 0x35, 0x0C, 0x00, 0x23, 0xE9,
            0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
        CHECK(!memcmp(p, golden, sizeof golden));
        /* MDMCFG2 (0x12) = 0x00: 2-FSK, no preamble / sync word, the demodulator stays out of the RSSI; AGCCTRL2 / AGCCTRL1 = 0x03 / 0x40;
           FSCAL3 = 0xE9; 2.0: MCSM0 (0x18) = 0x08: no calibration on
           IDLE -> RX (the app calibrates and checks the lock itself); TEST2 / TEST1 = 0x81 / 0x35 and FIFOTHR.ADC_RETENTION for a
           filter below 325 kHz; the VCO core registers (TEST0, FSCAL2) are never in the preset: they follow the frequency */
        unsigned narrow = 0U;
        for(unsigned pair = 0; pair < VP_CC1101_PRESET_PAIRS; pair++) {
            const uint8_t reg = p[2U * pair], value = p[(2U * pair) + 1U];
            if(reg == 0x12U) CHECK(value == 0x00U);
            if(reg == 0x1BU) CHECK(value == 0x03U);
            if(reg == 0x1CU) CHECK(value == 0x40U);
            if(reg == 0x23U) CHECK(value == 0xE9U);
            if(reg == 0x18U) CHECK(value == 0x08U && ((value >> 4) & 3U) == 0U);
            if(reg == 0x2CU) { CHECK(value == 0x81U); narrow++; }
            if(reg == 0x2DU) { CHECK(value == 0x35U); narrow++; }
            if(reg == 0x03U) { CHECK((value & 0x40U) != 0U); narrow++; }
            CHECK(reg != VP_CC1101_REG_TEST0 && reg != VP_CC1101_REG_FSCAL2 && reg != VP_CC1101_REG_FSCAL1);
        }
        CHECK(narrow == 3U);
    }

    /* ---- 2.0: the VCO core per band (TI): the high core from 322.88 / 430.5 / 861 MHz on, in each firmware band ---- */
    {   static const struct { uint32_t hz; bool high; } cases[] = {
            {281000000UL, false}, {322879999UL, false}, {322880000UL, true}, {361000000UL, true},
            {378000000UL, false}, {380000000UL, false}, {382512500UL, false}, {385000000UL, false}, {390012500UL, false},
            {395000000UL, false}, {430499999UL, false}, {430500000UL, true}, {433920000UL, true}, {446006250UL, true},
            {446193750UL, true}, {481000000UL, true}, {749000000UL, false}, {860999999UL, false}, {861000000UL, true},
            {868350000UL, true}, {962000000UL, true}};
        for(size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) CHECK(vp_cc1101_vco_high(cases[i].hz) == cases[i].high);
        /* every frequency of the three bands: monotone inside a band (one switch point each), the TI pairs only */
        for(uint32_t hz = 281000000UL; hz <= 962000000UL; hz += 250000UL) {
            if(!vp_cc1101_frequency_valid(hz)) continue;
            const bool lo_band = hz <= 361000000UL, mid_band = !lo_band && hz <= 481000000UL;
            const uint32_t edge = lo_band ? 322880000UL : mid_band ? 430500000UL : 861000000UL;
            CHECK(vp_cc1101_vco_high(hz) == (hz >= edge));
        }
        CHECK((VP_CC1101_TEST0_VCO_LOW & 0x02U) != 0U && (VP_CC1101_TEST0_VCO_HIGH & 0x02U) == 0U); /* VCO_SEL_CAL_EN */
        CHECK((VP_CC1101_FSCAL2_VCO_LOW & 0x20U) == 0U && (VP_CC1101_FSCAL2_VCO_HIGH & 0x20U) != 0U); /* VCO_CORE_H_EN */
        CHECK(VP_CC1101_TEST0_VCO_LOW == 0x0BU && VP_CC1101_FSCAL2_VCO_LOW == 0x0AU); /* the reset values */
        CHECK(VP_CC1101_TEST0_VCO_HIGH == 0x09U && VP_CC1101_FSCAL2_VCO_HIGH == 0x2AU); /* SmartRF Studio, 433.92 MHz */
    }
}
