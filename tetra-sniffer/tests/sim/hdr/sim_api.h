#pragma once
// Host simulation of the subset of the Furi / Flipper API used by tetra_sniffer.c.
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

#define UNUSED(x) ((void)(x))
// furi/core/check.h: a failed check crashes the device; the simulation stops with the expression and the place
void sim_furi_check_failed(const char* expression, const char* file, int line);
#define furi_check(x) do { if(!(x)) sim_furi_check_failed(#x, __FILE__, __LINE__); } while(0)
#define FuriWaitForever 0xFFFFFFFFU

// target uint32_t is `unsigned long` (newlib/ARM): the sim strips the `l` modifiers instead
int sim_snprintf(char* buf, size_t cap, const char* fmt, ...);
#define snprintf sim_snprintf
void sim_log(int level, const char* tag, const char* fmt, ...);
#define FURI_LOG_E(tag, ...) sim_log(0, tag, __VA_ARGS__)
#define FURI_LOG_W(tag, ...) sim_log(1, tag, __VA_ARGS__)
#define FURI_LOG_I(tag, ...) sim_log(2, tag, __VA_ARGS__)

// ---- mutex / thread / time ----
typedef struct FuriMutex FuriMutex;
typedef enum { FuriMutexTypeNormal, FuriMutexTypeRecursive } FuriMutexType;
typedef enum { FuriStatusOk = 0, FuriStatusError = -1, FuriStatusErrorTimeout = -2 } FuriStatus;
FuriMutex* furi_mutex_alloc(FuriMutexType type);
void furi_mutex_free(FuriMutex* m);
FuriStatus furi_mutex_acquire(FuriMutex* m, uint32_t timeout);
FuriStatus furi_mutex_release(FuriMutex* m);

typedef struct FuriThread FuriThread;
typedef int32_t (*FuriThreadCallback)(void* context);
/* The states of furi/core/thread.h (Momentum API 87.1), in its order. Stopped: set after the callback returned (on the device by
   the TCB cleanup of the system thread, without a join); a stopped thread may be joined and freed. */
typedef enum {
    FuriThreadStateStopped,
    FuriThreadStateStopping,
    FuriThreadStateStarting,
    FuriThreadStateRunning,
} FuriThreadState;
FuriThreadState furi_thread_get_state(FuriThread* thread);
FuriThread* furi_thread_alloc_ex(const char* name, uint32_t stack, FuriThreadCallback cb, void* ctx);
void furi_thread_start(FuriThread* t);
FuriStatus furi_thread_join(FuriThread* t);
void furi_thread_free(FuriThread* t);
void furi_thread_yield(void);
/* The priorities of furi/core/thread.h (the WAV player asks for High); the simulation records the request only */
typedef enum {
    FuriThreadPriorityIdle = 1,
    FuriThreadPriorityLowest = 14,
    FuriThreadPriorityLow = 15,
    FuriThreadPriorityNormal = 16,
    FuriThreadPriorityHigh = 17,
    FuriThreadPriorityHighest = 18,
} FuriThreadPriority;
void furi_thread_set_priority(FuriThread* thread, FuriThreadPriority priority);
typedef void* FuriThreadId;
FuriThreadId furi_thread_get_id(FuriThread* t);
FuriThreadId furi_thread_get_current_id(void);
uint32_t furi_thread_get_stack_space(FuriThreadId id); /* the free-stack watermark in bytes */
size_t memmgr_get_free_heap(void);
size_t memmgr_get_minimum_free_heap(void);
size_t memmgr_heap_get_max_free_block(void);
size_t memmgr_get_total_heap(void);
uint32_t furi_thread_flags_set(FuriThreadId id, uint32_t flags);
uint32_t furi_thread_flags_wait(uint32_t flags, uint32_t options, uint32_t timeout);
typedef enum {
    FuriFlagWaitAny = 0x00000000U,
    FuriFlagWaitAll = 0x00000001U,
    FuriFlagNoClear = 0x00000002U,
    FuriFlagError = 0x80000000U,
    FuriFlagErrorTimeout = 0xFFFFFFFEU,
} FuriFlag;

