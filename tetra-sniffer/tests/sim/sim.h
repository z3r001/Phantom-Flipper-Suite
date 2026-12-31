#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#ifndef SIM_NO_API
#include "hdr/sim_api.h"
#endif

#define SIM_MAX_NOTIFICATIONS 512
#define SIM_MAX_CARRIERS 16
#define SIM_MAX_TUNES 200000

typedef struct { uint32_t t_ms; char names[1024]; } SimNotification;
/* on the air for on_ms of every period_ms (0: always); freq 0: heard on every channel; from_ms, until_ms: when it begins and ends on the monotonic clock (0 = at once, never) */
typedef struct { uint32_t freq; int dbm; double on_ms, period_ms; bool active; double from_ms, until_ms; } SimCarrier;
typedef struct { uint32_t t_ms; uint32_t freq; } SimTune;
typedef struct {
    int nstr; int x[64], y[64]; int font[64]; char text[64][64];  /* every string of the frame: where, which font, what */
    int nicons; int icon_x[48], icon_y[48]; char icon_name[48][16]; /* every icon of the frame: where, which (images/<name>.png) */
    int violations; char violation_text[256];
    uint8_t px[64][128];
} SimFrame;

/* the speaker: every HAL call of the app, with the time, in order (4096 entries) */
typedef struct { uint32_t t_ms; int op; /* 0 start, 1 set_volume, 2 stop, 3 acquire, 4 release */ float freq, vol; } SimSpeakerEvent;
#define SIM_SPEAKER_MAX 8192
extern SimSpeakerEvent sim_speaker_log[SIM_SPEAKER_MAX];
extern int sim_speaker_events;
extern volatile bool sim_speaker_held;       /* acquired and not yet released */
extern volatile bool sim_speaker_running;    /* the PWM timer is on (a sound is audible) */
extern volatile bool sim_speaker_unavailable; /* test switch: acquire() fails, as if another app owned the speaker */
void sim_speaker_reset(void);
extern int sim_verbose;
extern char sim_launch_path[128]; /* the path the "loader" gives for the running .fap ("" = launched by name) */
extern char sim_enqueued_launch[128]; /* the path the app asked the loader to start once it ended ("" = none) */
extern int sim_enqueued_launches; /* how many times it asked */
/* The USART of the header (the GPS) and the expansion service */
extern volatile bool sim_serial_held_by_other; /* another program holds the USART: acquire gives NULL */
extern uint32_t sim_serial_baud;
extern int sim_serial_acquires, sim_serial_releases, sim_expansion_disabled;
extern int sim_stream_reads; // times a thread came back from furi_stream_buffer_receive(): each one is a wake-up of the reader
int sim_serial_feed(const char* bytes, size_t length); /* the module sends: each byte one receive interrupt */
bool sim_serial_is_free(void);
extern char sim_log_text[65536];
bool sim_log_contains(const char* needle);
bool sim_log_has_line(const char* line); /* one whole line of the log */ /* thread-safe */
void sim_log_clear(void);
extern int sim_log_errors;
extern char sim_log_last_error[120];
extern int sim_levels_early; /* levels the app took before they were valid (rf_level_steps) */
extern volatile bool sim_tunes_late; /* every tune begins somewhere in its tick instead of at its start, as when another thread had the processor */
extern _Atomic int sim_ext_hiccups; /* so many waits for the external chip lose the processor for 12 ms */
/* test knob: the app thread that logs a line containing sim_log_stall_needle sleeps sim_log_stall_ms right after it, which holds
   one step of the app still so that a window between two of its steps is the same in every run. Set before the app starts. */
