// ============================================================================
// GPIO, the external SPI bus and a CC1101 module on the GPIO header (the AIO board)
// Included by sim_impl.c (it shares the RF world: carriers, noise, tune log). The model enforces the rules that the real
// firmware enforces with furi_check() or that the chip enforces with its protocol, so a violation aborts the run:
//   * a bus handle must be initialized before it is acquired; acquire / release / trx must pair up
//   * CS is low from acquire to release (one acquire .. release = one chip access, as in furi_hal_spi_acquire)
//   * the bytes may be clocked only when SO is low (the chip is ready): after power-down and after SRES it is high for a while
//   * status registers must be read with the burst bit (without it the same address is a strobe)
//   * the app is receive only: every strobe except SRES / SCAL / SRX / SIDLE / SPWD / SFRX / SNOP aborts the run
//   * registers are written only in IDLE; SCAL / SFRX / SPWD only from IDLE
//   * an EXTI callback may be bound only to PB2, only once, and never while GDO0 carries a toggling signal
// ============================================================================
const GpioPin gpio_ext_pa4 = {0}, gpio_ext_pa6 = {1}, gpio_ext_pa7 = {2}, gpio_ext_pb2 = {3}, gpio_ext_pb3 = {4}, gpio_ext_pc3 = {5};
static const GpioPin sim_pin_r_miso = {6}, sim_pin_r_mosi = {7}, sim_pin_r_sck = {8}, sim_pin_subghz_cs = {9}; // the internal chip's bus "r"
enum { PIN_PA4, PIN_PA6, PIN_PA7, PIN_PB2, PIN_PB3, PIN_PC3, PIN_RMISO, PIN_RMOSI, PIN_RSCK, PIN_SUBGHZ_CS, PIN_COUNT };
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_external = {&gpio_ext_pa6, &gpio_ext_pa7, &gpio_ext_pb3, &gpio_ext_pa4};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_external_extra = {&gpio_ext_pa6, &gpio_ext_pa7, &gpio_ext_pb3, &gpio_ext_pc3};
const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz = {&sim_pin_r_miso, &sim_pin_r_mosi, &sim_pin_r_sck, &sim_pin_subghz_cs};

typedef struct { GpioMode mode; GpioPull pull; bool out; GpioExtiCallback cb; void* cb_ctx; } SimPin;
static SimPin pins[PIN_COUNT];
static bool handle_inited[3]; // [2]: the internal chip's handle, initialized by the firmware at boot
static bool int_selected = false, int_header = true; // an access of the internal chip is open / expects a header byte
static uint8_t int_addr = 0; static bool int_read = false;
static _Atomic(const FuriHalSpiBusHandle*) spi_current = NULL; // read by the scenarios (sim_spi_held) while the radio thread holds the bus
static bool gdo0_prev = false;

SimExt sim_ext;
SimExtStats sim_ext_stats;

enum { CC_SLEEP, CC_IDLE, CC_RX, CC_CAL };
enum { PH_HEADER, PH_CONFIG, PH_STATUS, PH_PATABLE };
static struct {
    int state, after_cal;
    double cal_until_ms, so_ready_ms; // the calibration ends, SO falls
    uint8_t regs[0x40];
    uint8_t patable[8];
    uint8_t last_rssi;
    bool pd_pending, selected;
    bool stuck; // SO is held high for the access that is open now (sim_ext.so_stuck_high, sim_ext.flap_percent)
    int phase, k;
    uint8_t addr;
    bool rd, burst;
    _Atomic int accesses; // read by the scenario thread (sim_ext_kill, sim_ext_accesses) while the radio worker counts
    uint32_t freq_nominal;
    uint32_t freq_word;
    uint32_t slept; // the sleeps of the thread that tuned it last, until then
} cc;

static int pin_id(const GpioPin* pin) {
    if(pin == NULL || pin->sim_pin < 0 || pin->sim_pin >= PIN_COUNT) SIM_FAIL("GPIO: unknown pin");
    return pin->sim_pin;
}
static int handle_index(const FuriHalSpiBusHandle* h) {
    if(h == &furi_hal_spi_bus_handle_external) return 0;
    if(h == &furi_hal_spi_bus_handle_external_extra) return 1;
    if(h == &furi_hal_spi_bus_handle_subghz) return 2;
    SIM_FAIL("SPI: not a known bus handle");
    return -1;
}