// The timers of furi/core/timer.h: the callbacks run in ONE timer service thread of their own (the firmware's Timer Service
// task), never in the caller's; furi_timer_flush() returns once the service holds no callback any more
typedef struct FuriTimer FuriTimer;
typedef void (*FuriTimerCallback)(void* context);
typedef enum { FuriTimerTypeOnce = 0, FuriTimerTypePeriodic = 1 } FuriTimerType;
FuriTimer* furi_timer_alloc(FuriTimerCallback func, FuriTimerType type, void* context);
void furi_timer_free(FuriTimer* instance);
FuriStatus furi_timer_start(FuriTimer* instance, uint32_t ticks);
FuriStatus furi_timer_stop(FuriTimer* instance);
uint32_t furi_timer_is_running(FuriTimer* instance);
void furi_timer_flush(void);
extern _Atomic int sim_timer_callbacks; // callbacks run so far (all timers)

// the speaker HAL (applications may use only these)
bool furi_hal_speaker_acquire(uint32_t timeout);
void furi_hal_speaker_release(void);
bool furi_hal_speaker_is_mine(void);
void furi_hal_speaker_start(float frequency, float volume);
void furi_hal_speaker_set_volume(float volume);
void furi_hal_speaker_stop(void);

void furi_delay_ms(uint32_t ms);
void furi_delay_tick(uint32_t ticks);
uint32_t furi_get_tick(void);
static inline uint32_t furi_ms_to_ticks(uint32_t ms) { return ms; }

#define RECORD_NOTIFICATION "notification"
#define RECORD_STORAGE "storage"
#define RECORD_GUI "gui"
#define RECORD_POWER "power"
#define RECORD_DIALOGS "dialogs"
void* furi_record_open(const char* name);
void furi_record_close(const char* name);

// ---- power service: 5 V on pin 1 of the GPIO header (OTG); the firmware's call waits until the service has switched it ----
typedef struct Power Power;
void power_enable_otg(Power* power, bool enable);
bool power_is_otg_enabled(Power* power);
bool furi_hal_power_is_otg_enabled(void);

// ---- input ----
typedef enum { InputKeyUp, InputKeyDown, InputKeyRight, InputKeyLeft, InputKeyOk, InputKeyBack, InputKeyMAX } InputKey;
typedef enum { InputTypePress, InputTypeRelease, InputTypeShort, InputTypeLong, InputTypeRepeat, InputTypeMAX } InputType;
typedef struct { uint32_t sequence; InputKey key; InputType type; } InputEvent;

// ---- canvas / view / dispatcher ----
typedef struct Canvas Canvas;
typedef enum { ColorWhite = 0x00, ColorBlack = 0x01, ColorXOR = 0x02 } Color;
typedef enum { FontPrimary, FontSecondary, FontKeyboard, FontBigNumbers, FontBatteryPercent, FontTotalNumber } Font;
typedef enum { AlignLeft, AlignRight, AlignTop, AlignBottom, AlignCenter } Align;
void canvas_clear(Canvas* c);
void canvas_set_color(Canvas* c, Color color);
void canvas_set_font(Canvas* c, Font font);
void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* s);
void canvas_draw_str_aligned(Canvas* c, int32_t x, int32_t y, Align h, Align v, const char* s);
uint16_t canvas_string_width(Canvas* c, const char* s);
void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h);
void canvas_draw_frame(Canvas* c, int32_t x, int32_t y, size_t w, size_t h);
// The primitives of the 1-bit controls. The rounded shapes keep u8g2's documented rule (width and height >= 2 * (radius + 1);
// the real library is exact from 2 * radius): the simulator records a violation otherwise, as it does for any pixel outside the screen.
void canvas_draw_rbox(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r);
void canvas_draw_rframe(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r);
void canvas_draw_disc(Canvas* c, int32_t x, int32_t y, size_t r);
void canvas_draw_line(Canvas* c, int32_t x1, int32_t y1, int32_t x2, int32_t y2);
void canvas_draw_dot(Canvas* c, int32_t x, int32_t y);
// Flipper Icon (images/*.png): width, height and an XBM bitmap (LSB first, rows padded to bytes); `name` is the simulator's own
// (the PNG's name), so a scenario can tell which icon a frame drew
typedef struct Icon { uint8_t width; uint8_t height; const uint8_t* xbm; const char* name; } Icon;
void canvas_draw_icon(Canvas* c, int32_t x, int32_t y, const Icon* icon);
uint16_t icon_get_width(const Icon* icon);
uint16_t icon_get_height(const Icon* icon);

// ---- FuriString (the path the file browser returns) ----
typedef struct FuriString FuriString;
FuriString* furi_string_alloc_set_str(const char* text);
#define furi_string_alloc_set(a) furi_string_alloc_set_str(a) // the app passes a C string (the real macro selects by type)
const char* furi_string_get_cstr(const FuriString* s);
void furi_string_free(FuriString* s);
FuriString* furi_string_alloc(void); // the launch path of the loader
size_t furi_string_size(const FuriString* s);