extern const char* sim_log_stall_needle;
extern unsigned sim_log_stall_ms;
extern SimNotification sim_notifications[SIM_MAX_NOTIFICATIONS];
extern int sim_notification_count;
extern SimCarrier sim_carriers[SIM_MAX_CARRIERS];
extern double sim_noise_dbm;
extern double sim_rf_overload_db_per_khz;
extern SimTune sim_tunes[SIM_MAX_TUNES];
extern int sim_tune_count;
extern int sim_rssi_reads, sim_rssi_reads_outside_rx;
extern _Atomic unsigned long sim_mutex_acquires; /* every furi_mutex_acquire() so far */
extern char sim_sd_root[256];
extern int sim_fail_rename, sim_fail_write, sim_fail_mkdir;
extern volatile int sim_fail_remove; /* the card refuses every deletion */
extern bool sim_rtc_valid; /* false: the RTC reads 2000-01-01 00:00:00, the value of a clock that was never set */
extern uint16_t sim_rtc_year;
extern uint8_t sim_rtc_month, sim_rtc_day, sim_rtc_hour, sim_rtc_minute, sim_rtc_second;
extern volatile bool sim_rtc_stealth; /* the Flipper's own Stealth Mode is on */
extern int sim_sd_missing; /* storage_sd_status() reports no card */
extern uint64_t sim_sd_free; /* bytes storage_common_fs_info() reports as free */
extern long sim_report_write_budget; /* bytes a write to reports/ may still take before it fails short; -1 = unlimited */
extern int sim_report_write_delay_ms; /* a slow card: each write to reports/ takes this long */
extern int sim_write_delay_ms; /* ... each write to any file */
extern int sim_fail_report_sync;
extern int sim_fail_trace_write, sim_fail_trace_sync; /* only the run trace (trace.txt) fails: a write / a sync is refused */
extern volatile int sim_trace_writes, sim_trace_syncs, sim_trace_unsynced, sim_trace_max_unsynced; /* lines of trace.txt written / synced; the most lines ever written and not yet synced */
extern volatile int sim_crumb_writes; /* how often lastrun.txt was opened for writing */
extern volatile int sim_mkdir_calls, sim_dir_opens; /* how often a folder was made (or found there), how often one was read */
extern int sim_fail_truncate; /* the card refuses to cut a file */
extern int sim_cut_in_rename; /* rename: delete the destination, then fail (power cut / card lost in between) */

uint32_t sim_now_ms(void);
void sim_tick_wrap_in(uint32_t ms); /* the tick counter wraps `ms` from now; every scenario starts with 2000 */
void sim_tick_jump(uint32_t ms); /* the tick counter moves forward by `ms` at once (thread safe) */
int sim_count_notifications(const char* needle);
int sim_count_notifications_exact(const char* names);
void sim_clear_notifications(void);
void sim_set_carrier(int slot, uint32_t freq, int dbm, bool burst, bool active);
/* The clicks of a motor or a switch: on_ms every period_ms, on every channel at once. */
void sim_set_clicks(int slot, int dbm, double on_ms, double period_ms, bool active);
/* A transmission that starts now and ends by itself after `duration_ms` (burst = a TETRA slot burst every frame). */
void sim_transmit(int slot, uint32_t freq, int dbm, bool burst, double duration_ms);
/* Number of times the app tuned to a frequency of the given class (data = inside 384.000-385.000 MHz) since the last reset. */
int sim_count_tunes_in(uint32_t lo_hz, uint32_t hi_hz);
int sim_radio_is_sleeping(void); /* the internal chip and, when one is wired, the external chip */
void sim_radio_reset(void);

