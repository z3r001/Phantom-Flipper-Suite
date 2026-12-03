/**
 * vp_cc1101_spi.h - the SPI link to an external CC1101 on the GPIO header: one call is one complete chip access
 *
 * Layer: 1 (platform)
 * Used by the radio HAL only (platform/vp_radio_hal.c), on the radio worker thread. 2.0: the internal chip is reached the same way
 * (furi_hal_spi_bus_handle_subghz, the handle the firmware's own driver uses) for the VCO core and FSCAL1 only, between two calls of
 * furi_hal_subghz, never inside one. furi_hal_spi_acquire() takes the bus
 * and pulls CS low, furi_hal_spi_release() lets CS go high: one acquire / release pair is one chip access. After CS falls
 * the chip pulls SO low when its crystal runs; the bytes are clocked only then (at most READY_TIMEOUT_US of waiting).
 * None of these functions crashes the app: a chip that does not answer, or answers "not ready", is a `false`.
 */
#pragma once

#include <furi_hal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_cc1101.h"

// A command strobe (SRES, SIDLE, SRX, SFRX, SCAL, SPWD, SNOP).
bool vp_cc1101_spi_strobe(const FuriHalSpiBusHandle* spi, uint8_t strobe);

// Writes one configuration register.
bool vp_cc1101_spi_write_reg(const FuriHalSpiBusHandle* spi, uint8_t reg, uint8_t value);

// Reads one register or status register (`header` from vp_cc1101_header_read / _read_status). `status` (may be NULL) receives
// the status byte the chip returned while the header was clocked in.
bool vp_cc1101_spi_read(const FuriHalSpiBusHandle* spi, uint8_t header, uint8_t* value, uint8_t* status);

// Writes `length` bytes from `reg` on in one burst (FREQ2..0, PATABLE); at most 11 bytes.
bool vp_cc1101_spi_write_burst(const FuriHalSpiBusHandle* spi, uint8_t reg, const uint8_t* data, size_t length);

// Sends `strobe`, then polls the status byte until the chip reports `want` (at most 10 ms, the firmware's own limit).
bool vp_cc1101_spi_goto(const FuriHalSpiBusHandle* spi, uint8_t strobe, VpCc1101State want);

// 2.0: the outcome of a calibration of the synthesizer (FSCAL1, core/vp_cc1101.h). Failed = the chip did not answer.
typedef enum {
    VpCc1101LockFailed = 0,
    VpCc1101LockNone,
    VpCc1101LockOk,
} VpCc1101Lock;

// 2.0: `calibrations` SCAL strobes (IDLE only), FSCAL1 read after each, stopping at the first that locked; 0 = only reads FSCAL1 of
// the calibration that just ran (the firmware's, furi_hal_subghz_set_frequency_and_path).
VpCc1101Lock vp_cc1101_spi_calibrate(const FuriHalSpiBusHandle* spi, uint32_t calibrations);

// 2.0: selects the VCO core (core/vp_cc1101.h, vp_cc1101_vco_high): FSCAL2, then TEST0. IDLE only.
bool vp_cc1101_spi_vco(const FuriHalSpiBusHandle* spi, bool high);

// A rising edge on the chip's GDO0 output must reach PB2 through its EXTI line (IOCFG0 low, then high). Not a condition for using
// the chip: the result is logged. PB2 is an analog pin again and no callback stays bound when this returns.
bool vp_cc1101_spi_gdo0_selftest(const FuriHalSpiBusHandle* spi);