// ---- dialogs: the file browser of Upload CSV ----
typedef struct DialogsApp DialogsApp;
typedef struct {
    const char* extension;
    const char* base_path;
    bool skip_assets;
    bool hide_dot_files;
    const Icon* icon;
    bool hide_ext;
    void* item_loader_callback;
    void* item_loader_context;
    bool select_right;
} DialogsFileBrowserOptions;
void dialog_file_browser_set_basic_options(DialogsFileBrowserOptions* options, const char* extension, const Icon* icon);
bool dialog_file_browser_show(DialogsApp* context, FuriString* result_path, FuriString* path, const DialogsFileBrowserOptions* options);

typedef struct Gui Gui;
typedef struct View View;
typedef enum { ViewModelTypeLockFree, ViewModelTypeLocking } ViewModelType;
typedef void (*ViewDrawCallback)(Canvas* canvas, void* model);
typedef bool (*ViewInputCallback)(InputEvent* event, void* context);
typedef uint32_t (*ViewNavigationCallback)(void* context);
typedef void (*ViewCallback)(void* context);
View* view_alloc(void);
void view_free(View* v);
void view_set_context(View* v, void* ctx);
void view_set_draw_callback(View* v, ViewDrawCallback cb);
void view_set_input_callback(View* v, ViewInputCallback cb);
void view_set_previous_callback(View* v, ViewNavigationCallback cb);
void view_set_enter_callback(View* v, ViewCallback cb); // called after the exit callback of the view before it (view_dispatcher.c, view_dispatcher_set_current_view)
void view_set_exit_callback(View* v, ViewCallback cb); // called when the dispatcher leaves the view (applications/services/gui/view.c)
void view_allocate_model(View* v, ViewModelType type, size_t size);
void* view_get_model(View* v);
void view_commit_model(View* v, bool update);

typedef enum { ViewDispatcherTypeDesktop, ViewDispatcherTypeWindow, ViewDispatcherTypeFullscreen } ViewDispatcherType;
typedef struct ViewDispatcher ViewDispatcher;
typedef bool (*ViewDispatcherNavigationEventCallback)(void* context);
typedef void (*ViewDispatcherTickEventCallback)(void* context);
ViewDispatcher* view_dispatcher_alloc(void);
void view_dispatcher_free(ViewDispatcher* vd);
void view_dispatcher_add_view(ViewDispatcher* vd, uint32_t id, View* view);
void view_dispatcher_remove_view(ViewDispatcher* vd, uint32_t id);
void view_dispatcher_attach_to_gui(ViewDispatcher* vd, Gui* gui, ViewDispatcherType type);
void view_dispatcher_switch_to_view(ViewDispatcher* vd, uint32_t id);
void view_dispatcher_run(ViewDispatcher* vd);
void view_dispatcher_stop(ViewDispatcher* vd);
void view_dispatcher_set_event_callback_context(ViewDispatcher* vd, void* ctx);
void view_dispatcher_set_navigation_event_callback(ViewDispatcher* vd, ViewDispatcherNavigationEventCallback cb);
void view_dispatcher_set_tick_event_callback(ViewDispatcher* vd, ViewDispatcherTickEventCallback cb, uint32_t period);


// ---- notification ----
typedef struct NotificationApp NotificationApp;
typedef struct { const char* name; } NotificationMessage;
typedef const NotificationMessage* NotificationSequence[];
void notification_message(NotificationApp* app, const NotificationSequence* seq);
#define SIM_MSG(n) extern const NotificationMessage message_##n;
SIM_MSG(display_backlight_on) SIM_MSG(display_backlight_off)
SIM_MSG(red_255) SIM_MSG(green_255) SIM_MSG(blue_255) SIM_MSG(red_0) SIM_MSG(green_0) SIM_MSG(blue_0)
SIM_MSG(delay_50) SIM_MSG(delay_100) SIM_MSG(delay_250) SIM_MSG(vibro_on) SIM_MSG(vibro_off)
SIM_MSG(note_e6) SIM_MSG(note_a6) SIM_MSG(note_c7) SIM_MSG(sound_off)
extern const NotificationSequence sequence_display_backlight_on;
extern const NotificationSequence sequence_single_vibro;
extern const NotificationSequence sequence_display_backlight_off;