/* ---- the external CC1101 (AIO board) on the GPIO header: tests/sim/sim_ext_radio.inc ---- */
typedef struct {
    bool present;       /* a CC1101 is wired */
    int cs;             /* 0: its CS is on PA4 (pin 4), 1: on PC3 (pin 7) */
    uint8_t version;    /* the VERSION register (0x14; 0x04 = first silicon) */
    bool gdo0_wired;    /* GDO0 reaches PB2 */
    _Atomic bool so_stuck_high; /* SO never falls: a bus held high (set and cleared by the scenario thread while the radio worker runs) */
    _Atomic int dead_after; /* the chip stops answering after this many SPI accesses (-1: never); written by the scenario and the chip model */
    _Atomic int flap_percent; /* a loose wire: at every CS fall SO is held high for that whole access with this probability (percent); the access is refused by the app's SO wait, no byte is clocked */
    _Atomic bool die_after_rssi; /* the chip stops answering right after the next RSSI read it serves (the module dies in the middle of a window) */
    int corrupt_reg;    /* a configuration register that reads back wrong (-1: none) */
    bool ignore_sres;   /* SRES is not executed */
    bool needs_5v;      /* the board feeds the module from the 5 V of pin 1: without OTG it does not answer at all */
    uint32_t pll_lock_min_hz; /* the synthesizer locks from this frequency up (0: everywhere); FSCAL1 = 0x3F below it */
    _Atomic int pll_fail_next; /* the next calibrations that do not lock, wherever they are */
    int pll_bad_core; /* SIM_CORE_*: a VCO setting that never locks on this module */
} SimExt;
/* A VCO setting (TEST0 / FSCAL2) that never locks: the calibration's own choice (TEST0 0x0B), the forced high core (0x09 / 0x2A) */
enum { SIM_CORE_NONE = 0, SIM_CORE_AUTO_BAD, SIM_CORE_HIGH_BAD };
/* The internal CC1101 as the app reaches it over SPI (furi_hal_spi_bus_handle_subghz): the VCO core and FSCAL1 only */
typedef struct {
    uint8_t regs[0x2F];  /* the configuration registers (reset values, then the preset) */
    int vco_writes;      /* writes of TEST0 / FSCAL2 */
    int other_writes;    /* writes of any other register over SPI: must stay 0 (the firmware owns them) */
    int fscal1_reads;
    int unlocked_cals;   /* calibrations (set_frequency_and_path) that did not lock */
    int rssi_reads_unlocked; /* RSSI reads while the PLL was not locked: must stay 0 */
    int pll_bad_core;    /* SIM_CORE_* */
    _Atomic int pll_fail_next; /* the next calibrations that do not lock */
    _Atomic bool spi_dead; /* the app's own SPI accesses of the internal chip fail (SO never falls) */
    int tunes_high;      /* tunes with the forced high core */
    int tunes_auto;      /* tunes with the calibration's own choice */
    int tunes_off_rule;  /* tunes with the other setting than TI's for that frequency (the fallback) */
    int spi_attempts;    /* the app's SPI accesses of the internal chip (answered or not) */
} SimInt;
extern SimInt sim_int;
extern SimExt sim_ext;
extern _Atomic bool sim_otg_on; /* 5 V on the GPIO header: the rail the module sees (the charger's OTG output) */
extern _Atomic bool sim_otg_requested; /* ... asked of the power service (power_is_otg_enabled) */
extern _Atomic bool sim_otg_foreign; /* ... switched on by another program through the HAL, without the service */
extern _Atomic int sim_otg_switch_ons, sim_otg_switch_offs; /* how often the app asked the service to switch it on / off */
void sim_otg_set(bool requested, bool foreign); /* the 5 V before the start: a request to the service, a rail switched on outside it */
typedef struct {
    int accesses;       /* SPI accesses (acquire .. release) answered by the chip */
    int wakes;          /* power-down -> IDLE */
    int sres;           /* SRES strobes received */
    int power_downs;    /* SPWD executed (CS went high after it) */
    int empty_acquires; /* accesses on a wiring where no chip answered */
    int probe_reads;    /* ... of which the first byte was a read header */
    int empty_writes;   /* ... of which the first byte was a write or a strobe: must stay 0 (a probe only reads) */
    int gdo0_callbacks; /* EXTI callback calls */
    int cs_conflicts;   /* chip on PC3 accessed while PA4 was not held high */
    int pc3_driven;     /* PC3 driven as an output while it was not the chip select (some E07 modules switch their amplifier with it) */
    int flapped;        /* accesses in which the flapping bus held SO high (sim_ext.flap_percent) */
    int rssi_reads;
    int rssi_reads_outside_rx;
    int deaths_after_rssi; /* times the module stopped answering right after an RSSI read (sim_ext_kill_after_rssi) */
    int unlocked_cals;  /* calibrations that did not lock the PLL */
    int breathless;     /* tunes begun after one without a lock although the thread had not slept since: must stay 0 */
    int rssi_reads_unlocked; /* RSSI reads while the PLL was not locked: must stay 0 (the app measures only a locked channel) */
    int vco_writes;     /* writes of TEST0 / FSCAL2 */
    int cals_high;      /* calibrations with the forced high core */
    int cals_auto;      /* calibrations with the calibration's own choice */
    int cals_off_rule;  /* calibrations with the other setting than TI's for that frequency (the fallback) */
} SimExtStats;
extern SimExtStats sim_ext_stats;
bool sim_ext_sleeping_or_absent(void);
const uint8_t* sim_ext_regs(void);    /* the 0x40 configuration registers of the model */
const uint8_t* sim_ext_patable(void); /* its 8 PATABLE bytes */
int sim_ext_state(void);              /* 0 sleep, 1 idle, 2 rx, 3 calibrating */
uint32_t sim_ext_freq_word(void);     /* FREQ2:FREQ1:FREQ0 at the last SCAL */
int sim_gpio_mode(int pin);           /* GpioMode of pin 0 PA4, 3 PB2, 5 PC3 */
bool sim_gpio_out(int pin);
bool sim_gpio_callback_bound(int pin);
bool sim_gpio_is_analog(int pin);
bool sim_gpio_is_output(int pin);
bool sim_spi_handle_initialised(int index); /* 0: furi_hal_spi_bus_handle_external, 1: ..._extra */
bool sim_spi_held(void);
void sim_ext_reset(void);
void sim_ext_configure(bool present, int cs); /* the module of the scenario: wiring, with every fault switched off (ignores SIM_EXT) */
void sim_ext_kill(void);                      /* from now on the module answers nothing (reads zeros) */
void sim_ext_kill_after_rssi(void);           /* the module answers nothing from the access after the next RSSI read: it dies inside a window */
void sim_ext_revive(void);
void sim_ext_set_foreign(void);               /* the module is awake and configured by another program */
int sim_ext_accesses(void);
int sim_records_open(void);
int sim_gui_record_open(void);
int sim_text_width(int font, const char* s);
int sim_current_view(void);
int sim_log_count(const char* needle); /* occurrences in the log, read under its lock */
int sim_view_registered(int id); /* 1 while the view is added to the dispatcher, 0 once removed, -1 without a dispatcher */
/* The heap of the app as the firmware's heap would hold it (sim_impl.c, "the heap of the app"): bytes live now, the most since
   the last reset, the app's own blocks alive; the Views alive */