static void cc_reset_regs(void) {
    memset(cc.regs, 0, sizeof cc.regs);
    cc.regs[0x00] = 0x29; cc.regs[0x01] = 0x2E; cc.regs[0x02] = 0x3F; cc.regs[0x03] = 0x07; cc.regs[0x04] = 0xD3; cc.regs[0x05] = 0x91;
    cc.regs[0x06] = 0xFF; cc.regs[0x07] = 0x04; cc.regs[0x08] = 0x45; cc.regs[0x0D] = 0x1E; cc.regs[0x0E] = 0xC4; cc.regs[0x0F] = 0xEC;
    cc.regs[0x10] = 0x8C; cc.regs[0x11] = 0x22; cc.regs[0x12] = 0x02; cc.regs[0x13] = 0x22; cc.regs[0x15] = 0x47; cc.regs[0x16] = 0x07;
    cc.regs[0x17] = 0x30; cc.regs[0x18] = 0x04; cc.regs[0x19] = 0x36; cc.regs[0x1A] = 0x6C; cc.regs[0x1B] = 0x03; cc.regs[0x1C] = 0x40;
    cc.regs[0x1D] = 0x91; cc.regs[0x1E] = 0x87; cc.regs[0x1F] = 0x6B; cc.regs[0x20] = 0xFB; cc.regs[0x21] = 0xB6; cc.regs[0x22] = 0x10;
    // FSCAL3 .. TEST0 (datasheet SWRS061, the reset values): FSCAL2 0x0A (VCO_CORE_H_EN = 0), TEST0 0x0B (VCO_SEL_CAL_EN = 1)
    cc.regs[0x23] = 0xA9; cc.regs[0x24] = 0x0A; cc.regs[0x25] = 0x20; cc.regs[0x26] = 0x0D; cc.regs[0x27] = 0x41; cc.regs[0x28] = 0x00;
    cc.regs[0x29] = 0x59; cc.regs[0x2A] = 0x7F; cc.regs[0x2B] = 0x3F; cc.regs[0x2C] = 0x88; cc.regs[0x2D] = 0x31; cc.regs[0x2E] = 0x0B;
    memset(cc.patable, 0, sizeof cc.patable); cc.patable[0] = 0xC6;
}

// ---- GDO0 (PB2) ----
// The level on PB2: what the chip drives (IOCFG0), or what the pin's own pull gives when nothing drives it.
static bool gdo0_level(bool* toggling) {
    *toggling = false;
    const SimPin* p = &pins[PIN_PB2];
    if(sim_ext.present && sim_ext.gdo0_wired && cc.state != CC_SLEEP) {
        const uint8_t cfg = cc.regs[0x02];
        const uint8_t fn = cfg & 0x3F;
        if(fn == 0x2F) return (cfg & 0x40) != 0;      // HW to 0: constant low, inverted: constant high
        if(fn != 0x2E) { *toggling = true; return false; } // any signal function: it toggles
    }
    return p->mode != GpioModeAnalog && p->pull == GpioPullUp;
}
static void gdo0_update(void) {
    bool toggling = false;
    const bool now = gdo0_level(&toggling);
    SimPin* p = &pins[PIN_PB2];
    if(p->cb != NULL && toggling) SIM_FAIL("EXTI bound to PB2 while GDO0 carries a toggling signal (IOCFG0 0x%02X)", cc.regs[0x02]);
    if(now && !gdo0_prev && p->cb != NULL && (p->mode == GpioModeInterruptRise || p->mode == GpioModeInterruptRiseFall)) {
        sim_ext_stats.gdo0_callbacks++;
        p->cb(p->cb_ctx);
    }
    gdo0_prev = now;
}