// ---- storage ----
typedef struct Storage Storage;
typedef struct File File;
typedef enum { FSE_OK = 0, FSE_NOT_EXIST = 1, FSE_INTERNAL = 2, FSE_NOT_READY = 3, FSE_EXIST = 4 } FS_Error;
typedef enum { FSAM_READ = 1, FSAM_WRITE = 2 } FS_AccessMode;
/* The values of applications/services/storage/filesystem_api_defines.h (Momentum API 87.1). */
typedef enum { FSOM_OPEN_EXISTING = 1, FSOM_OPEN_ALWAYS = 2, FSOM_OPEN_APPEND = 4, FSOM_CREATE_NEW = 8, FSOM_CREATE_ALWAYS = 16 } FS_OpenMode;
File* storage_file_alloc(Storage* s);
FS_Error storage_file_get_error(File* f); // the error of the last operation on the file (the CSV reader tells EOF from a fault)
void storage_file_free(File* f);
bool storage_file_open(File* f, const char* path, FS_AccessMode am, FS_OpenMode om);
bool storage_file_close(File* f);
size_t storage_file_read(File* f, void* buf, size_t n);
size_t storage_file_write(File* f, const void* buf, size_t n);
uint64_t storage_file_size(File* f);
bool storage_file_is_open(File* f);
bool storage_file_seek(File* f, uint32_t offset, bool from_start);
uint64_t storage_file_tell(File* f);
bool storage_file_truncate(File* f); /* cuts the file at the current position */
bool storage_file_sync(File* f);
bool storage_simply_mkdir(Storage* s, const char* path);
bool storage_simply_remove(Storage* s, const char* path);
bool storage_common_exists(Storage* s, const char* path);
FS_Error storage_common_rename(Storage* s, const char* old_path, const char* new_path);
FS_Error storage_common_migrate(Storage* s, const char* source, const char* dest);
FS_Error storage_sd_status(Storage* s);
FS_Error storage_common_fs_info(Storage* s, const char* fs_path, uint64_t* total_space, uint64_t* free_space);
/* The folder of the app's unpacked assets, as applications/services/storage/storage.h names it */
#define APP_ASSETS_PATH(path) "/assets" "/" path
/* The size of the .fap (the About accordion); the real FileInfo also has its flags */
typedef struct { uint32_t flags; uint64_t size; } FileInfo;
FS_Error storage_common_stat(Storage* s, const char* path, FileInfo* fileinfo);
/* the listing of a folder (the custom melodies): as storage.h, the File must be closed with storage_dir_close even after a failed open */
bool storage_dir_open(File* file, const char* path);
bool storage_dir_read(File* file, FileInfo* fileinfo, char* name, uint16_t name_length);
bool storage_dir_close(File* file);
bool file_info_is_dir(const FileInfo* fileinfo);
const char* storage_error_get_desc(FS_Error error);

// ---- the GPS on the USART of the header: the serial HAL, the expansion service, the stream buffer ----
typedef struct FuriHalSerialHandle FuriHalSerialHandle;
typedef enum { FuriHalSerialIdUsart, FuriHalSerialIdLpuart, FuriHalSerialIdMax } FuriHalSerialId;
typedef enum {
    FuriHalSerialRxEventData = (1 << 0), FuriHalSerialRxEventIdle = (1 << 1), FuriHalSerialRxEventFrameError = (1 << 2),
    FuriHalSerialRxEventNoiseError = (1 << 3), FuriHalSerialRxEventOverrunError = (1 << 4), FuriHalSerialRxEventParityError = (1 << 5),
} FuriHalSerialRxEvent;
typedef void (*FuriHalSerialAsyncRxCallback)(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context);
FuriHalSerialHandle* furi_hal_serial_control_acquire(FuriHalSerialId serial_id);
void furi_hal_serial_control_release(FuriHalSerialHandle* handle);
void furi_hal_serial_init(FuriHalSerialHandle* handle, uint32_t baud);
void furi_hal_serial_deinit(FuriHalSerialHandle* handle);
void furi_hal_serial_async_rx_start(FuriHalSerialHandle* handle, FuriHalSerialAsyncRxCallback callback, void* context, bool report_errors);
void furi_hal_serial_async_rx_stop(FuriHalSerialHandle* handle);
uint8_t furi_hal_serial_async_rx(FuriHalSerialHandle* handle); // in the callback only (the "interrupt")
#define RECORD_EXPANSION "expansion"
typedef struct Expansion Expansion;
void expansion_disable(Expansion* instance);
void expansion_enable(Expansion* instance);
typedef struct FuriStreamBuffer FuriStreamBuffer;
FuriStreamBuffer* furi_stream_buffer_alloc(size_t size, size_t trigger_level);
void furi_stream_buffer_free(FuriStreamBuffer* stream_buffer);
size_t furi_stream_buffer_send(FuriStreamBuffer* stream_buffer, const void* data, size_t length, uint32_t timeout);
size_t furi_stream_buffer_receive(FuriStreamBuffer* stream_buffer, void* data, size_t length, uint32_t timeout);