extern volatile size_t sim_heap_max_block; /* what memmgr_heap_get_max_free_block() answers (80000 by default) */
long sim_heap_live(void);
long sim_heap_peak(void);
long sim_heap_blocks(void);
void sim_heap_reset_peak(void);
void sim_heap_reset(void); /* reset_world: a new scenario counts from zero */
int sim_views_live(void);
void sim_inject_key(int key, int type);
void sim_tap(int key);
void sim_hold(int key, int repeats);
bool sim_get_frame(SimFrame* out);
int sim_frames_drawn(void);
bool sim_first_frame(int id, SimFrame* out); /* the picture with which view `id` came to the screen; false while it is not there or not drawn */
int sim_view_commits(int id); /* how often the app has written the model of view `id`, shown or not */
// The system asks the app to end ("loader close" on the command line, a phone or a PC over RPC): the event loop stops, whatever is shown.
void sim_close_from_outside(void);
bool sim_frame_has(const SimFrame* f, const char* needle);
bool sim_wait_frame_text(const char* needle, int timeout_ms);
/* A copy of the model of view `id` (taken under the model's lock); returns the model's size (0: no such view), copies only
   when it fits `cap`. The scenarios read the settings screen through it (tests/sim/scenarios_settings.inc). */
size_t sim_view_model_copy(int id, void* out, size_t cap);
/* The file browser of Upload CSV: the answer the owner gives ("" = Back), how long the browser stays open, what it was asked */
extern char sim_dialog_answer[256];
extern int sim_dialog_delay_ms;
void sim_dialog_set(const char* answer, int delay_ms); /* the answer and the delay of the next browser, under its lock */
void sim_dialog_seen(char* extension, size_t extension_cap, char* base, size_t base_cap, bool* hide_ext); /* what the last browser was shown */
extern volatile int sim_dialog_calls;
extern char sim_dialog_extension[16], sim_dialog_base[64];
extern bool sim_dialog_hide_ext;

/* ---- NFC: a phone next to the Flipper (tests/sim/sim_nfc.inc) ---- */
extern volatile bool sim_nfc_busy; /* another program holds the NFC chip */
bool sim_nfc_on(void);  /* the Flipper answers as a tag */
int sim_nfc_starts(void);
/* The phone reads the NDEF message into `out`: its length, or the step that failed (below 0). It goes away after `stop_after` bytes (-1: reads all). */
int sim_phone_reads(char* out, size_t cap, int stop_after);