void furi_hal_gpio_init(const GpioPin* pin, const GpioMode mode, const GpioPull pull, const GpioSpeed speed) {
    (void)speed;
    const int id = pin_id(pin);
    if(id == PIN_PC3 && mode == GpioModeOutputPushPull && !handle_inited[1]) sim_ext_stats.pc3_driven++;
    pins[id].mode = mode; pins[id].pull = pull;
    if(id == PIN_PB2) gdo0_update();
}
void furi_hal_gpio_init_simple(const GpioPin* pin, const GpioMode mode) { furi_hal_gpio_init(pin, mode, GpioPullNo, GpioSpeedLow); }
void furi_hal_gpio_write(const GpioPin* pin, const bool state) {
    const int id = pin_id(pin);
    if(id == PIN_PC3 && pins[id].mode == GpioModeOutputPushPull && !handle_inited[1]) sim_ext_stats.pc3_driven++;
    pins[id].out = state;
}
bool furi_hal_gpio_read(const GpioPin* pin) {
    const int id = pin_id(pin);
    if(id == PIN_PA6) { // MISO: the chip's SO while it is selected, otherwise the pull-down of the SPI pin setup
        if(spi_current == NULL || !cc.selected) return false;
        if(cc.stuck) return true;
        return mono_ms_f() < cc.so_ready_ms;
    }
    if(id == PIN_RMISO) return spi_current == &furi_hal_spi_bus_handle_subghz && !int_selected; // a dead link: SO stays high
    if(id == PIN_PB2) {
        bool toggling;
        return (pins[id].mode == GpioModeAnalog) ? false : gdo0_level(&toggling);
    }
    return pins[id].out;
}
void furi_hal_gpio_add_int_callback(const GpioPin* pin, GpioExtiCallback cb, void* context) {
    if(pin_id(pin) != PIN_PB2) SIM_FAIL("EXTI callback on a pin the app has no reason to use");
    SimPin* p = &pins[PIN_PB2];
    if(p->cb != NULL) SIM_FAIL("EXTI line 2 already has a callback (the real HAL furi_check()s this)");
    if(p->mode != GpioModeInterruptRise && p->mode != GpioModeInterruptFall && p->mode != GpioModeInterruptRiseFall) SIM_FAIL("EXTI callback on a pin that is not in an interrupt mode");
    bool toggling = false;
    gdo0_prev = gdo0_level(&toggling);
    if(toggling) SIM_FAIL("EXTI bound to PB2 while GDO0 carries a toggling signal (IOCFG0 0x%02X)", cc.regs[0x02]);
    p->cb = cb; p->cb_ctx = context;
}
void furi_hal_gpio_remove_int_callback(const GpioPin* pin) {
    if(pin_id(pin) != PIN_PB2) SIM_FAIL("EXTI callback removed from an unexpected pin");
    if(pins[PIN_PB2].cb == NULL) SIM_FAIL("no EXTI callback to remove (the real HAL furi_check()s this)");
    pins[PIN_PB2].cb = NULL; pins[PIN_PB2].cb_ctx = NULL;
}

// ---- cortex timer (microseconds on the host's monotonic clock) ----
FuriHalCortexTimer furi_hal_cortex_timer_get(uint32_t timeout_us) {
    FuriHalCortexTimer t = {(uint32_t)(mono_ms_f() * 1000.0), timeout_us};
    return t;
}
// While the module wakes up or calibrates, the processor goes to another thread for EXT_HICCUP_US, just between a look at the chip and the
// look at the clock, once for every sim_ext_hiccups: the clock says "too late" and the chip has long been ready.
_Atomic int sim_ext_hiccups = 0;
#define EXT_HICCUP_US 12000U
bool furi_hal_cortex_timer_is_expired(FuriHalCortexTimer t) {
    if(__atomic_load_n(&sim_ext_hiccups, __ATOMIC_SEQ_CST) > 0 && spi_current != NULL && (cc.state == CC_CAL || mono_ms_f() < cc.so_ready_ms)) {
        __atomic_sub_fetch(&sim_ext_hiccups, 1, __ATOMIC_SEQ_CST);
        sim_sleep_us(EXT_HICCUP_US);
    }
    return (uint32_t)((uint32_t)(mono_ms_f() * 1000.0) - t.start) >= t.value;
}