// ---- loader, firmware version, API version (the facts of the About accordion) ----
#define RECORD_LOADER "loader"
typedef struct Loader Loader;
bool loader_get_application_launch_path(Loader* instance, FuriString* name);
// Reset Settings starts the app again through the loader's queue: the simulator records the request
typedef enum {
    LoaderDeferredLaunchFlagNone = 0,
    LoaderDeferredLaunchFlagGui = (1 << 1),
} LoaderDeferredLaunchFlag;
void loader_enqueue_launch(Loader* instance, const char* name, const char* args, LoaderDeferredLaunchFlag flags);
extern char sim_enqueued_launch[128]; // the path the app asked the loader to start after it ("" = none)
extern int sim_enqueued_launches;
typedef struct Version Version;
const char* version_get_version(const Version* v);
void furi_hal_info_get_api_version(uint16_t* major, uint16_t* minor);
extern char sim_launch_path[128]; // the path the "loader" gives ("" = launched by name: no path)

// ---- RTC / random ----
typedef struct {
    uint8_t hour, minute, second, day, month;
    uint16_t year;
    uint8_t weekday;
} DateTime;
void furi_hal_rtc_get_datetime(DateTime* datetime);
typedef enum { FuriHalRtcFlagStealthMode = (1 << 6) } FuriHalRtcFlag; // the only flag the app asks for
bool furi_hal_rtc_is_flag_set(FuriHalRtcFlag flag);
uint32_t furi_hal_random_get(void);

// ---- sub-GHz ----
void furi_hal_subghz_load_custom_preset(const uint8_t* preset);
void furi_hal_subghz_idle(void);
void furi_hal_subghz_rx(void);
void furi_hal_subghz_sleep(void);
void furi_hal_subghz_flush_rx(void);
uint32_t furi_hal_subghz_set_frequency_and_path(uint32_t value);
bool furi_hal_subghz_is_frequency_valid(uint32_t value);
float furi_hal_subghz_get_rssi(void);

// ---- GPIO, external SPI bus, cortex timer (the external CC1101; tests/sim/sim_ext_radio.inc) ----
typedef struct { int sim_pin; } GpioPin; // the real GpioPin is a port/pin pair; the app only passes pointers around
typedef enum {
    GpioModeInput, GpioModeOutputPushPull, GpioModeOutputOpenDrain, GpioModeAltFunctionPushPull, GpioModeAltFunctionOpenDrain,
    GpioModeAnalog, GpioModeInterruptRise, GpioModeInterruptFall, GpioModeInterruptRiseFall, GpioModeEventRise, GpioModeEventFall,
    GpioModeEventRiseFall,
} GpioMode;
typedef enum { GpioPullNo, GpioPullUp, GpioPullDown } GpioPull;
typedef enum { GpioSpeedLow, GpioSpeedMedium, GpioSpeedHigh, GpioSpeedVeryHigh } GpioSpeed;
typedef void (*GpioExtiCallback)(void* context);
extern const GpioPin gpio_ext_pa4, gpio_ext_pa6, gpio_ext_pa7, gpio_ext_pb2, gpio_ext_pb3, gpio_ext_pc3;
void furi_hal_gpio_init(const GpioPin* gpio, const GpioMode mode, const GpioPull pull, const GpioSpeed speed);
void furi_hal_gpio_init_simple(const GpioPin* gpio, const GpioMode mode);
void furi_hal_gpio_write(const GpioPin* gpio, const bool state); /* static inline in the real header */
bool furi_hal_gpio_read(const GpioPin* gpio); /* static inline in the real header */
void furi_hal_gpio_add_int_callback(const GpioPin* gpio, GpioExtiCallback cb, void* context);
void furi_hal_gpio_remove_int_callback(const GpioPin* gpio);
typedef struct { const GpioPin* miso; const GpioPin* mosi; const GpioPin* sck; const GpioPin* cs; } FuriHalSpiBusHandle;
extern const FuriHalSpiBusHandle furi_hal_spi_bus_handle_external;
extern const FuriHalSpiBusHandle furi_hal_spi_bus_handle_external_extra;
extern const FuriHalSpiBusHandle furi_hal_spi_bus_handle_subghz; /* the internal CC1101 (the firmware initializes it at boot) */
void furi_hal_spi_bus_handle_init(const FuriHalSpiBusHandle* handle);
void furi_hal_spi_bus_handle_deinit(const FuriHalSpiBusHandle* handle);
void furi_hal_spi_acquire(const FuriHalSpiBusHandle* handle);
void furi_hal_spi_release(const FuriHalSpiBusHandle* handle);
bool furi_hal_spi_bus_trx(const FuriHalSpiBusHandle* handle, const uint8_t* tx_buffer, uint8_t* rx_buffer, size_t size, uint32_t timeout);
typedef struct { uint32_t start; uint32_t value; } FuriHalCortexTimer;
FuriHalCortexTimer furi_hal_cortex_timer_get(uint32_t timeout_us);
bool furi_hal_cortex_timer_is_expired(FuriHalCortexTimer cortex_timer);


