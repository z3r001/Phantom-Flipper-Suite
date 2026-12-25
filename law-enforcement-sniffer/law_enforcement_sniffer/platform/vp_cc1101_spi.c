#include "platform/vp_cc1101_spi.h"

#include <furi.h>

// ============================================================================
// TIMING (CC1101 datasheet SWRS061 and the firmware's own driver, lib/drivers/cc1101.c)
// ============================================================================
// A chip in power-down needs its crystal first: SO falls when it is ready, a fraction of a millisecond after CS falls. The firmware
// waits up to CC1101_TIMEOUT (250 ms) for that; this app 5 ms, so that a module that never answers holds the radio worker briefly.
#define READY_TIMEOUT_US 5000U
#define STATE_TIMEOUT_US 10000U // IDLE / RX after a strobe, the calibration included (firmware: 10 ms)
#define SPI_TIMEOUT_MS   250U // timeout argument of furi_hal_spi_bus_trx() (the firmware's CC1101_TIMEOUT)
#define GDO0_WAIT_US     2000U // the edge of the GDO0 self-test must reach PB2 within this time
#define FRAME_MAX        12U // longest SPI access: a header and the 8 bytes of PATABLE

static volatile uint32_t gdo0_edges; // rising edges the EXTI callback saw during the GDO0 self-test

// Both waits below ask the chip once more after their time is up. Another thread may have had the processor all the while, and a module
// that answered long ago would count as lost.
static bool spi_open(const FuriHalSpiBusHandle* spi) {
    furi_hal_spi_acquire(spi);
    const FuriHalCortexTimer timer = furi_hal_cortex_timer_get(READY_TIMEOUT_US);
    bool late = false;
    while(furi_hal_gpio_read(spi->miso)) {
        if(late) {
            furi_hal_spi_release(spi);
            return false;
        }
        late = furi_hal_cortex_timer_is_expired(timer);
    }
    return true;
}

static void spi_close(const FuriHalSpiBusHandle* spi) {
    furi_hal_spi_release(spi);
}

static bool spi_exchange(const FuriHalSpiBusHandle* spi, const uint8_t* tx, uint8_t* rx, size_t size) {
    return furi_hal_spi_bus_trx(spi, tx, rx, size, SPI_TIMEOUT_MS);
}

// One complete access of `size` bytes. rx[0] is the status byte; false when the chip did not answer or said "not ready".
static bool spi_frame(const FuriHalSpiBusHandle* spi, const uint8_t* tx, uint8_t* rx, size_t size) {
    uint8_t scratch[FRAME_MAX] = {0};
    uint8_t* in = (rx != NULL) ? rx : scratch;
    if((size == 0U) || (size > FRAME_MAX)) return false;
    if(!spi_open(spi)) return false;
    const bool done = spi_exchange(spi, tx, in, size);
    spi_close(spi);
    return done && vp_cc1101_status_ready(in[0]);
}

bool vp_cc1101_spi_strobe(const FuriHalSpiBusHandle* spi, uint8_t strobe) {
    return spi_frame(spi, &strobe, NULL, 1U);
}

bool vp_cc1101_spi_write_reg(const FuriHalSpiBusHandle* spi, uint8_t reg, uint8_t value) {
    const uint8_t tx[2] = {vp_cc1101_header_write(reg), value};
    return spi_frame(spi, tx, NULL, 2U);
}

bool vp_cc1101_spi_read(const FuriHalSpiBusHandle* spi, uint8_t header, uint8_t* value, uint8_t* status) {
    const uint8_t tx[2] = {header, 0U};
    uint8_t rx[2] = {0U, 0U};
    if(!spi_frame(spi, tx, rx, 2U)) return false;
    *value = rx[1];
    if(status != NULL) *status = rx[0];
    return true;
}

bool vp_cc1101_spi_write_burst(const FuriHalSpiBusHandle* spi, uint8_t reg, const uint8_t* data, size_t length) {
    uint8_t tx[FRAME_MAX] = {0};
    if((length == 0U) || (length >= FRAME_MAX)) return false;
    tx[0] = vp_cc1101_header_write_burst(reg);
    for(size_t i = 0; i < length; i++) tx[i + 1U] = data[i];
    return spi_frame(spi, tx, NULL, length + 1U);
}

bool vp_cc1101_spi_goto(const FuriHalSpiBusHandle* spi, uint8_t strobe, VpCc1101State want) {
    if(!spi_open(spi)) return false;
    uint8_t tx = strobe;
    uint8_t rx = 0U;
    bool reached = false;
    if(spi_exchange(spi, &tx, &rx, 1U)) {
        const FuriHalCortexTimer timer = furi_hal_cortex_timer_get(STATE_TIMEOUT_US);
        tx = VP_CC1101_STROBE_SNOP;
        bool late;
        do {
            late = furi_hal_cortex_timer_is_expired(timer);
            if(!spi_exchange(spi, &tx, &rx, 1U)) break;
            reached = vp_cc1101_status_ready(rx) && (vp_cc1101_status_state(rx) == want);
        } while(!reached && !late);
    }
    spi_close(spi);
    return reached;
}

VpCc1101Lock vp_cc1101_spi_calibrate(const FuriHalSpiBusHandle* spi, uint32_t calibrations) {
    uint8_t fscal1 = VP_CC1101_FSCAL1_NO_LOCK;
    uint32_t done = 0U;
    do {
        if((calibrations > 0U) && !vp_cc1101_spi_goto(spi, VP_CC1101_STROBE_SCAL, VpCc1101StateIdle)) return VpCc1101LockFailed;
        if(!vp_cc1101_spi_read(spi, vp_cc1101_header_read(VP_CC1101_REG_FSCAL1), &fscal1, NULL)) return VpCc1101LockFailed;
        done++;
    } while((fscal1 == VP_CC1101_FSCAL1_NO_LOCK) && (done < calibrations));
    return (fscal1 == VP_CC1101_FSCAL1_NO_LOCK) ? VpCc1101LockNone : VpCc1101LockOk;
}

bool vp_cc1101_spi_vco(const FuriHalSpiBusHandle* spi, bool high) {
    return vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_FSCAL2, high ? VP_CC1101_FSCAL2_VCO_HIGH : VP_CC1101_FSCAL2_VCO_LOW) &&
           vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_TEST0, high ? VP_CC1101_TEST0_VCO_HIGH : VP_CC1101_TEST0_VCO_LOW);
}

static void gdo0_edge(void* context) {
    UNUSED(context);
    gdo0_edges++;
}

bool vp_cc1101_spi_gdo0_selftest(const FuriHalSpiBusHandle* spi) {
    bool seen = false;
    gdo0_edges = 0U;
    if(!vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG0, VP_CC1101_IOCFG_HW0)) return false; // GDO0 constant low
    furi_hal_gpio_init(&gpio_ext_pb2, GpioModeInterruptRise, GpioPullDown, GpioSpeedLow);
    furi_hal_gpio_add_int_callback(&gpio_ext_pb2, gdo0_edge, NULL);
    if(vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG0, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)) { // constant high: a rising edge
        const FuriHalCortexTimer timer = furi_hal_cortex_timer_get(GDO0_WAIT_US);
        while((gdo0_edges == 0U) && !furi_hal_cortex_timer_is_expired(timer)) {
        }
        seen = (gdo0_edges > 0U) && furi_hal_gpio_read(&gpio_ext_pb2);
    }
    furi_hal_gpio_remove_int_callback(&gpio_ext_pb2);
    furi_hal_gpio_init(&gpio_ext_pb2, GpioModeAnalog, GpioPullNo, GpioSpeedLow);
    return seen;
}