// ---- the chip ----
#define CC_WAKE_MS  0.3 // power-down to SO low: the regulator and the crystal
#define CC_RESET_MS 0.05
static void cc_settle(void) { // a calibration ends by itself, whoever asks and however late
    if(cc.state != CC_CAL || mono_ms_f() < cc.cal_until_ms) return;
    cc.state = cc.after_cal;
    rx_since_ms = cc.cal_until_ms;
}
static uint8_t cc_status_byte(void) {
    const unsigned state = (cc.state == CC_CAL) ? 4U : (cc.state == CC_RX) ? 1U : 0U;
    return (uint8_t)(state << 4); // CHIP_RDYn = 0, no FIFO bytes
}
static bool cc_here(int hi) {
    return sim_ext.present && sim_ext.cs == hi && (!sim_ext.needs_5v || sim_otg_on) && (sim_ext.dead_after < 0 || cc.accesses < sim_ext.dead_after);
}
static void cc_record_tune(void) {
    const uint64_t word = ((uint64_t)cc.regs[0x0D] << 16) | ((uint64_t)cc.regs[0x0E] << 8) | cc.regs[0x0F];
    cc.freq_word = (uint32_t)word;
    const uint32_t real = (uint32_t)((word * 26000000ULL) / 65536ULL);
    // The synthesizer truncates: the carrier of a 6.25 kHz-grid channel sits up to 400 Hz below its nominal frequency. The log
    // and the receive filter use the nominal value when the real one is that close to the grid, like the internal model.
    uint32_t nominal = ((real + 3125U) / 6250U) * 6250U;
    if((nominal < real ? real - nominal : nominal - real) > 400U) nominal = real;
    if(nominal != cc.freq_nominal && cc.regs[0x25] == 0x3FU && cc.slept == slept) sim_ext_stats.breathless++;
    cc.slept = slept;
    cc.freq_nominal = nominal;
    pthread_mutex_lock(&rf_lock);
    if(sim_tune_count < SIM_MAX_TUNES) { sim_tunes[sim_tune_count].t_ms = sim_now_ms(); sim_tunes[sim_tune_count].freq = nominal; sim_tune_count++; }
    pthread_mutex_unlock(&rf_lock);
}
// A calibration of the synthesizer, as the model sees it (sim_pll_locks, core/vp_cc1101.h): FSCAL1 = 0x3F when the PLL did
// not lock; a module locks down to sim_ext.pll_lock_min_hz (0: everywhere the app tunes).
static void cc_calibrate(void) {
    if(cc.regs[0x2E] & 0x02U) sim_ext_stats.cals_auto++; else sim_ext_stats.cals_high++;
    if(((cc.regs[0x2E] & 0x02U) == 0U) != sim_ti_high(cc.freq_nominal)) sim_ext_stats.cals_off_rule++;
    const bool locked = sim_pll_locks(cc.freq_nominal, cc.regs[0x2E], cc.regs[0x24], sim_ext.pll_lock_min_hz, sim_ext.pll_bad_core, &sim_ext.pll_fail_next);
    cc.regs[0x25] = locked ? 0x1AU : 0x3FU;
    if(!locked) sim_ext_stats.unlocked_cals++;
}
static volatile double revived_ms = -1e9; // sim_ext_revive()
static void cc_strobe(uint8_t s) {
    switch(s) {
    case 0x30: // SRES
        sim_ext_stats.sres++;
        if(!sim_ext.ignore_sres) { cc_reset_regs(); cc.state = CC_IDLE; cc.so_ready_ms = mono_ms_f() + CC_RESET_MS; cc.freq_nominal = 0; gdo0_update(); }
        break;
    case 0x33: // SCAL
        if(cc.state != CC_IDLE) SIM_FAIL("SCAL outside IDLE (state %d)", cc.state);
        cc_record_tune(); cc_calibrate(); cc.state = CC_CAL; cc.after_cal = CC_IDLE; cc.cal_until_ms = mono_ms_f() + (PLL_CAL_US / 1000.0);
        break;
    case 0x34: // SRX
        if(cc.state == CC_IDLE) {
            if(((cc.regs[0x18] >> 4) & 3U) == 1U) { cc_calibrate(); cc.state = CC_CAL; cc.after_cal = CC_RX; cc.cal_until_ms = mono_ms_f() + (PLL_CAL_US / 1000.0); } // FS_AUTOCAL = 1
            else { cc.state = CC_RX; rx_since_ms = mono_ms_f(); }
        } else if(cc.state != CC_RX) SIM_FAIL("SRX in state %d", cc.state);
        break;
    case 0x36: cc.state = CC_IDLE; break; // SIDLE
    case 0x39: // SPWD
        if(cc.state != CC_IDLE) SIM_FAIL("SPWD outside IDLE (state %d)", cc.state);
        cc.pd_pending = true;
        break;
    case 0x3A: // SFRX: a module that came back between SIDLE and SFRX never got the SIDLE, and no app could know
        if(cc.state != CC_IDLE && mono_ms_f() - revived_ms > 20.0) SIM_FAIL("SFRX outside IDLE (state %d)", cc.state);
        break;
    case 0x3D: // SNOP: the app asks for the state, in a loop until the calibration is over (the host rests meanwhile)
        if(cc.state == CC_CAL) sim_sleep_us(PLL_CAL_US / 4U);
        break;
    default: SIM_FAIL("unexpected strobe 0x%02X: the app only receives (no STX, no FIFO, no wake-on-radio)", s);
    }
}
static uint8_t cc_read_status_reg(uint8_t addr) {
    switch(addr) {
    case 0x30: return 0x00; // PARTNUM
    case 0x31: return sim_ext.version;
    case 0x34: { // RSSI
        __atomic_add_fetch(&sim_rssi_reads, 1, __ATOMIC_RELAXED);
        __atomic_add_fetch(&sim_ext_stats.rssi_reads, 1, __ATOMIC_RELAXED);
        if(cc.state != CC_RX) {
            __atomic_add_fetch(&sim_rssi_reads_outside_rx, 1, __ATOMIC_RELAXED);
            __atomic_add_fetch(&sim_ext_stats.rssi_reads_outside_rx, 1, __ATOMIC_RELAXED);
            return cc.last_rssi; // a real chip returns the last latched value
        }
        cc.last_rssi = (uint8_t)(int8_t)rf_level_steps(cc.freq_nominal);
        if(cc.regs[0x25] == 0x3FU) { // no lock: the receiver hears whatever the free-running VCO lands on (a strong level)
            __atomic_add_fetch(&sim_ext_stats.rssi_reads_unlocked, 1, __ATOMIC_RELAXED);
            cc.last_rssi = (uint8_t)68U; // -40 dBm
        }
        if(sim_ext.die_after_rssi) { // this read is the last one the module answers: the next access finds nobody
            sim_ext.die_after_rssi = false;
            sim_ext.dead_after = cc.accesses;
            sim_ext_stats.deaths_after_rssi++;
        }
        return cc.last_rssi;
    }
    case 0x35: return (uint8_t)((cc.state == CC_RX) ? 0x0D : (cc.state == CC_CAL) ? 0x08 : 0x01); // MARCSTATE
    default: return 0x00;
    }
}
static uint8_t cc_byte(uint8_t tx) {
    cc_settle();
    const uint8_t status = cc_status_byte();
    switch(cc.phase) {
    case PH_HEADER:
        cc.addr = tx & 0x3F; cc.rd = (tx & 0x80) != 0; cc.burst = (tx & 0x40) != 0; cc.k = 0;
        if(cc.addr >= 0x30 && cc.addr <= 0x3D) {
            if(cc.burst) {
                if(!cc.rd) SIM_FAIL("status register 0x%02X written", cc.addr);
                cc.phase = PH_STATUS;
            } else {
                cc_strobe(cc.addr); // without the burst bit this address is a strobe, a status register read cannot be made this way
            }
        } else if(cc.addr == 0x3E) {
            cc.phase = PH_PATABLE;
        } else if(cc.addr <= 0x2E) {
            cc.phase = PH_CONFIG;
        } else {
            SIM_FAIL("access to register 0x%02X (FIFO / unused): the app never uses the FIFO", cc.addr);
        }
        return status;
    case PH_CONFIG: {
        const uint8_t reg = (uint8_t)(cc.addr + (cc.burst ? cc.k : 0));
        if(reg > 0x2E) SIM_FAIL("burst access runs past the configuration registers");
        uint8_t ret = status;
        if(cc.rd) {
            ret = cc.regs[reg];
            if(sim_ext.corrupt_reg == reg) ret ^= 0x01U; // a register that does not read back as written
        } else {
            if(cc.state != CC_IDLE) SIM_FAIL("configuration register 0x%02X written outside IDLE (state %d)", reg, cc.state);
            cc.regs[reg] = tx;
            if(reg == 0x24 || reg == 0x2E) sim_ext_stats.vco_writes++;
            if(reg == 0x02) gdo0_update();
        }
        cc.k++;
        if(!cc.burst) cc.phase = PH_HEADER;
        return ret;
    }
    case PH_STATUS: {
        const uint8_t ret = cc_read_status_reg(cc.addr);
        cc.phase = PH_HEADER;
        return ret;
    }
    default: { // PH_PATABLE
        if(cc.k >= 8) SIM_FAIL("PATABLE access runs past 8 bytes");
        uint8_t ret = status;
        if(cc.rd) ret = cc.patable[cc.k]; else cc.patable[cc.k] = tx;
        cc.k++;
        if(!cc.burst) cc.phase = PH_HEADER;
        return ret;
    }
    }
}