// ---- NFC: the Flipper as an ISO 14443-4A tag (tests/sim/sim_nfc.inc) ----
void furi_hal_random_fill_buf(uint8_t* buf, uint32_t len);
typedef enum { FuriHalNfcErrorNone, FuriHalNfcErrorBusy } FuriHalNfcError;
FuriHalNfcError furi_hal_nfc_is_hal_ready(void);
typedef struct BitBuffer BitBuffer;
BitBuffer* bit_buffer_alloc(size_t capacity_bytes);
void bit_buffer_free(BitBuffer* buf);
void bit_buffer_copy_bytes(BitBuffer* buf, const uint8_t* data, size_t size_bytes);
const uint8_t* bit_buffer_get_data(const BitBuffer* buf);
size_t bit_buffer_get_size_bytes(const BitBuffer* buf);
typedef struct Nfc Nfc;
typedef struct NfcListener NfcListener;
typedef enum { NfcCommandContinue, NfcCommandReset, NfcCommandStop, NfcCommandSleep } NfcCommand;
typedef enum { NfcProtocolIso14443_3a, NfcProtocolIso14443_3b, NfcProtocolIso14443_4a } NfcProtocol;
typedef struct { NfcProtocol protocol; void* instance; void* event_data; } NfcGenericEvent;
typedef NfcCommand (*NfcGenericCallback)(NfcGenericEvent event, void* context);
Nfc* nfc_alloc(void);
void nfc_free(Nfc* instance);
NfcListener* nfc_listener_alloc(Nfc* nfc, NfcProtocol protocol, const void* data);
void nfc_listener_free(NfcListener* instance);
void nfc_listener_start(NfcListener* instance, NfcGenericCallback callback, void* context);
void nfc_listener_stop(NfcListener* instance);
typedef struct { uint8_t uid[10]; uint8_t uid_len; uint8_t atqa[2]; uint8_t sak; } Iso14443_3aData;
typedef struct { uint8_t tl, t0, ta_1, tb_1, tc_1; } Iso14443_4aAtsData;
typedef struct { Iso14443_3aData* iso14443_3a_data; Iso14443_4aAtsData ats_data; } Iso14443_4aData;
typedef enum { Iso14443_4aErrorNone, Iso14443_4aErrorProtocol } Iso14443_4aError;
typedef struct Iso14443_4aListener Iso14443_4aListener;
typedef enum { Iso14443_4aListenerEventTypeHalted, Iso14443_4aListenerEventTypeFieldOff, Iso14443_4aListenerEventTypeReceivedData } Iso14443_4aListenerEventType;
typedef struct { BitBuffer* buffer; } Iso14443_4aListenerEventData;
typedef struct { Iso14443_4aListenerEventType type; Iso14443_4aListenerEventData* data; } Iso14443_4aListenerEvent;
Iso14443_4aData* iso14443_4a_alloc(void);
void iso14443_4a_free(Iso14443_4aData* data);
bool iso14443_4a_set_uid(Iso14443_4aData* data, const uint8_t* uid, size_t uid_len);
Iso14443_3aData* iso14443_4a_get_base_data(const Iso14443_4aData* data);
void iso14443_3a_set_atqa(Iso14443_3aData* data, const uint8_t atqa[2]);
void iso14443_3a_set_sak(Iso14443_3aData* data, uint8_t sak);
Iso14443_4aError iso14443_4a_listener_send_block(Iso14443_4aListener* instance, const BitBuffer* tx_buffer);