// ---- the internal chip over SPI: single register accesses between two firmware calls, the VCO core written, FSCAL1 read ----
static void int_trx(const uint8_t* tx, uint8_t* rx, size_t size) {
    if(!int_selected) SIM_FAIL("bytes clocked to the internal chip while its SO is high (the app must wait for SO to fall)");
    if(radio_state == RADIO_SLEEP || !radio_loaded) SIM_FAIL("SPI access of the internal chip before its preset / while it sleeps");
    for(size_t i = 0; i < size; i++) {
        rx[i] = (uint8_t)((radio_state == RADIO_RX) ? 0x10U : 0x00U);
        if(int_header) {
            int_addr = tx[i] & 0x3FU; int_read = (tx[i] & 0x80U) != 0U;
            if((tx[i] & 0x40U) != 0U || int_addr > 0x2EU) SIM_FAIL("internal chip: burst / strobe / status access 0x%02X (the firmware does those)", tx[i]);
            int_header = false;
        } else {
            if(int_read) {
                rx[i] = sim_int.regs[int_addr];
                if(int_addr == 0x25) sim_int.fscal1_reads++;
            } else {
                if(radio_state != RADIO_IDLE) SIM_FAIL("internal chip: register 0x%02X written outside IDLE", int_addr);
                sim_int.regs[int_addr] = tx[i];
                if(int_addr == 0x24 || int_addr == 0x2E) sim_int.vco_writes++; else sim_int.other_writes++;
            }
            int_header = true;
        }
    }
}

// ---- SPI bus handles and transfers ----
void furi_hal_spi_bus_handle_init(const FuriHalSpiBusHandle* h) {
    const int hi = handle_index(h);
    if(hi == 2) SIM_FAIL("the app initialized the internal chip's SPI handle (the firmware owns it)");
    handle_inited[hi] = true;
    pins[pin_id(h->cs)].mode = GpioModeOutputPushPull; pins[pin_id(h->cs)].out = true;
}
void furi_hal_spi_bus_handle_deinit(const FuriHalSpiBusHandle* h) {
    const int hi = handle_index(h);
    if(hi == 2) SIM_FAIL("the app deinitialized the internal chip's SPI handle (the firmware owns it)");
    if(spi_current == h) SIM_FAIL("SPI handle deinitialized while it is acquired");
    handle_inited[hi] = false;
    pins[pin_id(h->cs)].mode = GpioModeAnalog; pins[pin_id(h->cs)].out = false;
}
void furi_hal_spi_acquire(const FuriHalSpiBusHandle* h) {
    const int hi = handle_index(h);
    if(!handle_inited[hi]) SIM_FAIL("SPI acquire on a handle that was not initialized (furi_hal_spi_bus_handle_init)");
    if(spi_current != NULL) SIM_FAIL("SPI bus acquired twice (the real HAL blocks forever / furi_check()s)");
    spi_current = h;
    if(hi == 2) { sim_int.spi_attempts++; int_selected = !sim_int.spi_dead; int_header = true; return; }
    pins[pin_id(h->cs)].out = false; // Activate: CS low
    pins[PIN_PA6].mode = pins[PIN_PA7].mode = pins[PIN_PB3].mode = GpioModeAltFunctionPushPull;
    cc.selected = false;
    if(cc_here(hi)) {
        cc.accesses++; sim_ext_stats.accesses++;
        cc.selected = true; cc.phase = PH_HEADER;
        cc.stuck = sim_ext.so_stuck_high; // decided at CS fall and valid for the whole access: the bus never changes in the middle of a transfer
        const int flap = sim_ext.flap_percent;
        if(flap > 0) {
            static uint32_t flap_seed = 0x9E3779B9u;
            flap_seed = flap_seed * 1664525u + 1013904223u;
            if((int)((flap_seed >> 16) % 100U) < flap) { cc.stuck = true; sim_ext_stats.flapped++; }
        }
        if(cc.state == CC_SLEEP) { cc_reset_regs(); cc.state = CC_IDLE; cc.so_ready_ms = mono_ms_f() + CC_WAKE_MS; sim_ext_stats.wakes++; gdo0_update(); }
        if(hi == 1 && !(pins[PIN_PA4].mode == GpioModeOutputPushPull && pins[PIN_PA4].out)) sim_ext_stats.cs_conflicts++; // the other CS must be held high
    } else {
        sim_ext_stats.empty_acquires++;
        if(sim_ext.present && sim_ext.cs == hi) cc.accesses++; // a chip that stopped answering still counts the accesses
    }
}
void furi_hal_spi_release(const FuriHalSpiBusHandle* h) {
    handle_index(h);
    if(spi_current != h) SIM_FAIL("SPI release without a matching acquire");
    if(h == &furi_hal_spi_bus_handle_subghz) { int_selected = false; spi_current = NULL; return; }
    if(cc.selected) {
        cc.selected = false;
        cc.stuck = false;
        if(cc.pd_pending) { cc.state = CC_SLEEP; cc.pd_pending = false; sim_ext_stats.power_downs++; gdo0_update(); }
    }
    pins[pin_id(h->cs)].out = true; // Deactivate: CS high
    pins[PIN_PA6].mode = pins[PIN_PA7].mode = pins[PIN_PB3].mode = GpioModeAnalog;
    spi_current = NULL;
}
bool furi_hal_spi_bus_trx(const FuriHalSpiBusHandle* h, const uint8_t* tx, uint8_t* rx, size_t size, uint32_t timeout) {
    handle_index(h);
    if(spi_current != h) SIM_FAIL("SPI transfer without acquire (the real HAL furi_check()s this)");
    if(size == 0 || tx == NULL || rx == NULL) SIM_FAIL("SPI transfer: bad arguments (size %zu)", size);
    if(timeout == 0) SIM_FAIL("SPI timeout must be > 0");
    if(h == &furi_hal_spi_bus_handle_subghz) { int_trx(tx, rx, size); return true; }
    if(!cc.selected) { // no chip answers: SO is pulled down, every byte reads 0
        if(tx[0] & 0x80U) sim_ext_stats.probe_reads++; else sim_ext_stats.empty_writes++;
        memset(rx, 0, size);
        return true;
    }
    if(mono_ms_f() < cc.so_ready_ms || cc.stuck) SIM_FAIL("SPI clocked while SO is still high: the chip is not ready (the app must wait for SO to fall)");
    for(size_t i = 0; i < size; i++) rx[i] = cc_byte(tx[i]);
    return true;
}

// ---- test access ----
// A chip the app cannot talk to cannot be told to sleep, and the app must not try: a VERSION that is not a CC1101's (another
// device, nothing is ever written to it) and a bus that holds SO high (no byte may be clocked).
bool sim_ext_sleeping_or_absent(void) {
    const bool is_cc1101 = (sim_ext.version == 0x14) || (sim_ext.version == 0x04);
    return !sim_ext.present || !is_cc1101 || sim_ext.so_stuck_high || cc.state == CC_SLEEP || (sim_ext.needs_5v && !sim_otg_on); // no 5 V: no current drawn
}
const uint8_t* sim_ext_regs(void) { return cc.regs; }
const uint8_t* sim_ext_patable(void) { return cc.patable; }
int sim_ext_state(void) { return cc.state; }
uint32_t sim_ext_freq_word(void) { return cc.freq_word; }
int sim_gpio_mode(int pin) { return (int)pins[pin].mode; }
bool sim_gpio_out(int pin) { return pins[pin].out; }
bool sim_gpio_callback_bound(int pin) { return pins[pin].cb != NULL; }
bool sim_gpio_is_analog(int pin) { return pins[pin].mode == GpioModeAnalog; }
bool sim_gpio_is_output(int pin) { return pins[pin].mode == GpioModeOutputPushPull || pins[pin].mode == GpioModeOutputOpenDrain; }
bool sim_spi_handle_initialised(int index) { return handle_inited[index]; }
bool sim_spi_held(void) { return spi_current != NULL; }
int sim_ext_accesses(void) { return cc.accesses; }
// The module stops answering now (a module pulled out of the socket, a broken wire): later accesses read zeros.
void sim_ext_kill(void) { sim_ext.dead_after = cc.accesses; }
// The module dies in the middle of a window: it serves one more RSSI read, then every access reads zeros.
void sim_ext_kill_after_rssi(void) { sim_ext.die_after_rssi = true; }
// The module answers again.
void sim_ext_revive(void) { revived_ms = mono_ms_f(); sim_ext.dead_after = -1; sim_ext.die_after_rssi = false; }
// A module that another program left awake and configured (receiving, GDO0 toggling, its own filter and frequency).
void sim_ext_set_foreign(void) {
    cc.state = CC_RX; cc.so_ready_ms = 0.0;
    cc.regs[0x02] = 0x0D; cc.regs[0x10] = 0x12; cc.regs[0x0D] = 0x10; cc.regs[0x0E] = 0xB1; cc.regs[0x0F] = 0x3B; cc.regs[0x18] = 0x14;
}
void sim_ext_configure(bool present, int cs) {
    sim_ext = (SimExt){.present = present, .cs = cs, .version = 0x14, .gdo0_wired = true, .so_stuck_high = false, .dead_after = -1, .corrupt_reg = -1, .ignore_sres = false, .needs_5v = false,
                       .pll_lock_min_hz = 0U, .pll_fail_next = 0, .pll_bad_core = SIM_CORE_NONE};
}
void sim_ext_reset(void) {
    memset(pins, 0, sizeof pins);
    for(int i = 0; i < PIN_COUNT; i++) pins[i].mode = GpioModeAnalog; // the state of the GPIO header after a reset
    memset(handle_inited, 0, sizeof handle_inited);
    handle_inited[2] = true; int_selected = false; int_header = true;
    spi_current = NULL; gdo0_prev = false; sim_ext_hiccups = 0;
    memset(&cc, 0, sizeof cc);
    cc_reset_regs(); cc.state = CC_SLEEP;
    memset(&sim_ext_stats, 0, sizeof sim_ext_stats);
    sim_ext_configure(false, 0);
    const char* env = getenv("SIM_EXT"); // SIM_EXT=pa4 / pc3: the whole suite runs on the external radio
    if(env != NULL && strcmp(env, "pa4") == 0) { sim_ext.present = true; sim_ext.cs = 0; }
    if(env != NULL && strcmp(env, "pc3") == 0) { sim_ext.present = true; sim_ext.cs = 1; }
}
