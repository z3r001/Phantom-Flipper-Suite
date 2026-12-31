// Host simulation of the Furi / Flipper API subset used by tetra_sniffer.c.
// Everything here is a test double: it checks the API contracts the real firmware enforces
// (acquire before SPI, idle before set_frequency, valid frequency ranges, the owner of the speaker,
// the timer service, mutex re-entry, balanced records, screen bounds) and aborts loudly on a violation.
#define _GNU_SOURCE
#include <dirent.h>
#include "hdr/sim_api.h"
#include "sim.h"

#undef snprintf
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <math.h>
#include <ctype.h>

#include "u8g2.h"

// ============================================================================
// helpers
// ============================================================================
#define SIM_FAIL(...) do { fprintf(stderr, "SIM VIOLATION: "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); fflush(stderr); abort(); } while(0)
void sim_furi_check_failed(const char* expression, const char* file, int line) { SIM_FAIL("furi_check(%s) failed at %s:%d (the device crashes)", expression, file, line); }

static uint64_t mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}
static double mono_ms_f(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

uint32_t sim_tick_base = 0xFFFFF800U; // wraps the 32-bit tick counter ~2 s after start
static uint64_t t0_ms;
__attribute__((constructor)) static void sim_init_time(void) { t0_ms = mono_ms(); }

uint32_t furi_get_tick(void) { return __atomic_load_n(&sim_tick_base, __ATOMIC_RELAXED) + (uint32_t)(mono_ms() - t0_ms); }
uint32_t sim_now_ms(void) { return (uint32_t)(mono_ms() - t0_ms); }
// Makes the 32-bit tick counter wrap `ms` milliseconds from now (call it while the app is not running).
void sim_tick_wrap_in(uint32_t ms) { __atomic_store_n(&sim_tick_base, (uint32_t)(0U - ms) - sim_now_ms(), __ATOMIC_SEQ_CST); } // the timer service reads the tick between scenarios
// Moves the tick counter forward by `ms` at once (the app sees the time pass, the test does not wait for it).
void sim_tick_jump(uint32_t ms) { __atomic_add_fetch(&sim_tick_base, ms, __ATOMIC_SEQ_CST); }

static void sim_sleep_us(uint32_t us) {
    struct timespec ts = {.tv_sec = us / 1000000U, .tv_nsec = (long)(us % 1000000U) * 1000L};
    while(nanosleep(&ts, &ts) == -1 && errno == EINTR) {}
}
// vTaskDelay(ticks) wakes ON the edge of a tick (1 ms on the Flipper): the first one that passes counts whole, so a loop of single ticks
// keeps the pace of the clock and does not add up what the host needs to wake a thread.
static __thread uint32_t slept = 0; // how often this thread has given the processor away
static void sim_sleep_ticks(uint32_t ticks) {
    slept++;
    const uint64_t edge = mono_ms() + ticks;
    const struct timespec ts = {.tv_sec = (time_t)(edge / 1000ULL), .tv_nsec = (long)(edge % 1000ULL) * 1000000L};
    while(clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {}
}
// The firmware's furi_delay_ms() adds one tick (furi/core/kernel.c: `milliseconds += 1`, then vTaskDelay), so n ms last
// between n and n + 1 ticks, and n + 1 ticks in a loop: furi_delay_ms(1) samples every 2 ms here as on the device.
void furi_delay_ms(uint32_t ms) {
    if(ms == 0) {
        sched_yield();
        return;
    }
    sim_sleep_ticks(ms + 1U);
}
// furi_delay_tick(): 0 = a yield.
void furi_delay_tick(uint32_t ticks) {
    if(ticks == 0) {
        sched_yield();
        return;
    }
    sim_sleep_ticks(ticks);
}
void furi_thread_yield(void) { sched_yield(); }

// ============================================================================
// printf / log
// ============================================================================
int sim_snprintf(char* buf, size_t cap, const char* fmt, ...) {
    char f2[256];
    size_t j = 0;
    for(size_t i = 0; fmt[i] && j + 2 < sizeof f2; i++) {
        f2[j++] = fmt[i];
        if(fmt[i] == '%') {
            // copy flags/width/precision, drop the target-only `l` length modifier
            while(fmt[i + 1] && strchr("-+ #0123456789.", fmt[i + 1])) { f2[j++] = fmt[++i]; }
            if(fmt[i + 1] == 'l') i++;
            if(fmt[i + 1] == 'l') SIM_FAIL("%%ll in format %s", fmt);
        }
    }
    f2[j] = 0;
    va_list ap; va_start(ap, fmt);
    int n = vsnprintf(buf, cap, f2, ap);
    va_end(ap);
    if(n < 0 || (size_t)n >= cap) SIM_FAIL("snprintf truncated/failed: fmt=%s cap=%zu n=%d", fmt, cap, n);
    return n;
}

static pthread_mutex_t log_lock = PTHREAD_MUTEX_INITIALIZER;
int sim_verbose = 0;
char sim_log_text[65536];
size_t sim_log_len = 0;
int sim_log_errors = 0;
char sim_log_last_error[120]; /* its text, for the message of a failed check */
const char* sim_log_stall_needle = NULL;
unsigned sim_log_stall_ms = 0U;
void sim_log(int level, const char* tag, const char* fmt, ...) {
    char f2[256]; size_t j = 0;
    for(size_t i = 0; fmt[i] && j + 2 < sizeof f2; i++) {
        f2[j++] = fmt[i];
        if(fmt[i] == '%') {
            while(fmt[i + 1] && strchr("-+ #0123456789.", fmt[i + 1])) { f2[j++] = fmt[++i]; }
            if(fmt[i + 1] == 'l') i++;
        }
    }
    f2[j] = 0;
    char line[300];
    va_list ap; va_start(ap, fmt); vsnprintf(line, sizeof line, f2, ap); va_end(ap);
    pthread_mutex_lock(&log_lock);
    if(level == 0) { sim_log_errors++; snprintf(sim_log_last_error, sizeof sim_log_last_error, "%s", line); }
    size_t l = strlen(line);
    if(sim_log_len + l + 8 < sizeof sim_log_text) {
        memcpy(sim_log_text + sim_log_len, line, l);
        sim_log_len += l;
        sim_log_text[sim_log_len++] = '\n';
        sim_log_text[sim_log_len] = 0;
    }
    if(sim_verbose) fprintf(stderr, "[%7u] %c %s: %s\n", sim_now_ms(), "EWI"[level], tag, line);
    pthread_mutex_unlock(&log_lock);
    if(sim_log_stall_needle != NULL && sim_log_stall_ms > 0U && strstr(line, sim_log_stall_needle) != NULL) usleep(sim_log_stall_ms * 1000U);
}
// Locked access for the scenario thread: the app threads log concurrently.
// The stage codes are short (B.., R.., S..): a whole line of the log is compared, never a part of another line.
bool sim_log_has_line(const char* line) {
    char needle[96];
    snprintf(needle, sizeof needle, "\n%s\n", line);
    pthread_mutex_lock(&log_lock);
    const bool found = (strncmp(sim_log_text, needle + 1, strlen(needle) - 1U) == 0) || strstr(sim_log_text, needle) != NULL;
    pthread_mutex_unlock(&log_lock);
    return found;
}
bool sim_log_contains(const char* needle) {
    pthread_mutex_lock(&log_lock);
    const bool found = strstr(sim_log_text, needle) != NULL;
    pthread_mutex_unlock(&log_lock);
    return found;
}
// How often `needle` is in the log (under the log's lock: the app's threads write it meanwhile)
int sim_log_count(const char* needle) {
    pthread_mutex_lock(&log_lock);
    int count = 0;
    for(const char* p = sim_log_text; (p = strstr(p, needle)) != NULL; p++) count++;
    pthread_mutex_unlock(&log_lock);
    return count;
}
void sim_log_clear(void) {
    pthread_mutex_lock(&log_lock);
    sim_log_text[0] = 0; sim_log_len = 0; sim_log_errors = 0;
    pthread_mutex_unlock(&log_lock);
}

// ============================================================================
// The heap of the app. A block costs what the firmware's heap (FreeRTOS heap_4 in furi/core/memmgr_heap.c) takes for it: the
// size rounded up to 8 bytes plus its 8-byte header. The app's own malloc() / free() are counted exactly (sim_prelude.h); the objects
// the firmware allocates for the app are charged at the sizes the ARM build of Momentum (API 87.1) gives them, measured with
// arm-none-eabi-gcc on its headers: FuriThread 216 B + the stack + a copy of the name + two FuriStrings (12 B each) + the copy of the
// app id (24 B); FuriMutex 88 B (StaticSemaphore_t 80 + its event-loop link); View 52 B, a Locking model 4 B + the model + its
// mutex; a FuriStreamBuffer 44 B + the buffer + 1; File 16 B; FuriString 12 B (+ its text from 8 characters on); the dispatcher
// (its 84 B, the dictionary of the views, the event loop, the input and event queues, the view port) 1024 B, an estimate.
// ============================================================================
static _Atomic long sim_heap_live_bytes = 0, sim_heap_peak_bytes = 0, sim_heap_block_count = 0;
static long heap_cost(size_t size) { return (long)(((size + 7U) & ~(size_t)7U) + 8U); }
static void heap_charge(long bytes) {
    const long now = __atomic_add_fetch(&sim_heap_live_bytes, bytes, __ATOMIC_SEQ_CST);
    long peak = __atomic_load_n(&sim_heap_peak_bytes, __ATOMIC_SEQ_CST);
    while(now > peak && !__atomic_compare_exchange_n(&sim_heap_peak_bytes, &peak, now, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {}
}
long sim_heap_live(void) { return __atomic_load_n(&sim_heap_live_bytes, __ATOMIC_SEQ_CST); }
long sim_heap_peak(void) { return __atomic_load_n(&sim_heap_peak_bytes, __ATOMIC_SEQ_CST); }
long sim_heap_blocks(void) { return __atomic_load_n(&sim_heap_block_count, __ATOMIC_SEQ_CST); }
void sim_heap_reset_peak(void) { __atomic_store_n(&sim_heap_peak_bytes, sim_heap_live(), __ATOMIC_SEQ_CST); }
// A new scenario counts from zero (the exit of the one before has already been checked: app_finish).
void sim_heap_reset(void) {
    __atomic_store_n(&sim_heap_live_bytes, 0L, __ATOMIC_SEQ_CST); __atomic_store_n(&sim_heap_peak_bytes, 0L, __ATOMIC_SEQ_CST);
    __atomic_store_n(&sim_heap_block_count, 0L, __ATOMIC_SEQ_CST);
}
#define SIM_BLOCK_MAGIC 0x48454150U // "HEAP"
typedef struct { size_t size; uint32_t magic; uint32_t pad; } SimBlock; // 16 bytes: the block after it keeps malloc's alignment
void* sim_app_malloc(size_t size) {
    if(size == 0U) SIM_FAIL("malloc(0) by the app");
    SimBlock* block = malloc(sizeof(SimBlock) + size);
    if(!block) SIM_FAIL("the host is out of memory");
    block->size = size; block->magic = SIM_BLOCK_MAGIC; block->pad = 0U;
    heap_charge(heap_cost(size));
    __atomic_add_fetch(&sim_heap_block_count, 1L, __ATOMIC_SEQ_CST);
    return block + 1;
}
void sim_app_free(void* pointer) {
    if(!pointer) return; // as the firmware's free()
    SimBlock* block = (SimBlock*)pointer - 1;
    if(block->magic != SIM_BLOCK_MAGIC) SIM_FAIL("the app freed a block it did not allocate (or freed it twice)");
    block->magic = 0U;
    heap_charge(-heap_cost(block->size));
    __atomic_sub_fetch(&sim_heap_block_count, 1L, __ATOMIC_SEQ_CST);
    free(block);
}
#define FW_MUTEX_COST  heap_cost(88U)
#define FW_STRING_COST heap_cost(12U)
static long fw_thread_cost(const char* name, uint32_t stack) {
    return heap_cost(216U) + heap_cost(stack) + heap_cost(strlen(name) + 1U) + 2L * FW_STRING_COST + heap_cost(24U);
}
static _Atomic int sim_views_alive = 0;
int sim_views_live(void) { return __atomic_load_n(&sim_views_alive, __ATOMIC_SEQ_CST); }

// ============================================================================
// mutex / thread
// ============================================================================
struct FuriMutex { pthread_mutex_t m; };
FuriMutex* furi_mutex_alloc(FuriMutexType type) {
    if(type != FuriMutexTypeNormal) SIM_FAIL("only normal mutexes are used");
    FuriMutex* m = calloc(1, sizeof *m);
    pthread_mutexattr_t a; pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_ERRORCHECK); // re-entry / foreign release = error
    pthread_mutex_init(&m->m, &a);
    pthread_mutexattr_destroy(&a);
    heap_charge(FW_MUTEX_COST);
    return m;
}
void furi_mutex_free(FuriMutex* m) {
    if(!m) SIM_FAIL("free(NULL mutex)");
    if(pthread_mutex_trylock(&m->m) != 0) SIM_FAIL("mutex freed while locked");
    pthread_mutex_unlock(&m->m);
    pthread_mutex_destroy(&m->m);
    free(m);
    heap_charge(-FW_MUTEX_COST);
}
_Atomic unsigned long sim_mutex_acquires = 0; // every acquisition, so a scenario can tell a worker that spins from one that idles
FuriStatus furi_mutex_acquire(FuriMutex* m, uint32_t timeout) {
    if(timeout == 0U) { // the sound timer's try-lock (platform/vp_sound.c): never waits
        __atomic_add_fetch(&sim_mutex_acquires, 1UL, __ATOMIC_RELAXED);
        const int t = pthread_mutex_trylock(&m->m);
        if(t == EBUSY) return FuriStatusErrorTimeout;
        if(t == EDEADLK) SIM_FAIL("mutex tried twice by the same thread (self deadlock)");
        if(t != 0) SIM_FAIL("mutex trylock error %d", t);
        return FuriStatusOk;
    }
    if(timeout != FuriWaitForever) SIM_FAIL("only FuriWaitForever and 0 are used");
    __atomic_add_fetch(&sim_mutex_acquires, 1UL, __ATOMIC_RELAXED);
    int r = pthread_mutex_lock(&m->m);
    if(r == EDEADLK) SIM_FAIL("mutex acquired twice by the same thread (self deadlock)");
    if(r != 0) SIM_FAIL("mutex lock error %d", r);
    return FuriStatusOk;
}
FuriStatus furi_mutex_release(FuriMutex* m) {
    int r = pthread_mutex_unlock(&m->m);
    if(r != 0) SIM_FAIL("mutex release error %d (not owner?)", r);
    return FuriStatusOk;
}

struct FuriThread { pthread_t th; FuriThreadCallback cb; void* ctx; bool started, joined; char name[32]; int32_t ret;
                    pthread_mutex_t fm; pthread_cond_t fc; uint32_t flags; _Atomic int state; long heap; };
static __thread FuriThread* sim_current_thread = NULL;
static void* thread_tramp(void* p) {
    FuriThread* t = p;
    sim_current_thread = t;
    pthread_setname_np(pthread_self(), t->name);
    __atomic_store_n(&t->state, (int)FuriThreadStateRunning, __ATOMIC_SEQ_CST);
    t->ret = t->cb(t->ctx);
    __atomic_store_n(&t->state, (int)FuriThreadStateStopping, __ATOMIC_SEQ_CST);
    sched_yield(); /* on the device the system thread marks it stopped a moment later */
    __atomic_store_n(&t->state, (int)FuriThreadStateStopped, __ATOMIC_SEQ_CST);
    return NULL;
}
FuriThread* furi_thread_alloc_ex(const char* name, uint32_t stack, FuriThreadCallback cb, void* ctx) {
    if(stack < 1024) SIM_FAIL("stack too small");
    FuriThread* t = calloc(1, sizeof *t);
    strncpy(t->name, name, 15); t->cb = cb; t->ctx = ctx;
    pthread_mutex_init(&t->fm, NULL); pthread_cond_init(&t->fc, NULL);
    t->heap = fw_thread_cost(name, stack); // the firmware allocates the stack here (furi_thread_set_stack_size)
    heap_charge(t->heap);
    return t;
}
void furi_thread_start(FuriThread* t) {
    if(t->started) SIM_FAIL("thread started twice");
    t->started = true;
    __atomic_store_n(&t->state, (int)FuriThreadStateStarting, __ATOMIC_SEQ_CST);
    if(pthread_create(&t->th, NULL, thread_tramp, t) != 0) SIM_FAIL("pthread_create");
}
FuriStatus furi_thread_join(FuriThread* t) {
    if(!t->started) SIM_FAIL("join of a thread that was never started");
    if(t->joined) SIM_FAIL("thread joined twice");
    pthread_join(t->th, NULL); t->joined = true;
    if(t->ret != 0) SIM_FAIL("thread %s returned %d", t->name, t->ret);
    return FuriStatusOk;
}
void furi_thread_free(FuriThread* t) {
    if(t->started && !t->joined) SIM_FAIL("thread freed while running");
    pthread_mutex_destroy(&t->fm); pthread_cond_destroy(&t->fc);
    heap_charge(-t->heap);
    free(t);
}
FuriThreadId furi_thread_get_id(FuriThread* t) { return t; }
void furi_thread_set_priority(FuriThread* t, FuriThreadPriority priority) {
    if(t == NULL || t->started) SIM_FAIL("furi_thread_set_priority on a NULL or running thread (the app sets it before the start)");
    if(priority < FuriThreadPriorityIdle || priority > FuriThreadPriorityHighest) SIM_FAIL("thread priority %d out of range", (int)priority);
}
FuriThreadState furi_thread_get_state(FuriThread* t) {
    if(t == NULL) SIM_FAIL("furi_thread_get_state(NULL)");
    return (FuriThreadState)__atomic_load_n(&t->state, __ATOMIC_SEQ_CST);
}
// The app's main thread is a plain pthread in the simulation (not a FuriThread): it gets one stable stand-in id, like the real
// main thread has its own task handle. Only the identity matters (the stack-space stub).
static FuriThread sim_foreign_thread;
FuriThreadId furi_thread_get_current_id(void) { return sim_current_thread ? (FuriThreadId)sim_current_thread : (FuriThreadId)&sim_foreign_thread; }
// The real function reads the task's stack high-water mark: NULL is a bug of the caller.
uint32_t furi_thread_get_stack_space(FuriThreadId id) {
    if(id == NULL) SIM_FAIL("furi_thread_get_stack_space(NULL)");
    return 1536U;
}
// ---- the timer service (furi/core/timer.c on FreeRTOS timers). One thread runs every due callback with service_mx held;
// start / stop / free / flush take service_mx too, so none of them returns while a callback of the service runs (on the device
// stop only queues a command: flush is what waits, and the app calls it). A callback that blocks shows as a stalled service. ----
#define SIM_TIMER_MAX 8
struct FuriTimer { FuriTimerCallback cb; void* ctx; FuriTimerType type; bool running; uint32_t period, next; bool used; };
static FuriTimer sim_timers[SIM_TIMER_MAX];
static pthread_mutex_t service_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t service_once = PTHREAD_ONCE_INIT;
static FuriThread sim_timer_service; // the identity of the Timer Service task (the speaker HAL checks its owner by thread)
_Atomic int sim_timer_callbacks = 0;
static void* timer_service_loop(void* unused) {
    (void)unused;
    sim_current_thread = &sim_timer_service;
    pthread_setname_np(pthread_self(), "TimerSvc");
    for(;;) {
        usleep(500);
        pthread_mutex_lock(&service_mx);
        const uint32_t now = furi_get_tick();
        for(int i = 0; i < SIM_TIMER_MAX; i++) {
            FuriTimer* t = &sim_timers[i];
            if(!t->used || !t->running || (int32_t)(now - t->next) < 0) continue;
            if(t->type == FuriTimerTypePeriodic) t->next += t->period; else t->running = false;
            if((int32_t)(now - t->next) > 0 && t->type == FuriTimerTypePeriodic) t->next = now + t->period; // a late service skips
            __atomic_add_fetch(&sim_timer_callbacks, 1, __ATOMIC_RELAXED);
            t->cb(t->ctx);
        }
        pthread_mutex_unlock(&service_mx);
    }
    return NULL;
}
static void timer_service_start(void) {
    strncpy(sim_timer_service.name, "TimerSvc", sizeof sim_timer_service.name - 1U);
    pthread_t th;
    if(pthread_create(&th, NULL, timer_service_loop, NULL) != 0) SIM_FAIL("pthread_create (timer service)");
    pthread_detach(th);
}
FuriTimer* furi_timer_alloc(FuriTimerCallback func, FuriTimerType type, void* context) {
    if(func == NULL) SIM_FAIL("furi_timer_alloc without a callback");
    pthread_once(&service_once, timer_service_start);
    pthread_mutex_lock(&service_mx);
    FuriTimer* t = NULL;
    for(int i = 0; i < SIM_TIMER_MAX && t == NULL; i++) if(!sim_timers[i].used) t = &sim_timers[i];
    if(t == NULL) SIM_FAIL("more than %d timers", SIM_TIMER_MAX);
    *t = (FuriTimer){.cb = func, .ctx = context, .type = type, .used = true};
    pthread_mutex_unlock(&service_mx);
    heap_charge(heap_cost(44U) + heap_cost(16U)); // the FreeRTOS timer and the Furi wrapper (furi/core/timer.c)
    return t;
}
void furi_timer_free(FuriTimer* t) {
    if(t == NULL || !t->used) SIM_FAIL("furi_timer_free of a timer that is not allocated");
    pthread_mutex_lock(&service_mx);
    if(t->running) SIM_FAIL("timer freed while it runs (furi_timer_free stops it, but the app must not leave it running)");
    t->used = false;
    pthread_mutex_unlock(&service_mx);
    heap_charge(-(heap_cost(44U) + heap_cost(16U)));
}
FuriStatus furi_timer_start(FuriTimer* t, uint32_t ticks) {
    if(t == NULL || !t->used) SIM_FAIL("furi_timer_start of a timer that is not allocated");
    if(ticks == 0U || ticks >= 0x80000000U) SIM_FAIL("furi_timer_start with %u ticks", ticks);
    if(sim_current_thread == &sim_timer_service) SIM_FAIL("furi_timer_start from a timer callback (the app never does it)");
    pthread_mutex_lock(&service_mx);
    t->period = ticks; t->next = furi_get_tick() + ticks; t->running = true;
    pthread_mutex_unlock(&service_mx);
    return FuriStatusOk;
}
FuriStatus furi_timer_stop(FuriTimer* t) {
    if(t == NULL || !t->used) SIM_FAIL("furi_timer_stop of a timer that is not allocated");
    if(sim_current_thread == &sim_timer_service) SIM_FAIL("furi_timer_stop from a timer callback (portMAX_DELAY on its own queue)");
    pthread_mutex_lock(&service_mx);
    t->running = false;
    pthread_mutex_unlock(&service_mx);
    return FuriStatusOk;
}
uint32_t furi_timer_is_running(FuriTimer* t) {
    pthread_mutex_lock(&service_mx);
    const uint32_t r = t->running ? 1U : 0U;
    pthread_mutex_unlock(&service_mx);
    return r;
}
void furi_timer_flush(void) {
    if(sim_current_thread == &sim_timer_service) SIM_FAIL("furi_timer_flush from a timer callback (it would wait for itself)");
    pthread_mutex_lock(&service_mx);
    pthread_mutex_unlock(&service_mx);
}

size_t memmgr_get_free_heap(void) { return 100000U; }
size_t memmgr_get_minimum_free_heap(void) { return 90000U; }
volatile size_t sim_heap_max_block = 80000U; // the largest free block the firmware reports (a scenario lowers it: s_heap_low)
size_t memmgr_heap_get_max_free_block(void) { return sim_heap_max_block; }
size_t memmgr_get_total_heap(void) { return 180000U; }
uint32_t furi_thread_flags_set(FuriThreadId id, uint32_t flags) {
    FuriThread* t = id;
    if(!t) SIM_FAIL("thread flags set on a NULL thread");
    if(flags & FuriFlagError) SIM_FAIL("thread flag word with the error bit");
    pthread_mutex_lock(&t->fm); t->flags |= flags; uint32_t now = t->flags; pthread_cond_broadcast(&t->fc); pthread_mutex_unlock(&t->fm);
    return now;
}
uint32_t furi_thread_flags_wait(uint32_t flags, uint32_t options, uint32_t timeout) {
    FuriThread* t = sim_current_thread;
    if(!t) SIM_FAIL("thread flags wait outside a Furi thread");
    if(flags & FuriFlagError) SIM_FAIL("thread flag word with the error bit");
    struct timespec dl; clock_gettime(CLOCK_REALTIME, &dl);
    if(timeout != 0xFFFFFFFFU) { dl.tv_sec += timeout / 1000U; dl.tv_nsec += (long)(timeout % 1000U) * 1000000L; if(dl.tv_nsec >= 1000000000L) { dl.tv_sec++; dl.tv_nsec -= 1000000000L; } }
    pthread_mutex_lock(&t->fm);
    for(;;) {
        const bool ok = (options & FuriFlagWaitAll) ? ((t->flags & flags) == flags) : ((t->flags & flags) != 0U);
        if(ok) { uint32_t r = t->flags; if(!(options & FuriFlagNoClear)) t->flags &= ~flags; pthread_mutex_unlock(&t->fm); return r; }
        if(timeout == 0xFFFFFFFFU) pthread_cond_wait(&t->fc, &t->fm);
        else if(pthread_cond_timedwait(&t->fc, &t->fm, &dl) != 0) { pthread_mutex_unlock(&t->fm); return FuriFlagErrorTimeout; }
    }
}

// ---- speaker HAL: same ownership rules as targets/f7/furi_hal/furi_hal_speaker.c ----
SimSpeakerEvent sim_speaker_log[SIM_SPEAKER_MAX];
int sim_speaker_events = 0;
volatile bool sim_speaker_held = false, sim_speaker_running = false, sim_speaker_unavailable = false;
static pthread_mutex_t spk_mx = PTHREAD_MUTEX_INITIALIZER;
static FuriThread* spk_owner = NULL;
static void spk_log(int op, float f, float v) {
    pthread_mutex_lock(&spk_mx);
    if(sim_speaker_events < SIM_SPEAKER_MAX) { sim_speaker_log[sim_speaker_events].t_ms = sim_now_ms(); sim_speaker_log[sim_speaker_events].op = op; sim_speaker_log[sim_speaker_events].freq = f; sim_speaker_log[sim_speaker_events].vol = v; sim_speaker_events++; }
    pthread_mutex_unlock(&spk_mx);
}
void sim_speaker_reset(void) { pthread_mutex_lock(&spk_mx); sim_speaker_events = 0; sim_speaker_unavailable = false; pthread_mutex_unlock(&spk_mx); }
bool furi_hal_speaker_acquire(uint32_t timeout) {
    (void)timeout;
    if(sim_speaker_unavailable) return false;
    if(sim_speaker_held) SIM_FAIL("speaker acquired while it is already owned (the real HAL would block, the app must not nest)");
    sim_speaker_held = true; spk_owner = sim_current_thread; sim_speaker_running = false; spk_log(3, 0, 0);
    return true;
}
bool furi_hal_speaker_is_mine(void) { return sim_speaker_held && spk_owner == sim_current_thread; }
void furi_hal_speaker_stop(void) { if(!furi_hal_speaker_is_mine()) SIM_FAIL("speaker_stop without owning the speaker (furi_check in the HAL)"); sim_speaker_running = false; spk_log(2, 0, 0); }
void furi_hal_speaker_release(void) {
    if(!furi_hal_speaker_is_mine()) SIM_FAIL("speaker_release without owning the speaker (furi_check in the HAL)");
    sim_speaker_running = false; sim_speaker_held = false; spk_owner = NULL; spk_log(4, 0, 0);
}
void furi_hal_speaker_start(float frequency, float volume) {
    if(!furi_hal_speaker_is_mine()) SIM_FAIL("speaker_start without owning the speaker (furi_check in the HAL)");
    if(volume <= 0.0f) { sim_speaker_running = false; spk_log(2, 0, 0); SIM_FAIL("speaker_start with a volume of 0: the app must stop() instead"); }
    if(volume > 1.0f) SIM_FAIL("speaker volume %.3f above 1", volume);
    if(frequency < 100.0f || frequency > 12000.0f) SIM_FAIL("speaker frequency %.1f Hz outside 100..12000", frequency);
    sim_speaker_running = true; spk_log(0, frequency, volume);
}
void furi_hal_speaker_set_volume(float volume) {
    if(!furi_hal_speaker_is_mine()) SIM_FAIL("speaker_set_volume without owning the speaker (furi_check in the HAL)");
    if(volume <= 0.0f) SIM_FAIL("speaker_set_volume with a volume of 0 (the HAL stops the timer; the app must call stop())");
    if(volume > 1.0f) SIM_FAIL("speaker volume %.3f above 1", volume);
    if(!sim_speaker_running) SIM_FAIL("speaker_set_volume while the timer is off: the real HAL changes the pulse width only, nothing would sound");
    spk_log(1, 0, volume);
}

// ============================================================================
// records
// ============================================================================
static int rec_open[7];
static int rec_idx(const char* n) {
    if(!strcmp(n, "notification")) return 0;
    if(!strcmp(n, "storage")) return 1;
    if(!strcmp(n, "gui")) return 2;
    if(!strcmp(n, "power")) return 3;
    if(!strcmp(n, "dialogs")) return 4; // the file browser of Upload CSV
    if(!strcmp(n, "loader")) return 5; // the launch path of the .fap (the About accordion)
    if(!strcmp(n, "expansion")) return 6; // the expansion service (the GPS disables it while it holds the USART)
    SIM_FAIL("unknown record %s", n);
    return -1;
}
static NotificationApp* g_notify = (NotificationApp*)0x1000;
static Storage* g_storage = (Storage*)0x2000;
static Power* g_power = (Power*)0x4000;
static Gui* g_gui = (Gui*)0x3000;
static DialogsApp* g_dialogs = (DialogsApp*)0x5000;
static Loader* g_loader = (Loader*)0x6000;
static Expansion* g_expansion = (Expansion*)0x7000;
void* furi_record_open(const char* name) {
    int i = rec_idx(name);
    __atomic_add_fetch(&rec_open[i], 1, __ATOMIC_SEQ_CST);
    switch(i) {
    case 0: return g_notify;
    case 1: return g_storage;
    case 2: return g_gui;
    case 3: return g_power;
    case 5: return g_loader;
    case 6: return g_expansion;
    default: return g_dialogs;
    }
}
void furi_record_close(const char* name) {
    int i = rec_idx(name);
    if(__atomic_sub_fetch(&rec_open[i], 1, __ATOMIC_SEQ_CST) < 0) SIM_FAIL("record %s closed more often than opened", name);
}
int sim_records_open(void) { return rec_open[0] + rec_open[1] + rec_open[2] + rec_open[3] + rec_open[4] + rec_open[5] + rec_open[6]; }

// ---- the expansion service and the USART of the header (the GPS), as the firmware's rules ----
int sim_expansion_disabled = 0; // expansion_disable() calls not yet matched by expansion_enable()
void expansion_disable(Expansion* instance) {
    if(instance != g_expansion || rec_open[6] <= 0) SIM_FAIL("expansion_disable without the open record of the expansion service");
    __atomic_add_fetch(&sim_expansion_disabled, 1, __ATOMIC_SEQ_CST);
}
void expansion_enable(Expansion* instance) {
    if(instance != g_expansion || rec_open[6] <= 0) SIM_FAIL("expansion_enable without the open record of the expansion service");
    if(__atomic_sub_fetch(&sim_expansion_disabled, 1, __ATOMIC_SEQ_CST) < 0) SIM_FAIL("expansion_enable without a disable before it");
}
struct FuriHalSerialHandle { int id; };
static FuriHalSerialHandle sim_usart = {.id = 0};
static pthread_mutex_t serial_mx = PTHREAD_MUTEX_INITIALIZER;
volatile bool sim_serial_held_by_other = false; // test switch: another program holds the USART (acquire gives NULL)
static bool serial_acquired = false, serial_inited = false;
static FuriHalSerialAsyncRxCallback serial_cb = NULL; static void* serial_ctx = NULL;
static int serial_in_isr = 0; static uint8_t serial_byte = 0;
uint32_t sim_serial_baud = 0; int sim_serial_acquires = 0, sim_serial_releases = 0;
FuriHalSerialHandle* furi_hal_serial_control_acquire(FuriHalSerialId id) {
    if(id != FuriHalSerialIdUsart) SIM_FAIL("the app only asks for the USART of pins 13 / 14");
    pthread_mutex_lock(&serial_mx);
    if(sim_serial_held_by_other || serial_acquired) { pthread_mutex_unlock(&serial_mx); return NULL; }
    if(sim_expansion_disabled <= 0) SIM_FAIL("the USART acquired while the expansion service still listens on it");
    serial_acquired = true; sim_serial_acquires++;
    pthread_mutex_unlock(&serial_mx);
    return &sim_usart;
}
void furi_hal_serial_control_release(FuriHalSerialHandle* h) {
    pthread_mutex_lock(&serial_mx);
    if(h != &sim_usart || !serial_acquired) SIM_FAIL("release of a USART that is not held");
    if(serial_inited) SIM_FAIL("the USART released while still initialised (deinit first)");
    if(serial_cb) SIM_FAIL("the USART released with its receive interrupt still on");
    serial_acquired = false; sim_serial_releases++;
    pthread_mutex_unlock(&serial_mx);
}
void furi_hal_serial_init(FuriHalSerialHandle* h, uint32_t baud) {
    if(h != &sim_usart || !serial_acquired) SIM_FAIL("init of a USART that is not held");
    serial_inited = true; sim_serial_baud = baud;
}
void furi_hal_serial_deinit(FuriHalSerialHandle* h) {
    if(h != &sim_usart || !serial_inited) SIM_FAIL("deinit of a USART that is not initialised");
    if(serial_cb) SIM_FAIL("the USART deinitialised with its receive interrupt still on");
    serial_inited = false;
}
void furi_hal_serial_async_rx_start(FuriHalSerialHandle* h, FuriHalSerialAsyncRxCallback cb, void* ctx, bool report_errors) {
    (void)report_errors;
    if(h != &sim_usart || !serial_inited || cb == NULL) SIM_FAIL("async RX started on a USART that is not ready, or without a callback");
    pthread_mutex_lock(&serial_mx); serial_ctx = ctx; serial_cb = cb; pthread_mutex_unlock(&serial_mx);
}
void furi_hal_serial_async_rx_stop(FuriHalSerialHandle* h) {
    if(h != &sim_usart) SIM_FAIL("async RX stopped on another handle");
    pthread_mutex_lock(&serial_mx); serial_cb = NULL; serial_ctx = NULL; pthread_mutex_unlock(&serial_mx); // after this no "interrupt" runs
}
uint8_t furi_hal_serial_async_rx(FuriHalSerialHandle* h) {
    if(h != &sim_usart || !serial_in_isr) SIM_FAIL("furi_hal_serial_async_rx outside the receive interrupt (furi_check(FURI_IS_IRQ_MODE()))");
    return serial_byte;
}
// The scenario's wire: every byte is one receive "interrupt" (on the caller's thread, as an interrupt preempts whatever runs).
// Returns the bytes delivered (0 while no receive interrupt is on).
int sim_serial_feed(const char* bytes, size_t length) {
    int delivered = 0;
    for(size_t i = 0; i < length; i++) {
        pthread_mutex_lock(&serial_mx);
        if(serial_cb) { serial_in_isr = 1; serial_byte = (uint8_t)bytes[i]; serial_cb(&sim_usart, FuriHalSerialRxEventData, serial_ctx); serial_in_isr = 0; delivered++; }
        pthread_mutex_unlock(&serial_mx);
    }
    return delivered;
}
bool sim_serial_is_free(void) { pthread_mutex_lock(&serial_mx); const bool free_ = !serial_acquired && !serial_inited && !serial_cb; pthread_mutex_unlock(&serial_mx); return free_; }

// ---- the stream buffer (a byte FIFO: send never waits from the "interrupt", receive waits up to its timeout) ----
struct FuriStreamBuffer { pthread_mutex_t mx; pthread_cond_t cv; uint8_t* data; size_t size, head, count, trigger; long heap; };
FuriStreamBuffer* furi_stream_buffer_alloc(size_t size, size_t trigger) {
    if(size == 0 || trigger == 0 || trigger > size) SIM_FAIL("stream buffer of size %zu with trigger %zu", size, trigger);
    FuriStreamBuffer* b = calloc(1, sizeof *b); b->data = calloc(1, size); b->size = size; b->trigger = trigger;
    pthread_mutex_init(&b->mx, NULL); pthread_cond_init(&b->cv, NULL);
    b->heap = heap_cost(44U + size + 1U); heap_charge(b->heap);
    return b;
}
void furi_stream_buffer_free(FuriStreamBuffer* b) {
    if(!b) SIM_FAIL("furi_stream_buffer_free(NULL)");
    pthread_mutex_destroy(&b->mx); pthread_cond_destroy(&b->cv); free(b->data); heap_charge(-b->heap); free(b);
}
size_t furi_stream_buffer_send(FuriStreamBuffer* b, const void* data, size_t length, uint32_t timeout) {
    if(timeout != 0U && serial_in_isr) SIM_FAIL("a stream buffer send that may wait, in an interrupt");
    pthread_mutex_lock(&b->mx);
    size_t n = 0;
    while(n < length && b->count < b->size) { b->data[(b->head + b->count) % b->size] = ((const uint8_t*)data)[n++]; b->count++; }
    if(b->count >= b->trigger) pthread_cond_broadcast(&b->cv);
    pthread_mutex_unlock(&b->mx);
    return n;
}
int sim_stream_reads = 0;
size_t furi_stream_buffer_receive(FuriStreamBuffer* b, void* data, size_t length, uint32_t timeout) {
    __atomic_fetch_add(&sim_stream_reads, 1, __ATOMIC_RELAXED);
    struct timespec dl; clock_gettime(CLOCK_REALTIME, &dl);
    dl.tv_sec += timeout / 1000U; dl.tv_nsec += (long)(timeout % 1000U) * 1000000L; if(dl.tv_nsec >= 1000000000L) { dl.tv_sec++; dl.tv_nsec -= 1000000000L; }
    pthread_mutex_lock(&b->mx);
    // As xStreamBufferReceive(): what is there is returned at once; only a reader that found the buffer empty waits, and then for the trigger level.
    if(b->count == 0U) while(b->count < b->trigger) { if(timeout == 0U || pthread_cond_timedwait(&b->cv, &b->mx, &dl) != 0) break; }
    size_t n = 0;
    while(n < length && b->count > 0) { ((uint8_t*)data)[n++] = b->data[b->head]; b->head = (b->head + 1U) % b->size; b->count--; }
    pthread_mutex_unlock(&b->mx);
    return n;
}

// ---- power service: 5 V on the GPIO header (OTG) ----
// Two facts, as on the device: the request the power service holds (power_is_otg_enabled(): the owner's "5V on GPIO", an app) and
// the rail itself (furi_hal_power_is_otg_enabled(): the charger's OTG output), which a program can also switch on through the HAL
// without the service (sim_otg_foreign). The module of the model sees the rail.
_Atomic bool sim_otg_on = false;
_Atomic bool sim_otg_requested = false;
_Atomic bool sim_otg_foreign = false;
_Atomic int sim_otg_switch_ons = 0, sim_otg_switch_offs = 0;
void power_enable_otg(Power* power, bool enable) {
    if(power != g_power) SIM_FAIL("power_enable_otg: not the record of the power service");
    if(__atomic_load_n(&rec_open[3], __ATOMIC_SEQ_CST) <= 0) SIM_FAIL("power_enable_otg: the power record is not open");
    if(enable && !sim_otg_requested) sim_otg_switch_ons++;
    if(!enable && sim_otg_requested) sim_otg_switch_offs++;
    sim_otg_requested = enable;
    sim_otg_on = enable || sim_otg_foreign; // the service never switches off a rail it did not switch on (power.c)
}
bool power_is_otg_enabled(Power* power) {
    if(power != g_power) SIM_FAIL("power_is_otg_enabled: not the record of the power service");
    return sim_otg_requested;
}
bool furi_hal_power_is_otg_enabled(void) {
    return sim_otg_on;
}
void sim_otg_set(bool requested, bool foreign) {
    sim_otg_requested = requested;
    sim_otg_foreign = foreign;
    sim_otg_on = requested || foreign;
}
int sim_gui_record_open(void) { return rec_open[2]; }

// ============================================================================
// notification
// ============================================================================
#define MSG(n) const NotificationMessage message_##n = {#n};
MSG(display_backlight_on) MSG(display_backlight_off)
MSG(red_255) MSG(green_255) MSG(blue_255) MSG(red_0) MSG(green_0) MSG(blue_0)
MSG(delay_50) MSG(delay_100) MSG(delay_250) MSG(vibro_on) MSG(vibro_off)
MSG(note_e6) MSG(note_a6) MSG(note_c7) MSG(sound_off)
const NotificationSequence sequence_display_backlight_on = {&message_display_backlight_on, NULL};
const NotificationSequence sequence_display_backlight_off = {&message_display_backlight_off, NULL};
const NotificationSequence sequence_single_vibro = {&message_vibro_on, &message_delay_100, &message_vibro_off, NULL}; // as the firmware's

static pthread_mutex_t notif_lock = PTHREAD_MUTEX_INITIALIZER;
SimNotification sim_notifications[SIM_MAX_NOTIFICATIONS];
int sim_notification_count = 0;
void notification_message(NotificationApp* app, const NotificationSequence* seq) {
    if(app != g_notify) SIM_FAIL("notification_message with a bad app pointer");
    if(rec_open[0] <= 0) SIM_FAIL("notification used after the record was closed");
    SimNotification n; memset(&n, 0, sizeof n);
    n.t_ms = sim_now_ms();
    const NotificationMessage* const* p = *seq;
    size_t used = 0;
    for(int guard = 0; p[guard] != NULL; guard++) {
        if(guard > 64) SIM_FAIL("notification sequence not NULL terminated");
        const int w = snprintf(n.names + used, sizeof n.names - used, "%s%s", guard ? "," : "", p[guard]->name);
        if(w < 0 || (size_t)w >= sizeof n.names - used) SIM_FAIL("notification name list longer than the %zu byte record", sizeof n.names);
        used += (size_t)w;
    }
    pthread_mutex_lock(&notif_lock);
    if(sim_notification_count < SIM_MAX_NOTIFICATIONS) sim_notifications[sim_notification_count++] = n;
    pthread_mutex_unlock(&notif_lock);
}
int sim_count_notifications(const char* needle) {
    int c = 0;
    pthread_mutex_lock(&notif_lock);
    for(int i = 0; i < sim_notification_count; i++) if(strstr(sim_notifications[i].names, needle)) c++;
    pthread_mutex_unlock(&notif_lock);
    return c;
}
int sim_count_notifications_exact(const char* names) {
    int c = 0;
    pthread_mutex_lock(&notif_lock);
    for(int i = 0; i < sim_notification_count; i++) if(!strcmp(sim_notifications[i].names, names)) c++;
    pthread_mutex_unlock(&notif_lock);
    return c;
}
void sim_clear_notifications(void) { pthread_mutex_lock(&notif_lock); sim_notification_count = 0; pthread_mutex_unlock(&notif_lock); }

// ============================================================================
// storage (the SD card is a directory)
// ============================================================================
char sim_sd_root[256] = "/tmp/vp_sim_sd";
int sim_fail_rename = 0, sim_fail_write = 0, sim_fail_mkdir = 0, sim_cut_in_rename = 0;
volatile int sim_fail_remove = 0;
bool sim_rtc_valid = false;
uint16_t sim_rtc_year = 2026;
uint8_t sim_rtc_month = 11, sim_rtc_day = 5, sim_rtc_hour = 10, sim_rtc_minute = 49, sim_rtc_second = 0;
int sim_sd_missing = 0;
uint64_t sim_sd_free = 4ULL << 30;
long sim_report_write_budget = -1;
int sim_report_write_delay_ms = 0; // a slow card: every write of the report takes this long
int sim_write_delay_ms = 0; // ... every write of any file
int sim_fail_report_sync = 0;
int sim_fail_trace_write = 0, sim_fail_trace_sync = 0; // the run trace (trace.txt) alone fails: a write / a sync is refused
volatile int sim_trace_writes = 0, sim_trace_syncs = 0, sim_trace_unsynced = 0, sim_trace_max_unsynced = 0; // lines written / synced; the most lines that were ever written and not yet synced
volatile int sim_crumb_writes = 0; // how often the breadcrumb (lastrun.txt) was opened for writing
// `refused`: an open that failed and was not closed yet. storage.h: storage_file_close() must be called even then (the service keeps the
// File in its list of open files until it is), storage_file_free() does it by itself.
struct File { int fd; bool open; bool refused; bool report; bool trace; FS_Error error; DIR* dir; char dir_path[512]; };

static void map_path(const char* path, char* out, size_t cap) {
    // APP_ASSETS_PATH: the storage service maps /assets to the app's folder of unpacked assets
    if(strncmp(path, "/assets/", 8) == 0) {
        if(strstr(path, "..")) SIM_FAIL("path traversal: %s", path);
        snprintf(out, cap, "%s/apps_assets/tetra_sniffer%s", sim_sd_root, path + 7);
        return;
    }
    if(strncmp(path, "/ext", 4) != 0 || (path[4] != '/' && path[4] != 0)) SIM_FAIL("path outside /ext: %s", path);
    if(strstr(path, "..")) SIM_FAIL("path traversal: %s", path);
    snprintf(out, cap, "%s%s", sim_sd_root, path + 4);
}
File* storage_file_alloc(Storage* s) { if(s != g_storage) SIM_FAIL("bad storage"); File* f = calloc(1, sizeof *f); f->fd = -1; heap_charge(heap_cost(16U)); return f; }
void storage_file_free(File* f) { if(f->dir) SIM_FAIL("File freed with its folder open (storage_dir_close first)"); if(f->open) SIM_FAIL("File freed while open (storage_file_free closes it, but the code must close explicitly)"); free(f); heap_charge(-heap_cost(16U)); }
bool storage_file_open(File* f, const char* path, FS_AccessMode am, FS_OpenMode om) {
    if(f->open) SIM_FAIL("file opened twice");
    if(f->refused) SIM_FAIL("a File opened again after a failed open without storage_file_close(): the storage service would keep a stale entry");
    char p[512]; map_path(path, p, sizeof p);
    int flags = (am == FSAM_READ) ? O_RDONLY : O_WRONLY;
    f->refused = true;
    // The combinations the app uses: read an existing file; write a file from scratch (a .tmp), a new file only (the session
    // log never overwrites a file), or at the end of a file (the session log's later writes; created when missing, like FatFs).
    if(am == FSAM_READ && om != FSOM_OPEN_EXISTING) SIM_FAIL("unexpected open mode combination (read)");
    if(am == FSAM_WRITE && om == FSOM_CREATE_ALWAYS) flags |= O_CREAT | O_TRUNC;
    else if(am == FSAM_WRITE && om == FSOM_CREATE_NEW) flags |= O_CREAT | O_EXCL;
    else if(am == FSAM_WRITE && om == FSOM_OPEN_APPEND) flags |= O_CREAT | O_APPEND;
    else if(am == FSAM_WRITE) SIM_FAIL("unexpected open mode combination (write)");
    if(sim_sd_missing) return false;
    f->fd = open(p, flags, 0644);
    f->open = (f->fd >= 0);
    f->refused = !f->open;
    f->report = (strstr(path, "/reports/") != NULL);
    f->trace = f->open && (am == FSAM_WRITE) && (strcmp(path, "/ext/apps_data/tetra_sniffer/trace.txt") == 0);
    if(f->open && (am == FSAM_WRITE) && (strcmp(path, "/ext/apps_data/tetra_sniffer/lastrun.txt") == 0)) sim_crumb_writes++;
    return f->open;
}
bool storage_file_is_open(File* f) { return f != NULL && f->open; }
bool storage_file_close(File* f) {
    if(f->refused) { f->refused = false; return false; }
    if(!f->open) SIM_FAIL("close of a file that is not open");
    close(f->fd); f->open = false; f->fd = -1;
    return true;
}
size_t storage_file_read(File* f, void* buf, size_t n) {
    if(!f->open) SIM_FAIL("read on a closed file");
    ssize_t r = read(f->fd, buf, n);
    f->error = (r < 0) ? FSE_INTERNAL : FSE_OK;
    return r < 0 ? 0 : (size_t)r;
}
FS_Error storage_file_get_error(File* f) { return f->error; }
size_t storage_file_write(File* f, const void* buf, size_t n) {
    if(!f->open) SIM_FAIL("write on a closed file");
    if(sim_fail_write) return 0;
    if(f->trace && sim_fail_trace_write) return 0;
    if(f->report && sim_report_write_delay_ms > 0) usleep((useconds_t)sim_report_write_delay_ms * 1000U);
    if(sim_write_delay_ms > 0) usleep((useconds_t)sim_write_delay_ms * 1000U);
    if(f->report && sim_report_write_budget >= 0) { /* a card that fills up / is pulled in the middle of a report */
        if((long)n > sim_report_write_budget) { n = (size_t)sim_report_write_budget; sim_report_write_budget = 0; }
        else sim_report_write_budget -= (long)n;
    }
    ssize_t r = write(f->fd, buf, n);
    if(f->trace && r > 0) { sim_trace_writes++; sim_trace_unsynced++; if(sim_trace_unsynced > sim_trace_max_unsynced) sim_trace_max_unsynced = sim_trace_unsynced; }
    return r < 0 ? 0 : (size_t)r;
}
uint64_t storage_file_size(File* f) { if(!f->open) SIM_FAIL("size on a closed file"); struct stat st; if(fstat(f->fd, &st) != 0) return 0; return (uint64_t)st.st_size; }
bool storage_file_seek(File* f, uint32_t offset, bool from_start) {
    if(!f->open) SIM_FAIL("seek on a closed file");
    if(sim_sd_missing) return false;
    return lseek(f->fd, (off_t)offset, from_start ? SEEK_SET : SEEK_CUR) >= 0;
}
uint64_t storage_file_tell(File* f) { if(!f->open) SIM_FAIL("tell on a closed file"); const off_t at = lseek(f->fd, 0, SEEK_CUR); return (at < 0) ? 0U : (uint64_t)at; }
int sim_fail_truncate = 0; // the card refuses to cut a file (a write that was cut short stays until the next write cuts it)
bool storage_file_truncate(File* f) {
    if(!f->open) SIM_FAIL("truncate on a closed file");
    if(sim_sd_missing || sim_fail_truncate) return false;
    const off_t at = lseek(f->fd, 0, SEEK_CUR);
    return (at >= 0) && (ftruncate(f->fd, at) == 0);
}
bool storage_file_sync(File* f) {
    if(!f->open) SIM_FAIL("sync on a closed file");
    if(f->report && sim_fail_report_sync) return false;
    if(f->trace && sim_fail_trace_sync) return false;
    const bool ok = fsync(f->fd) == 0;
    if(f->trace && ok) { sim_trace_syncs++; sim_trace_unsynced = 0; }
    return ok;
}
FS_Error storage_sd_status(Storage* s) { if(s != g_storage) SIM_FAIL("bad storage"); return sim_sd_missing ? FSE_NOT_READY : FSE_OK; }
FS_Error storage_common_fs_info(Storage* s, const char* path, uint64_t* total, uint64_t* freeb) {
    if(s != g_storage) SIM_FAIL("bad storage");
    if(strcmp(path, "/ext") != 0) SIM_FAIL("fs_info for %s", path);
    if(sim_sd_missing) return FSE_NOT_READY;
    *total = 8ULL << 30; *freeb = sim_sd_free; return FSE_OK;
}
void furi_hal_rtc_get_datetime(DateTime* d) {
    memset(d, 0, sizeof *d);
    if(sim_rtc_valid) { d->year = sim_rtc_year; d->month = sim_rtc_month; d->day = sim_rtc_day; d->hour = sim_rtc_hour; d->minute = sim_rtc_minute; d->second = sim_rtc_second; d->weekday = 1; }
    else { d->year = 2000; d->month = 1; d->day = 1; d->weekday = 6; }
}
volatile bool sim_rtc_stealth = false;
bool furi_hal_rtc_is_flag_set(FuriHalRtcFlag flag) { return (flag == FuriHalRtcFlagStealthMode) && sim_rtc_stealth; }
uint32_t furi_hal_random_get(void) { static uint32_t x = 0x1234ABCDu; x = x * 1664525u + 1013904223u; return x; }
volatile int sim_mkdir_calls = 0;
bool storage_simply_mkdir(Storage* s, const char* path) {
    if(s != g_storage) SIM_FAIL("bad storage");
    __atomic_add_fetch(&sim_mkdir_calls, 1, __ATOMIC_SEQ_CST);
    if(sim_fail_mkdir || sim_sd_missing) return false;
    char p[512]; map_path(path, p, sizeof p);
    int r = mkdir(p, 0755);
    return r == 0 || errno == EEXIST;
}
bool storage_simply_remove(Storage* s, const char* path) {
    if(s != g_storage) SIM_FAIL("bad storage");
    if(sim_fail_remove) return false;
    char p[512]; map_path(path, p, sizeof p);
    int r = unlink(p);
    return r == 0 || errno == ENOENT;
}
// The size of a file (the About accordion asks for the .fap's); only regular files and folders, as the real one.
FS_Error storage_common_stat(Storage* s, const char* path, FileInfo* fileinfo) {
    if(s != g_storage) SIM_FAIL("bad storage");
    char p[512]; map_path(path, p, sizeof p);
    struct stat st;
    if(stat(p, &st) != 0) return FSE_NOT_EXIST;
    if(fileinfo) { fileinfo->flags = S_ISDIR(st.st_mode) ? 1U : 0U; fileinfo->size = S_ISDIR(st.st_mode) ? 0U : (uint64_t)st.st_size; }
    return FSE_OK;
}
volatile int sim_dir_opens = 0;
bool storage_dir_open(File* f, const char* path) {
    if(f->open || f->dir) SIM_FAIL("storage_dir_open on a File in use");
    __atomic_add_fetch(&sim_dir_opens, 1, __ATOMIC_SEQ_CST);
    if(sim_sd_missing) return false;
    map_path(path, f->dir_path, sizeof f->dir_path);
    f->dir = opendir(f->dir_path);
    return f->dir != NULL;
}
bool storage_dir_read(File* f, FileInfo* fileinfo, char* name, uint16_t name_length) {
    if(f->dir == NULL) return false;
    for(;;) {
        struct dirent* e = readdir(f->dir);
        if(e == NULL) return false;
        if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[1024]; snprintf(p, sizeof p, "%s/%s", f->dir_path, e->d_name);
        struct stat st;
        if(stat(p, &st) != 0) continue;
        if(fileinfo) { fileinfo->flags = S_ISDIR(st.st_mode) ? 1U : 0U; fileinfo->size = S_ISDIR(st.st_mode) ? 0U : (uint64_t)st.st_size; }
        if(name && name_length > 0U) { snprintf(name, name_length, "%s", e->d_name); } /* cut to the buffer, as the firmware */
        return true;
    }
}
bool storage_dir_close(File* f) {
    if(f->dir) closedir(f->dir);
    f->dir = NULL;
    return true;
}
bool file_info_is_dir(const FileInfo* fileinfo) { return (fileinfo->flags & 1U) != 0U; }
const char* storage_error_get_desc(FS_Error error) {
    switch(error) {
    case FSE_OK: return "OK";
    case FSE_NOT_EXIST: return "file/dir not exist";
    case FSE_EXIST: return "file/dir already exist";
    case FSE_NOT_READY: return "filesystem not ready";
    default: return "internal error";
    }
}
bool storage_common_exists(Storage* s, const char* path) {
    if(s != g_storage) SIM_FAIL("bad storage");
    char p[512]; map_path(path, p, sizeof p);
    return access(p, F_OK) == 0;
}
// Models the real Momentum storage_common_rename() (storage_external_api.c): an existing
// destination file is deleted FIRST, then the rename runs. That is two steps, and a power loss
// between them leaves no destination. sim_cut_in_rename stops after the first step.
FS_Error storage_common_rename(Storage* s, const char* a, const char* b) {
    if(s != g_storage) SIM_FAIL("bad storage");
    if(sim_fail_rename) return FSE_INTERNAL;
    char pa[512], pb[512]; map_path(a, pa, sizeof pa); map_path(b, pb, sizeof pb);
    if(access(pa, F_OK) != 0) return FSE_NOT_EXIST;
    if(access(pb, F_OK) == 0) unlink(pb);
    if(sim_cut_in_rename) return FSE_INTERNAL;
    return rename(pa, pb) == 0 ? FSE_OK : FSE_INTERNAL;
}

// Momentum's storage_common_migrate(): a rename when nothing is at the new path, otherwise folder by folder and file by file; a file
// whose name is taken there gets a number (settings1.cfg). The old folder goes when everything has moved.
static bool migrate_into(const char* from, const char* to) {
    struct stat st;
    if(stat(to, &st) != 0) return rename(from, to) == 0;
    if(stat(from, &st) == 0 && S_ISDIR(st.st_mode)) {
        DIR* d = opendir(from);
        if(!d) return false;
        bool ok = true;
        for(struct dirent* e; ok && (e = readdir(d));) {
            if(!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char a[900], b[900];
            snprintf(a, sizeof a, "%s/%s", from, e->d_name); snprintf(b, sizeof b, "%s/%s", to, e->d_name);
            ok = migrate_into(a, b);
        }
        closedir(d);
        return ok && rmdir(from) == 0;
    }
    for(int k = 1; k < 100; k++) {
        const char* dot = strrchr(to, '.');
        char next[950]; snprintf(next, sizeof next, "%.*s%d%s", (int)(dot - to), to, k, dot);
        if(stat(next, &st) != 0) return rename(from, next) == 0;
    }
    return false;
}
FS_Error storage_common_migrate(Storage* s, const char* a, const char* b) {
    if(s != g_storage) SIM_FAIL("bad storage");
    char pa[512], pb[512]; map_path(a, pa, sizeof pa); map_path(b, pb, sizeof pb);
    if(access(pa, F_OK) != 0) return FSE_OK;
    if(sim_fail_rename) return FSE_INTERNAL;
    return migrate_into(pa, pb) ? FSE_OK : FSE_INTERNAL;
}

// ============================================================================
// sub-GHz radio + RF environment
// ============================================================================
static pthread_mutex_t rf_lock = PTHREAD_MUTEX_INITIALIZER;
SimCarrier sim_carriers[SIM_MAX_CARRIERS];
double sim_noise_dbm = -104.0; /* the mean: one reading swings by 1.6 dB around it */
double sim_rf_overload_db_per_khz = 0.0; /* a handset a few metres away overloads the front end: it is heard everywhere, this much weaker per kHz (0: it is not) */
static enum { RADIO_SLEEP, RADIO_IDLE, RADIO_RX } radio_state = RADIO_SLEEP;
static uint32_t radio_freq = 0;
static bool radio_loaded = false;
static uint32_t rng = 0xC0FFEEu; // used by the thread that owns the radio only
static double rnd_unit(void) { rng = rng * 1664525u + 1013904223u; return ((double)(rng >> 8) + 0.5) / 16777216.0; }
static double rnd_bell(void) { return sqrt(-2.0 * log(rnd_unit())) * cos(6.283185307179586 * rnd_unit()); }

SimTune sim_tunes[SIM_MAX_TUNES];
int sim_tune_count = 0;
int sim_rssi_reads = 0, sim_rssi_reads_outside_rx = 0;
static bool freq_valid(uint32_t f) {
    return (f >= 281000000U && f <= 361000000U) || (f >= 378000000U && f <= 481000000U) || (f >= 749000000U && f <= 962000000U);
}
bool furi_hal_subghz_is_frequency_valid(uint32_t v) { return freq_valid(v); }

// The PLL model of both chips (core/vp_cc1101.h). The VCO runs at 4 x f in and below the 387 - 464 MHz band; the calibration's
// own choice of the core (TEST0.VCO_SEL_CAL_EN = 1) locks everywhere the app tunes; the forced high core (TEST0.VCO_SEL_CAL_EN = 0,
// FSCAL2.VCO_CORE_H_EN = 1) does not lock below 387 MHz; a scenario may make one setting never lock (bad_core) or fail the next
// calibrations wherever they are (fail_next). The forced LOW core (selection off, VCO_CORE_H_EN = 0) is a setting the app never
// writes: a calibration with it is a failure of the run.
static bool sim_pll_locks(uint32_t f, uint8_t test0, uint8_t fscal2, uint32_t min_hz, int bad_core, _Atomic int* fail_next) {
    const bool auto_core = (test0 & 0x02U) != 0U, high_core = (fscal2 & 0x20U) != 0U;
    if(!auto_core && !high_core) SIM_FAIL("calibration with the VCO selection off and the low core forced (TEST0 %02X FSCAL2 %02X)", test0, fscal2);
    if(auto_core && high_core) SIM_FAIL("calibration with a mixed VCO setting (TEST0 %02X FSCAL2 %02X): the app writes the TI pairs only", test0, fscal2);
    bool locked = (min_hz == 0U) || (f >= min_hz);
    if(!auto_core && f < 387000000U) locked = false;
    if((bad_core == SIM_CORE_AUTO_BAD && auto_core) || (bad_core == SIM_CORE_HIGH_BAD && !auto_core)) locked = false;
    if(__atomic_load_n(fail_next, __ATOMIC_SEQ_CST) > 0) { __atomic_sub_fetch(fail_next, 1, __ATOMIC_SEQ_CST); locked = false; }
    return locked;
}
// TI's choice, written out again by the model (not taken from the app): the high core from 322.88 / 430.5 / 861 MHz on.
static bool sim_ti_high(uint32_t f) {
    if(f <= 361000000U) return f >= 322880000U;
    if(f <= 481000000U) return f >= 430500000U;
    return f >= 861000000U;
}
SimInt sim_int;
static void sim_int_reset_regs(void) {
    memset(sim_int.regs, 0, sizeof sim_int.regs);
    sim_int.regs[0x03] = 0x07; sim_int.regs[0x18] = 0x04; sim_int.regs[0x24] = 0x0A; sim_int.regs[0x25] = 0x20; sim_int.regs[0x2C] = 0x88;
    sim_int.regs[0x2D] = 0x31; sim_int.regs[0x2E] = 0x0B;
}

void furi_hal_subghz_load_custom_preset(const uint8_t* preset) {
    // layout: { reg, value, ..., 0x00, 0x00, PATABLE[8] }
    bool bw_ok = false; int pairs = 0;
    for(int i = 0; i < 80; i += 2) {
        if(preset[i] == 0 && preset[i + 1] == 0) { pairs = i / 2; goto terminated; }
        if(preset[i] == 0x10) { bw_ok = (preset[i + 1] == 0xF5); }
        if(preset[i] > 0x2E) SIM_FAIL("preset register 0x%02X is not a CC1101 config register", preset[i]);
    }
    SIM_FAIL("preset has no 0x00,0x00 terminator");
terminated:
    if(!bw_ok) SIM_FAIL("preset MDMCFG4 is not 0xF5");
    if(pairs != 23) SIM_FAIL("preset has %d register pairs, expected 23", pairs);
    sim_int_reset_regs(); // the firmware resets the chip first (furi_hal_subghz_reset)
    for(int i = 0; i < 2 * pairs; i += 2) sim_int.regs[preset[i]] = preset[i + 1];
    radio_loaded = true; radio_state = RADIO_IDLE;
}
volatile bool sim_tunes_late = false;
void furi_hal_subghz_idle(void) {
    if(!radio_loaded) SIM_FAIL("idle before preset load");
    static uint32_t phase_us = 0U;
    phase_us = (phase_us + 370U) % 950U; // every part of a tick has its turn
    while(sim_tunes_late && fmod(mono_ms_f(), 1.0) * 1000.0 < (double)phase_us) sim_sleep_us(20U);
    radio_state = RADIO_IDLE;
}
void furi_hal_subghz_sleep(void) { radio_state = RADIO_SLEEP; }
void furi_hal_subghz_flush_rx(void) { if(radio_state != RADIO_IDLE) SIM_FAIL("flush_rx outside IDLE"); }
static double rx_since_ms = 0.0; // when the chip in use began to receive (only one of the two does)
int sim_levels_early = 0; // levels taken before they were valid
void furi_hal_subghz_rx(void) { if(radio_state != RADIO_IDLE) SIM_FAIL("rx() outside IDLE"); radio_state = RADIO_RX; rx_since_ms = mono_ms_f(); }
#define PLL_CAL_US 720U // the calibration of the synthesizer (datasheet, table 34: 735 us at most)
uint32_t furi_hal_subghz_set_frequency_and_path(uint32_t v) {
    if(radio_state != RADIO_IDLE) SIM_FAIL("set_frequency outside IDLE (state %d)", radio_state);
    if(!freq_valid(v)) SIM_FAIL("SubGhz: incorrect frequency %u (the real firmware furi_crash()es)", v);
    sim_sleep_us(PLL_CAL_US);
    radio_freq = v;
    // The firmware's tune: FREQ, SCAL (the result in FSCAL1), the RF path. MCSM0.FS_AUTOCAL = 0: the next SRX does not calibrate.
    const uint8_t test0 = sim_int.regs[0x2E], fscal2 = sim_int.regs[0x24];
    if(test0 & 0x02U) sim_int.tunes_auto++; else sim_int.tunes_high++;
    if(((test0 & 0x02U) == 0U) != sim_ti_high(v)) sim_int.tunes_off_rule++;
    const bool locked = sim_pll_locks(v, test0, fscal2, 0U, sim_int.pll_bad_core, &sim_int.pll_fail_next);
    sim_int.regs[0x25] = locked ? 0x1AU : 0x3FU;
    if(!locked) sim_int.unlocked_cals++;
    pthread_mutex_lock(&rf_lock);
    if(sim_tune_count < SIM_MAX_TUNES) { sim_tunes[sim_tune_count].t_ms = sim_now_ms(); sim_tunes[sim_tune_count].freq = v; sim_tune_count++; }
    pthread_mutex_unlock(&rf_lock);
    return v;
}
// What the 58 kHz filter takes away from a transmission `off_khz` beside its middle: nothing up to 28 kHz, then its edge falls by 2.2 dB per
// kHz, down to 45 dB. A TETRA carrier fills 24.3 kHz and a walkie-talkie about ten, so one on the edge is cut, not gone.
static double filter_loss_db(double off_khz, double half_khz) {
    if(off_khz + half_khz <= 28.0) return 0.0;
    double passed = 0.0;
    for(int i = 0; i < 16; i++) {
        const double beyond = fabs(off_khz - half_khz + (half_khz * ((2.0 * i) + 1.0) / 16.0)) - 28.0;
        passed += pow(10.0, ((beyond <= 0.0) ? 0.0 : -fmin(beyond * 2.2, 45.0)) / 10.0);
    }
    return -10.0 * log10(passed / 16.0);
}
// The level the radio measures on `freq` now, in CC1101 RSSI steps (0.5 dB, offset 74 dB), -128..127. Shared by the
// internal chip (furi_hal_subghz_get_rssi) and the external chip model (RSSI status register), so both see one RF world.
// One reading is the mean power of 138 us, eight independent complex samples (TI DN505, table 2: 58 kHz filter, FILTER_LENGTH 1). It is
// valid 1.31 ms after the chip began to receive, later by 0.27 for every step of the gain a strong signal takes; until then the
// register still shows the level of the channel before: an app that reads too early takes it for this one's.
static int rf_level_steps(uint32_t freq) {
    static int latched = -128;
    const double now = mono_ms_f();
    double power = 0.0; // of the transmissions, seen from the mean noise
    pthread_mutex_lock(&rf_lock);
    for(int i = 0; i < SIM_MAX_CARRIERS; i++) {
        const SimCarrier* c = &sim_carriers[i];
        const double air = now - 0.4; // the level follows the start and the end 0.4 ms late
        if(!c->active || air < c->from_ms || (c->until_ms > 0.0 && air > c->until_ms)) continue; // off, not begun yet, or finished
        if(c->period_ms > 0.0 && fmod(air, c->period_ms) >= c->on_ms) continue;
        const double off_khz = (c->freq == 0U) ? 0.0 : fabs((double)c->freq - (double)freq) / 1000.0;
        double loss = filter_loss_db(off_khz, (c->freq < 400000000U) ? 12.15 : 5.0);
        if(sim_rf_overload_db_per_khz > 0.0) loss = fmin(loss, sim_rf_overload_db_per_khz * off_khz);
        power += pow(10.0, ((double)c->dbm - loss - sim_noise_dbm) / 10.0);
    }
    const double noise_dbm = sim_noise_dbm;
    pthread_mutex_unlock(&rf_lock);
    const double amplitude = sqrt(2.0 * power);
    double sum = 0.0;
    for(int k = 0; k < 8; k++) { const double in = rnd_bell() + amplitude, quad = rnd_bell(); sum += (in * in) + (quad * quad); }
    const double level = noise_dbm + (10.0 * log10(sum / 16.0));
    const int gain_steps = (level > -60.0) ? 3 : (level > -75.0) ? 2 : (level > -90.0) ? 1 : 0;
    if(now - rx_since_ms >= 1.31 + (0.27 * gain_steps)) latched = (int)fmax(-128.0, fmin(127.0, round((level + 74.0) * 2.0)));
    else sim_levels_early++;
    return latched;
}
float furi_hal_subghz_get_rssi(void) {
    __atomic_add_fetch(&sim_rssi_reads, 1, __ATOMIC_RELAXED);
    if(radio_state != RADIO_RX) { __atomic_add_fetch(&sim_rssi_reads_outside_rx, 1, __ATOMIC_RELAXED); return -127.0f; }
    if(sim_int.regs[0x25] == 0x3FU) { sim_int.rssi_reads_unlocked++; return -40.0f; } // no lock: the free-running VCO's level
    return (float)((double)rf_level_steps(radio_freq) / 2.0 - 74.0);
}
static void set_carrier(int slot, SimCarrier carrier) {
    pthread_mutex_lock(&rf_lock);
    sim_carriers[slot] = carrier;
    pthread_mutex_unlock(&rf_lock);
}
// A handset sends 231 symbols in one slot of a frame of four (ETSI EN 300 392-2): 12.83 ms of every 56.67.
#define HANDSET_ON_MS    12.833
#define HANDSET_FRAME_MS (170.0 / 3.0)
// It sends whole slots: the first burst is the one that begins after the key was pressed, the last one the one in which it was released.
static double whole_bursts(double t_ms, bool end) {
    const double phase = fmod(t_ms, HANDSET_FRAME_MS);
    if(phase >= HANDSET_ON_MS) return t_ms; // between two bursts
    return t_ms - phase + (end ? HANDSET_ON_MS : HANDSET_FRAME_MS);
}
void sim_set_carrier(int slot, uint32_t freq, int dbm, bool burst, bool active) {
    const double now = mono_ms_f();
    pthread_mutex_lock(&rf_lock);
    const bool talking = sim_carriers[slot].active && sim_carriers[slot].period_ms == HANDSET_FRAME_MS && sim_carriers[slot].until_ms == 0.0;
    if(talking && !active) sim_carriers[slot].until_ms = whole_bursts(now, true);
    pthread_mutex_unlock(&rf_lock);
    if(talking && !active) return;
    set_carrier(slot, (SimCarrier){.freq = freq, .dbm = dbm, .on_ms = HANDSET_ON_MS, .period_ms = burst ? HANDSET_FRAME_MS : 0.0, .active = active, .from_ms = burst ? whole_bursts(now, false) : 0.0});
}
void sim_transmit(int slot, uint32_t freq, int dbm, bool burst, double duration_ms) {
    const double now = mono_ms_f(), until = now + duration_ms;
    set_carrier(slot, (SimCarrier){.freq = freq, .dbm = dbm, .on_ms = HANDSET_ON_MS, .period_ms = burst ? HANDSET_FRAME_MS : 0.0, .active = true,
                                   .from_ms = burst ? whole_bursts(now, false) : 0.0, .until_ms = burst ? whole_bursts(until, true) : until});
}
void sim_set_clicks(int slot, int dbm, double on_ms, double period_ms, bool active) {
    set_carrier(slot, (SimCarrier){.dbm = dbm, .on_ms = on_ms, .period_ms = period_ms, .active = active});
}
int sim_count_tunes_in(uint32_t lo_hz, uint32_t hi_hz) {
    pthread_mutex_lock(&rf_lock);
    int n = 0;
    for(int i = 0; i < sim_tune_count; i++) if(sim_tunes[i].freq >= lo_hz && sim_tunes[i].freq <= hi_hz) n++;
    pthread_mutex_unlock(&rf_lock);
    return n;
}
#include "sim_nfc.inc" // a phone next to the Flipper
#include "sim_ext_radio.inc"
int sim_radio_is_sleeping(void) { return radio_state == RADIO_SLEEP && sim_ext_sleeping_or_absent(); }
void sim_radio_reset(void) {
    radio_state = RADIO_SLEEP; radio_loaded = false; sim_tune_count = 0; memset(sim_carriers, 0, sizeof sim_carriers);
    sim_rf_overload_db_per_khz = 0.0; sim_levels_early = 0; sim_tunes_late = false;
    memset(&sim_int, 0, sizeof sim_int); sim_int_reset_regs();
    sim_ext_reset();
}

// ============================================================================
// canvas (real u8g2 + the real Flipper fonts, canvas.c semantics)
// ============================================================================
extern const uint8_t u8g2_font_helvB08_tr[];
extern const uint8_t u8g2_font_haxrcorp4089_tr[];
extern const uint8_t u8g2_font_profont22_tn[];

#define CANVAS_STRS  64
#define CANVAS_ICONS 48
struct Canvas {
    u8g2_t fb;
    int nstr; struct { int x, y; char text[64]; int font; int left, right, top, bottom; } str[CANVAS_STRS];
    int nicons; struct { int x, y; char name[16]; } icon[CANVAS_ICONS];
    int violations; char violation_text[256];
    int font;
};
static const u8x8_display_info_t info = {
    .chip_enable_level = 0, .chip_disable_level = 1, .post_chip_enable_wait_ns = 150, .pre_chip_disable_wait_ns = 50,
    .reset_pulse_width_ms = 1, .post_reset_wait_ms = 1, .sda_setup_time_ns = 50, .sck_pulse_width_ns = 120,
    .sck_clock_hz = 4000000UL, .spi_mode = 0, .i2c_bus_clock_100kHz = 4, .data_setup_time_ns = 40,
    .write_pulse_width_ns = 80, .tile_width = 16, .tile_height = 8, .default_x_offset = 0, .flipmode_x_offset = 4,
    .pixel_width = 128, .pixel_height = 64};
static uint8_t host_display_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) {
    (void)arg_int; (void)arg_ptr;
    switch(msg) {
    case U8X8_MSG_DISPLAY_SETUP_MEMORY: u8x8_d_helper_display_setup_memory(u8x8, &info); return 1;
    case U8X8_MSG_DISPLAY_INIT: u8x8_d_helper_display_init(u8x8); return 1;
    default: return 1;
    }
}
static uint8_t host_byte_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr; return 1; }
static uint8_t host_gpio_cb(u8x8_t* u8x8, uint8_t msg, uint8_t arg_int, void* arg_ptr) { (void)u8x8; (void)msg; (void)arg_int; (void)arg_ptr; return 1; }

static uint8_t** g_canvas_bufs; // every canvas buffer, reachable from here for the whole run (canvases live as long as the process)
static size_t g_canvas_bufs_count;
static pthread_mutex_t g_canvas_bufs_lock = PTHREAD_MUTEX_INITIALIZER;
static Canvas* canvas_new(void) {
    Canvas* c = calloc(1, sizeof *c);
    uint8_t tile_h; uint8_t* buf;
    u8g2_SetupDisplay(&c->fb, host_display_cb, u8x8_cad_001, host_byte_cb, host_gpio_cb);
    // u8g2_m_16_8_f() hands out ONE static buffer: every canvas (the GUI thread's and the text measurer's) needs its own,
    // or measuring a string from a scenario clears the frame the GUI thread is drawing (a data race in the harness).
    (void)u8g2_m_16_8_f(&tile_h);
    buf = calloc(16U * 8U * tile_h, 1);
    pthread_mutex_lock(&g_canvas_bufs_lock);
    g_canvas_bufs = realloc(g_canvas_bufs, (g_canvas_bufs_count + 1U) * sizeof *g_canvas_bufs);
    g_canvas_bufs[g_canvas_bufs_count++] = buf;
    pthread_mutex_unlock(&g_canvas_bufs_lock);
    u8g2_SetupBuffer(&c->fb, buf, tile_h, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8x8_InitDisplay(u8g2_GetU8x8(&c->fb));
    u8g2_ClearBuffer(&c->fb);
    u8g2_SetDrawColor(&c->fb, 1);
    canvas_set_font(c, FontSecondary);
    return c;
}
static void canvas_violation(Canvas* c, const char* what, int x, int y, const char* s) {
    c->violations++;
    if(!c->violation_text[0]) snprintf(c->violation_text, sizeof c->violation_text, "%s at (%d,%d) \"%s\"", what, x, y, s ? s : "");
}
void canvas_clear(Canvas* c) { u8g2_ClearBuffer(&c->fb); c->nstr = 0; c->nicons = 0; }
void canvas_set_color(Canvas* c, Color color) { u8g2_SetDrawColor(&c->fb, color); }
// The fonts of applications/services/gui/canvas.c (tests/check_firmware_facts.py reads that mapping in the firmware).
void canvas_set_font(Canvas* c, Font font) {
    u8g2_SetFontMode(&c->fb, 1);
    c->font = font;
    if(font == FontPrimary) u8g2_SetFont(&c->fb, u8g2_font_helvB08_tr);
    else if(font == FontSecondary) u8g2_SetFont(&c->fb, u8g2_font_haxrcorp4089_tr);
    else if(font == FontBigNumbers) u8g2_SetFont(&c->fb, u8g2_font_profont22_tn);
    else SIM_FAIL("font not used by the app");
}
// Every string drawn is checked: inside the screen, printable ASCII (the fonts of the Flipper hold nothing else: a byte of a
// UTF-8 letter would be drawn as nothing at all), and not over another string of the same frame.
// The box compared is the body of the text, from the top of the ascent to the baseline (descenders may reach into the line
// below, as the fonts' own line spacing allows).
static void record_str(Canvas* c, int x, int y, const char* s) {
    int w = u8g2_GetUTF8Width(&c->fb, s);
    int asc = u8g2_GetAscent(&c->fb);
    if(x < 0 || x + w > 128) canvas_violation(c, "text outside the 128 px width", x, y, s);
    if(y > 63 || y - asc < 0) canvas_violation(c, "text outside the 64 px height", x, y, s);
    for(const unsigned char* p = (const unsigned char*)s; *p; p++) {
        if(*p < 0x20U || *p > 0x7EU) { canvas_violation(c, "text is not printable ASCII (the fonts have no such glyph)", x, y, s); break; }
    }
    const int left = x, right = x + w - 1, top = y - asc + 1, bottom = y;
    for(int i = 0; i < c->nstr && w > 0; i++) {
        if(left <= c->str[i].right && c->str[i].left <= right && top <= c->str[i].bottom && c->str[i].top <= bottom && c->str[i].right >= c->str[i].left) {
            char both[200]; snprintf(both, sizeof both, "\"%s\" over \"%s\"", s, c->str[i].text);
            canvas_violation(c, "two texts overlap", x, y, both);
        }
    }
    if(c->nstr < CANVAS_STRS) {
        c->str[c->nstr].x = x; c->str[c->nstr].y = y; c->str[c->nstr].font = c->font; strncpy(c->str[c->nstr].text, s, 63);
        c->str[c->nstr].left = left; c->str[c->nstr].right = right; c->str[c->nstr].top = top; c->str[c->nstr].bottom = bottom;
        c->nstr++;
    }
}
void canvas_draw_str(Canvas* c, int32_t x, int32_t y, const char* s) {
    if(!s) return;
    record_str(c, x, y, s);
    u8g2_DrawUTF8(&c->fb, x, y, s);
}
void canvas_draw_str_aligned(Canvas* c, int32_t x, int32_t y, Align h, Align v, const char* s) {
    if(!s) return;
    switch(h) { case AlignLeft: break; case AlignRight: x -= u8g2_GetUTF8Width(&c->fb, s); break; case AlignCenter: x -= (u8g2_GetUTF8Width(&c->fb, s) / 2); break; default: SIM_FAIL("bad horizontal align"); }
    switch(v) { case AlignTop: y += u8g2_GetAscent(&c->fb); break; case AlignBottom: break; case AlignCenter: y += (u8g2_GetAscent(&c->fb) / 2); break; default: SIM_FAIL("bad vertical align"); }
    record_str(c, x, y, s);
    u8g2_DrawUTF8(&c->fb, x, y, s);
}
uint16_t canvas_string_width(Canvas* c, const char* s) { return s ? u8g2_GetUTF8Width(&c->fb, s) : 0; }
static bool canvas_inside(int x, int y, int w, int h) { return x >= 0 && y >= 0 && w >= 0 && h >= 0 && x + w <= 128 && y + h <= 64; }
void canvas_draw_box(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {
    if(!canvas_inside(x, y, (int)w, (int)h)) canvas_violation(c, "box outside the screen", x, y, "");
    u8g2_DrawBox(&c->fb, x, y, w, h);
}
void canvas_draw_frame(Canvas* c, int32_t x, int32_t y, size_t w, size_t h) {
    if(!canvas_inside(x, y, (int)w, (int)h)) canvas_violation(c, "frame outside the screen", x, y, "");
    u8g2_DrawFrame(&c->fb, x, y, w, h);
}
// u8g2_DrawRBox / u8g2_DrawRFrame: "w and h must be at least 2 * (r + 1)" is u8g2's documented rule, which the app keeps. The firmware's own
// u8g2 draws exactly from 2 * r on and garbage below it (tests/check_firmware_facts.py runs the library), so the rule has a margin.
static void canvas_check_round(Canvas* c, const char* what, int32_t x, int32_t y, size_t w, size_t h, size_t r) {
    if(!canvas_inside(x, y, (int)w, (int)h)) canvas_violation(c, what, x, y, "outside the screen");
    if(w < 2U * (r + 1U) || h < 2U * (r + 1U)) {
        char detail[64]; snprintf(detail, sizeof detail, "%zux%zu with radius %zu", w, h, r);
        canvas_violation(c, "rounded shape smaller than 2 * (r + 1) (u8g2's rule)", x, y, detail);
    }
}
void canvas_draw_rbox(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r) {
    canvas_check_round(c, "rbox", x, y, w, h, r);
    u8g2_DrawRBox(&c->fb, x, y, w, h, r);
}
void canvas_draw_rframe(Canvas* c, int32_t x, int32_t y, size_t w, size_t h, size_t r) {
    canvas_check_round(c, "rframe", x, y, w, h, r);
    u8g2_DrawRFrame(&c->fb, x, y, w, h, r);
}
void canvas_draw_disc(Canvas* c, int32_t x, int32_t y, size_t r) {
    if(!canvas_inside(x - (int)r, y - (int)r, 2 * (int)r + 1, 2 * (int)r + 1)) canvas_violation(c, "disc outside the screen", x, y, "");
    u8g2_DrawDisc(&c->fb, x, y, r, U8G2_DRAW_ALL);
}
void canvas_draw_line(Canvas* c, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    if(!canvas_inside(x1, y1, 1, 1) || !canvas_inside(x2, y2, 1, 1)) canvas_violation(c, "line outside the screen", x1, y1, "");
    u8g2_DrawLine(&c->fb, x1, y1, x2, y2);
}
void canvas_draw_dot(Canvas* c, int32_t x, int32_t y) {
    if(!canvas_inside(x, y, 1, 1)) canvas_violation(c, "dot outside the screen", x, y, "");
    u8g2_DrawPixel(&c->fb, x, y);
}
// As canvas.c: the bitmap is drawn SOLID (u8g2's bitmap_transparency is 0 from its setup on, and the canvas never changes it):
// the 1 bits in the draw color, the 0 bits in the other one. u8g2_DrawXBM draws exactly so.
void canvas_draw_icon(Canvas* c, int32_t x, int32_t y, const Icon* icon) {
    if(!icon || !icon->xbm) SIM_FAIL("canvas_draw_icon without an icon");
    if(!canvas_inside(x, y, icon->width, icon->height)) canvas_violation(c, "icon outside the screen", x, y, icon->name);
    if(c->nicons < CANVAS_ICONS) {
        c->icon[c->nicons].x = x; c->icon[c->nicons].y = y;
        snprintf(c->icon[c->nicons].name, sizeof c->icon[c->nicons].name, "%s", icon->name ? icon->name : "?");
        c->nicons++;
    }
    u8g2_DrawXBM(&c->fb, x, y, icon->width, icon->height, icon->xbm);
}
uint16_t icon_get_width(const Icon* icon) { if(!icon) SIM_FAIL("icon_get_width(NULL)"); return icon->width; }
uint16_t icon_get_height(const Icon* icon) { if(!icon) SIM_FAIL("icon_get_height(NULL)"); return icon->height; }
int sim_text_width(int font, const char* s) {
    static Canvas* c = NULL; if(!c) c = canvas_new();
    canvas_set_font(c, (Font)font);
    return u8g2_GetUTF8Width(&c->fb, s);
}

// ============================================================================
// FuriString (the path of the file browser) and the dialogs service
// ============================================================================
struct FuriString { char text[512]; long heap; };
FuriString* furi_string_alloc_set_str(const char* text) {
    FuriString* s = calloc(1, sizeof *s);
    if(strlen(text) >= sizeof s->text) SIM_FAIL("FuriString longer than the simulator's 511 bytes");
    strcpy(s->text, text);
    s->heap = FW_STRING_COST + ((strlen(text) >= 8U) ? heap_cost(strlen(text) + 1U) : 0L); heap_charge(s->heap);
    return s;
}
const char* furi_string_get_cstr(const FuriString* s) { return s->text; }
void furi_string_free(FuriString* s) { if(!s) SIM_FAIL("furi_string_free(NULL)"); heap_charge(-s->heap); free(s); }
FuriString* furi_string_alloc(void) { return furi_string_alloc_set_str(""); }
size_t furi_string_size(const FuriString* s) { if(!s) SIM_FAIL("furi_string_size(NULL)"); return strlen(s->text); }

// ---- loader, firmware version, API version ----
char sim_launch_path[128] = "/ext/apps/Sub-GHz/tetra_sniffer.fap";
bool loader_get_application_launch_path(Loader* instance, FuriString* name) {
    if(instance != g_loader) SIM_FAIL("bad loader");
    if(rec_open[5] <= 0) SIM_FAIL("loader used without an open record");
    if(sim_launch_path[0] == 0) return false;
    snprintf(name->text, sizeof name->text, "%s", sim_launch_path);
    return true;
}
char sim_enqueued_launch[128] = "";
int sim_enqueued_launches = 0;
void loader_enqueue_launch(Loader* instance, const char* name, const char* args, LoaderDeferredLaunchFlag flags) {
    if(instance != g_loader) SIM_FAIL("bad loader");
    if(rec_open[5] <= 0) SIM_FAIL("loader used without an open record");
    if((name == NULL) || (args != NULL)) SIM_FAIL("the app starts itself again by its path, without arguments");
    (void)flags;
    snprintf(sim_enqueued_launch, sizeof sim_enqueued_launch, "%s", name);
    sim_enqueued_launches++;
}
const char* version_get_version(const Version* v) { if(v != NULL) SIM_FAIL("the app asks for the running firmware's version only"); return "mntm-012"; }
void furi_hal_info_get_api_version(uint16_t* major, uint16_t* minor) { *major = 87U; *minor = 1U; }


// The file browser: the scenario chooses the answer before it presses OK on "Upload CSV" (sim_dialog_choose); the browser
// "stays open" sim_dialog_delay_ms (the dispatcher thread waits inside the call, as on the device) and records what it was asked.
char sim_dialog_answer[256] = "";        // the path the owner picks ("" = Back: nothing chosen)
int sim_dialog_delay_ms = 0;
volatile int sim_dialog_calls = 0;
char sim_dialog_extension[16] = "", sim_dialog_base[64] = "";
bool sim_dialog_hide_ext = true;
void dialog_file_browser_set_basic_options(DialogsFileBrowserOptions* options, const char* extension, const Icon* icon) {
    memset(options, 0x5A, sizeof *options); // like the firmware: every field is set below, nothing else is promised
    options->extension = extension;
    options->base_path = NULL;
    options->skip_assets = true;
    options->hide_dot_files = true;
    options->icon = icon;
    options->hide_ext = true;
    options->item_loader_callback = NULL;
    options->item_loader_context = NULL;
    options->select_right = false;
}
// The browser's options are written by the app thread and read by the scenario: under one lock (ThreadSanitizer found the
// unlocked reads of custom_csv_import), and so are the answer and the delay the scenario sets.
static pthread_mutex_t sim_dialog_lock = PTHREAD_MUTEX_INITIALIZER;
void sim_dialog_set(const char* answer, int delay_ms) {
    pthread_mutex_lock(&sim_dialog_lock);
    snprintf(sim_dialog_answer, sizeof sim_dialog_answer, "%s", answer ? answer : "");
    sim_dialog_delay_ms = delay_ms;
    pthread_mutex_unlock(&sim_dialog_lock);
}
void sim_dialog_seen(char* extension, size_t extension_cap, char* base, size_t base_cap, bool* hide_ext) {
    pthread_mutex_lock(&sim_dialog_lock);
    snprintf(extension, extension_cap, "%s", sim_dialog_extension);
    snprintf(base, base_cap, "%s", sim_dialog_base);
    *hide_ext = sim_dialog_hide_ext;
    pthread_mutex_unlock(&sim_dialog_lock);
}
bool dialog_file_browser_show(DialogsApp* context, FuriString* result_path, FuriString* path, const DialogsFileBrowserOptions* options) {
    if(context != g_dialogs || rec_open[4] <= 0) SIM_FAIL("dialog_file_browser_show without the dialogs record");
    if(!result_path || !path || !options || !options->extension) SIM_FAIL("dialog_file_browser_show with a NULL argument");
    pthread_mutex_lock(&sim_dialog_lock);
    snprintf(sim_dialog_extension, sizeof sim_dialog_extension, "%s", options->extension);
    snprintf(sim_dialog_base, sizeof sim_dialog_base, "%s", options->base_path ? options->base_path : "(none)");
    sim_dialog_hide_ext = options->hide_ext;
    char answer[sizeof sim_dialog_answer];
    snprintf(answer, sizeof answer, "%s", sim_dialog_answer);
    const int delay_ms = sim_dialog_delay_ms;
    pthread_mutex_unlock(&sim_dialog_lock);
    __atomic_add_fetch(&sim_dialog_calls, 1, __ATOMIC_SEQ_CST);
    if(delay_ms > 0) furi_delay_ms((uint32_t)delay_ms);
    if(answer[0] == 0) return false;
    snprintf(result_path->text, sizeof result_path->text, "%s", answer);
    return true;
}

// ============================================================================
// views, dispatcher, GUI thread
// ============================================================================
struct View {
    void* ctx; ViewDrawCallback draw; ViewInputCallback input; ViewNavigationCallback prev; ViewCallback enter, exit;
    void* model; size_t model_size; ViewDispatcher* vd;
    // ViewModelTypeLocking, as applications/services/gui/view.c: a recursive mutex that view_get_model() takes and
    // view_commit_model() gives back; the GUI thread holds it while it draws the view (view_draw()).
    bool model_locking; pthread_mutex_t model_mx; unsigned long model_owner; int model_depth;
    long heap;
    _Atomic int commits; // how often the app has written the model, shown or not
};
View* view_alloc(void) {
    View* v = calloc(1, sizeof(View));
    v->heap = heap_cost(52U); heap_charge(v->heap);
    __atomic_add_fetch(&sim_views_alive, 1, __ATOMIC_SEQ_CST);
    return v;
}
static bool view_model_held_by_me(const View* v) {
    return v->model_locking && __atomic_load_n(&v->model_owner, __ATOMIC_ACQUIRE) == (unsigned long)pthread_self();
}
static void view_model_lock(View* v) {
    if(!v->model_locking) return;
    pthread_mutex_lock(&v->model_mx);
    __atomic_store_n(&v->model_owner, (unsigned long)pthread_self(), __ATOMIC_RELEASE);
    v->model_depth++;
}
static void view_model_unlock(View* v, const char* api) {
    if(!v->model_locking) return;
    if(!view_model_held_by_me(v)) SIM_FAIL("%s: the model lock of the view is not held by this thread (the real code ends in furi_check(furi_mutex_release(...)))", api);
    v->model_depth--;
    if(v->model_depth == 0) __atomic_store_n(&v->model_owner, 0UL, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&v->model_mx);
}
void view_free(View* v) {
    if(v->vd) SIM_FAIL("view freed while still added to a dispatcher");
    if(v->model_locking) pthread_mutex_destroy(&v->model_mx);
    heap_charge(-v->heap);
    __atomic_sub_fetch(&sim_views_alive, 1, __ATOMIC_SEQ_CST);
    free(v->model); free(v);
}
void view_set_context(View* v, void* c) { v->ctx = c; }
void view_set_draw_callback(View* v, ViewDrawCallback cb) { v->draw = cb; }
void view_set_input_callback(View* v, ViewInputCallback cb) { v->input = cb; }
void view_set_previous_callback(View* v, ViewNavigationCallback cb) { v->prev = cb; }
void view_set_enter_callback(View* v, ViewCallback cb) { v->enter = cb; }
void view_set_exit_callback(View* v, ViewCallback cb) { v->exit = cb; }
void view_allocate_model(View* v, ViewModelType t, size_t size) {
    if(t != ViewModelTypeLockFree && t != ViewModelTypeLocking) SIM_FAIL("unknown model type (the real code ends in furi_crash())");
    if(size == 0) SIM_FAIL("model of size 0 (the real code ends in furi_check(size > 0))");
    if(v->model) SIM_FAIL("model allocated twice");
    v->model = calloc(1, size); v->model_size = size;
    const long model_heap = (t == ViewModelTypeLocking) ? (heap_cost(4U + size) + FW_MUTEX_COST) : heap_cost(size);
    v->heap += model_heap; heap_charge(model_heap);
    if(t == ViewModelTypeLocking) {
        pthread_mutexattr_t attr; pthread_mutexattr_init(&attr); pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
        pthread_mutex_init(&v->model_mx, &attr); pthread_mutexattr_destroy(&attr);
        v->model_locking = true;
    }
}
void* view_get_model(View* v) { if(!v->model) SIM_FAIL("get_model without a model"); view_model_lock(v); return v->model; }

#define MAX_EVENTS 512
typedef struct { InputEvent e; } QEvent;
struct ViewDispatcher {
    pthread_mutex_t lock;       // queue / current view
    pthread_cond_t cv;
    pthread_mutex_t draw_lock;  // serializes draw callbacks with view removal (the real GUI lock)
    View* views[8]; View* current; int switch_pending; uint32_t switch_id;
    QEvent q[MAX_EVENTS]; int qn;
    bool stop; void* ctx;
    ViewDispatcherNavigationEventCallback nav_cb; ViewDispatcherTickEventCallback tick_cb; uint32_t tick_period;
    Gui* gui; bool attached;
    pthread_t gui_th; bool gui_running; pthread_mutex_t redraw_lock; pthread_cond_t redraw_cv; bool redraw;
    Canvas* canvas;
    pthread_mutex_t frame_lock; SimFrame frame; int frames_drawn;
    View* first_of; SimFrame first_frame; // the picture a view came to the screen with, until another view comes
    pthread_t run_thread; bool running;
    uint8_t ongoing_input; View* ongoing_view; // like the real dispatcher: the view that got the first Press owns the key sequence
};
static ViewDispatcher* g_vd_raw = NULL;
#define g_vd_load() __atomic_load_n(&g_vd_raw, __ATOMIC_ACQUIRE)
#define g_vd_store(v) __atomic_store_n(&g_vd_raw, (v), __ATOMIC_RELEASE)

ViewDispatcher* view_dispatcher_alloc(void) {
    ViewDispatcher* vd = calloc(1, sizeof *vd);
    pthread_mutex_init(&vd->lock, NULL); pthread_cond_init(&vd->cv, NULL);
    pthread_mutex_init(&vd->draw_lock, NULL); pthread_mutex_init(&vd->redraw_lock, NULL); pthread_cond_init(&vd->redraw_cv, NULL);
    pthread_mutex_init(&vd->frame_lock, NULL);
    vd->canvas = canvas_new();
    g_vd_store(vd);
    heap_charge(1024L); // the firmware's dispatcher: see "the heap of the app" above
    return vd;
}
static void* gui_thread(void* p) {
    ViewDispatcher* vd = p;
    pthread_setname_np(pthread_self(), "sim-gui");
    pthread_mutex_lock(&vd->redraw_lock);
    while(vd->gui_running) {
        if(!vd->redraw) {
            struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_nsec += 60 * 1000000L; if(ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&vd->redraw_cv, &vd->redraw_lock, &ts);
        }
        if(!vd->gui_running) break;
        vd->redraw = false;
        pthread_mutex_unlock(&vd->redraw_lock);

        pthread_mutex_lock(&vd->draw_lock);
        pthread_mutex_lock(&vd->lock); View* v = vd->current; pthread_mutex_unlock(&vd->lock);
        if(v && v->draw) {
            canvas_clear(vd->canvas);
            canvas_set_color(vd->canvas, ColorBlack);
            canvas_set_font(vd->canvas, FontSecondary);
            vd->canvas->violations = 0; vd->canvas->violation_text[0] = 0;
            view_model_lock(v); // view_draw(): the model stays locked for the whole draw callback
            v->draw(vd->canvas, v->model ? v->model : v->ctx);
            view_model_unlock(v, "view_draw()");
            SimFrame f; memset(&f, 0, sizeof f);
            f.nstr = vd->canvas->nstr; f.nicons = vd->canvas->nicons;
            for(int i = 0; i < f.nicons; i++) {
                f.icon_x[i] = vd->canvas->icon[i].x; f.icon_y[i] = vd->canvas->icon[i].y; strcpy(f.icon_name[i], vd->canvas->icon[i].name);
            }
            for(int i = 0; i < f.nstr; i++) {
                f.x[i] = vd->canvas->str[i].x; f.y[i] = vd->canvas->str[i].y; f.font[i] = vd->canvas->str[i].font; strcpy(f.text[i], vd->canvas->str[i].text);
            }
            f.violations = vd->canvas->violations; strcpy(f.violation_text, vd->canvas->violation_text);
            const uint8_t* b = u8g2_GetBufferPtr(&vd->canvas->fb);
            for(int y = 0; y < 64; y++) for(int x = 0; x < 128; x++) f.px[y][x] = (b[(y / 8) * 128 + x] >> (y % 8)) & 1;
            pthread_mutex_lock(&vd->frame_lock);
            vd->frame = f; vd->frames_drawn++;
            if(vd->first_of != v) { vd->first_of = v; vd->first_frame = f; }
            pthread_mutex_unlock(&vd->frame_lock);
        }
        pthread_mutex_unlock(&vd->draw_lock);
        pthread_mutex_lock(&vd->redraw_lock);
    }
    pthread_mutex_unlock(&vd->redraw_lock);
    return NULL;
}
static void request_redraw(ViewDispatcher* vd) {
    pthread_mutex_lock(&vd->redraw_lock); vd->redraw = true; pthread_cond_signal(&vd->redraw_cv); pthread_mutex_unlock(&vd->redraw_lock);
}
void view_commit_model(View* v, bool update) {
    __atomic_add_fetch(&v->commits, 1, __ATOMIC_RELAXED);
    view_model_unlock(v, "view_commit_model()"); // unlocked first, the update callback after it (as the real one)
    if(update && v->vd) {
        pthread_mutex_lock(&v->vd->lock); bool cur = (v->vd->current == v); pthread_mutex_unlock(&v->vd->lock);
        if(cur) request_redraw(v->vd);
    }
}
void view_dispatcher_set_event_callback_context(ViewDispatcher* vd, void* c) { vd->ctx = c; }
void view_dispatcher_set_navigation_event_callback(ViewDispatcher* vd, ViewDispatcherNavigationEventCallback cb) { vd->nav_cb = cb; }
void view_dispatcher_set_tick_event_callback(ViewDispatcher* vd, ViewDispatcherTickEventCallback cb, uint32_t p) { vd->tick_cb = cb; vd->tick_period = p; }
void view_dispatcher_add_view(ViewDispatcher* vd, uint32_t id, View* v) {
    pthread_mutex_lock(&vd->lock);
    if(id >= 8 || vd->views[id]) { pthread_mutex_unlock(&vd->lock); SIM_FAIL("bad / duplicate view id %u", id); }
    if(v->vd) { pthread_mutex_unlock(&vd->lock); SIM_FAIL("view already added to a dispatcher"); }
    vd->views[id] = v; v->vd = vd;
    pthread_mutex_unlock(&vd->lock);
}
void view_dispatcher_remove_view(ViewDispatcher* vd, uint32_t id) {
    pthread_mutex_lock(&vd->draw_lock);
    pthread_mutex_lock(&vd->lock);
    if(id >= 8 || !vd->views[id]) { pthread_mutex_unlock(&vd->lock); pthread_mutex_unlock(&vd->draw_lock); SIM_FAIL("remove of an unknown view %u", id); }
    if(vd->current == vd->views[id]) {
        // As view_dispatcher_set_current_view(NULL): the exit callback runs with the GUI lock held (here draw_lock), not the queue's.
        View* leaving = vd->current;
        pthread_mutex_unlock(&vd->lock);
        if(leaving->exit) leaving->exit(leaving->ctx);
        pthread_mutex_lock(&vd->lock);
        vd->current = NULL;
    }
    if(vd->ongoing_view == vd->views[id]) vd->ongoing_view = NULL;
    vd->views[id]->vd = NULL; vd->views[id] = NULL;
    pthread_mutex_unlock(&vd->lock);
    pthread_mutex_unlock(&vd->draw_lock);
}
void view_dispatcher_attach_to_gui(ViewDispatcher* vd, Gui* gui, ViewDispatcherType t) {
    if(gui != g_gui) SIM_FAIL("attach with a bad gui");
    if(t != ViewDispatcherTypeFullscreen) SIM_FAIL("unexpected dispatcher type");
    if(rec_open[2] <= 0) SIM_FAIL("attach_to_gui without an open GUI record");
    vd->gui = gui; vd->attached = true; vd->gui_running = true;
    pthread_create(&vd->gui_th, NULL, gui_thread, vd);
}
void view_dispatcher_switch_to_view(ViewDispatcher* vd, uint32_t id) {
    pthread_mutex_lock(&vd->lock);
    if(id >= 8 || !vd->views[id]) { pthread_mutex_unlock(&vd->lock); SIM_FAIL("switch to an unknown view %u", id); }
    View* leaving = vd->current;
    pthread_mutex_unlock(&vd->lock);
    // view_dispatcher_set_current_view(): the exit callback of the view that is left, on the calling thread (also when it is the same view)
    if(leaving && leaving->exit) leaving->exit(leaving->ctx);
    pthread_mutex_lock(&vd->lock);
    View* entered = vd->current = vd->views[id];
    pthread_mutex_unlock(&vd->lock);
    if(entered->enter) entered->enter(entered->ctx);
    request_redraw(vd);
}
void view_dispatcher_free(ViewDispatcher* vd) {
    if(vd->running) SIM_FAIL("dispatcher freed while running");
    if(vd->attached) {
        if(rec_open[2] <= 0) SIM_FAIL("the GUI record must stay open until the dispatcher is freed");
        pthread_mutex_lock(&vd->redraw_lock); vd->gui_running = false; pthread_cond_signal(&vd->redraw_cv); pthread_mutex_unlock(&vd->redraw_lock);
        pthread_join(vd->gui_th, NULL);
    }
    for(int i = 0; i < 8; i++) if(vd->views[i]) SIM_FAIL("dispatcher freed with view %d still added", i);
    heap_charge(-1024L);
    pthread_mutex_destroy(&vd->lock); pthread_cond_destroy(&vd->cv); pthread_mutex_destroy(&vd->draw_lock);
    pthread_mutex_destroy(&vd->redraw_lock); pthread_cond_destroy(&vd->redraw_cv); pthread_mutex_destroy(&vd->frame_lock);
    free(vd->canvas); // u8g2 buffer is static in u8g2_d_memory.c
    if(g_vd_load() == vd) g_vd_store(NULL);
    free(vd);
}
static uint32_t current_id_locked(ViewDispatcher* vd) { for(uint32_t i = 0; i < 8; i++) if(vd->views[i] && vd->views[i] == vd->current) return i; return 0xFFFFFFFFu; }
size_t sim_view_model_copy(int id, void* out, size_t cap) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) return 0;
    pthread_mutex_lock(&vd->lock); View* v = (id >= 0 && id < 8) ? vd->views[id] : NULL; pthread_mutex_unlock(&vd->lock);
    if(!v || !v->model) return 0;
    view_model_lock(v);
    const size_t size = v->model_size;
    if(size <= cap) memcpy(out, v->model, size);
    view_model_unlock(v, "sim_view_model_copy");
    return size;
}
int sim_current_view(void) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) return -2;
    pthread_mutex_lock(&vd->lock); int id = (int)current_id_locked(vd); pthread_mutex_unlock(&vd->lock); return id;
}
// Whether a view is still added to the dispatcher; -1 without a dispatcher.
int sim_view_registered(int id) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) return -1;
    pthread_mutex_lock(&vd->lock); const int registered = (id >= 0 && id < 8 && vd->views[id] != NULL) ? 1 : 0; pthread_mutex_unlock(&vd->lock);
    return registered;
}
void sim_inject_key(int key, int type) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) SIM_FAIL("inject without a dispatcher");
    pthread_mutex_lock(&vd->lock);
    if(vd->qn < MAX_EVENTS) { vd->q[vd->qn].e.key = (InputKey)key; vd->q[vd->qn].e.type = (InputType)type; vd->qn++; }
    pthread_cond_signal(&vd->cv);
    pthread_mutex_unlock(&vd->lock);
}
// Like a real button: Press ... Short + Release (tap) or Press ... Long ... Repeat* ... Release (hold).
void sim_tap(int key) { sim_inject_key(key, InputTypePress); sim_inject_key(key, InputTypeShort); sim_inject_key(key, InputTypeRelease); }
void sim_hold(int key, int repeats) {
    sim_inject_key(key, InputTypePress); sim_inject_key(key, InputTypeLong);
    for(int i = 0; i < repeats; i++) sim_inject_key(key, InputTypeRepeat);
    sim_inject_key(key, InputTypeRelease);
}
bool sim_get_frame(SimFrame* out) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) return false;
    pthread_mutex_lock(&vd->frame_lock); *out = vd->frame; int n = vd->frames_drawn; pthread_mutex_unlock(&vd->frame_lock);
    return n > 0;
}
static View* view_of(ViewDispatcher* vd, int id) {
    pthread_mutex_lock(&vd->lock); View* v = (id >= 0 && id < 8) ? vd->views[id] : NULL; pthread_mutex_unlock(&vd->lock);
    return v;
}
bool sim_first_frame(int id, SimFrame* out) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) return false;
    const View* v = view_of(vd, id);
    pthread_mutex_lock(&vd->frame_lock);
    const bool drawn = (v != NULL) && (vd->first_of == v);
    if(drawn) *out = vd->first_frame;
    pthread_mutex_unlock(&vd->frame_lock);
    return drawn;
}
int sim_view_commits(int id) {
    ViewDispatcher* vd = g_vd_load(); if(!vd) return -1;
    View* v = view_of(vd, id);
    return (v != NULL) ? __atomic_load_n(&v->commits, __ATOMIC_RELAXED) : -1;
}
int sim_frames_drawn(void) { ViewDispatcher* vd = g_vd_load(); if(!vd) return 0; pthread_mutex_lock(&vd->frame_lock); int n = vd->frames_drawn; pthread_mutex_unlock(&vd->frame_lock); return n; }
bool sim_frame_has(const SimFrame* f, const char* needle) { for(int i = 0; i < f->nstr; i++) if(strstr(f->text[i], needle)) return true; return false; }
bool sim_wait_frame_text(const char* needle, int timeout_ms) {
    uint32_t t = sim_now_ms();
    while(sim_now_ms() - t < (uint32_t)timeout_ms) { SimFrame f; if(sim_get_frame(&f) && sim_frame_has(&f, needle)) return true; furi_delay_ms(20); }
    return false;
}

// As the real one: asks the event loop to end (callable from the dispatcher's own thread, i.e. from a tick or a key handler).
void view_dispatcher_stop(ViewDispatcher* vd) {
    pthread_mutex_lock(&vd->lock); vd->stop = true; pthread_cond_signal(&vd->cv); pthread_mutex_unlock(&vd->lock);
}

// FuriSignalExit, as furi/core/event_loop.c takes it: the loop of the dispatcher ends, no key and no callback of a view comes first.
void sim_close_from_outside(void) { ViewDispatcher* vd = g_vd_load(); if(vd) view_dispatcher_stop(vd); }

void view_dispatcher_run(ViewDispatcher* vd) {
    uint32_t next_tick = sim_now_ms() + vd->tick_period;
    pthread_mutex_lock(&vd->lock);
    vd->running = true; vd->run_thread = pthread_self();
    while(!vd->stop) {
        while(vd->qn > 0 && !vd->stop) {
            InputEvent e = vd->q[0].e;
            memmove(&vd->q[0], &vd->q[1], (size_t)(vd->qn - 1) * sizeof(QEvent)); vd->qn--;
            View* v = vd->current;
            // Input complementarity + ongoing-input view, as in applications/services/gui/view_dispatcher.c
            const uint8_t bit = (uint8_t)(1u << e.key);
            bool deliver = true;
            if(e.type == InputTypePress) vd->ongoing_input |= bit;
            else if(e.type == InputTypeRelease) vd->ongoing_input &= (uint8_t)~bit;
            else if(!(vd->ongoing_input & bit)) deliver = false; // non-complementary: discarded
            if(deliver && e.type == InputTypePress && !(vd->ongoing_input & (uint8_t)~bit)) vd->ongoing_view = v;
            View* release_view = NULL;
            if(deliver && !(v && vd->ongoing_view == v)) {
                if(vd->ongoing_view && e.type == InputTypeRelease) release_view = vd->ongoing_view; // key outlived its view
                v = NULL;
            }
            if(!deliver) v = NULL;
            pthread_mutex_unlock(&vd->lock);
            bool consumed = false;
            if(release_view && release_view->input) release_view->input(&e, release_view->ctx);
            if(v && v->input) consumed = v->input(&e, v->ctx);
            if(!consumed && v && e.key == InputKeyBack && (e.type == InputTypeShort || e.type == InputTypeLong)) {
                uint32_t id = v->prev ? v->prev(v->ctx) : 0xFFFFFFFFU; // VIEW_IGNORE
                if(id != 0xFFFFFFFFU) view_dispatcher_switch_to_view(vd, id);
                else if(vd->nav_cb) { if(!vd->nav_cb(vd->ctx)) { pthread_mutex_lock(&vd->lock); vd->stop = true; continue; } }
            }
            pthread_mutex_lock(&vd->lock);
        }
        if(vd->stop) break;
        uint32_t now = sim_now_ms();
        if((int32_t)(now - next_tick) >= 0) {
            pthread_mutex_unlock(&vd->lock);
            if(vd->tick_cb) vd->tick_cb(vd->ctx);
            next_tick += vd->tick_period;
            pthread_mutex_lock(&vd->lock);
            continue;
        }
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
        long wait_ms = (long)(next_tick - now); if(wait_ms > 20) wait_ms = 20;
        ts.tv_nsec += wait_ms * 1000000L; while(ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; }
        if(vd->qn == 0) pthread_cond_timedwait(&vd->cv, &vd->lock, &ts);
    }
    vd->running = false;
    pthread_cond_broadcast(&vd->cv);
    pthread_mutex_unlock(&vd->lock);
}

// ---- u8g2 PBM/XBM capture helpers are not part of the Flipper's u8g2 copy; never called here ----
uint8_t u8x8_capture_get_pixel_1(uint16_t x, uint16_t y, uint8_t* dest_ptr, uint8_t tile_width) { (void)x; (void)y; (void)dest_ptr; (void)tile_width; return 0; }
uint8_t u8x8_capture_get_pixel_2(uint16_t x, uint16_t y, uint8_t* dest_ptr, uint8_t tile_width) { (void)x; (void)y; (void)dest_ptr; (void)tile_width; return 0; }
void u8x8_capture_write_pbm_pre(uint8_t a, uint8_t b, void (*out)(const char* s)) { (void)a; (void)b; (void)out; }
void u8x8_capture_write_pbm_buffer(uint8_t* buffer, uint8_t a, uint8_t b, uint8_t (*gp)(uint16_t, uint16_t, uint8_t*, uint8_t), void (*out)(const char* s)) { (void)buffer; (void)a; (void)b; (void)gp; (void)out; }
void u8x8_capture_write_xbm_pre(uint8_t a, uint8_t b, void (*out)(const char* s)) { (void)a; (void)b; (void)out; }
void u8x8_capture_write_xbm_buffer(uint8_t* buffer, uint8_t a, uint8_t b, uint8_t (*gp)(uint16_t, uint16_t, uint8_t*, uint8_t), void (*out)(const char* s)) { (void)buffer; (void)a; (void)b; (void)gp; (void)out; }
// kerning lives in u8g2_kerning.c, which this copy of u8g2 does not ship; the app uses *_tr fonts without kerning
uint8_t u8g2_GetKerning(u8g2_t* u8g2, u8g2_kerning_t* kt, uint16_t e1, uint16_t e2) { (void)u8g2; (void)kt; (void)e1; (void)e2; return 0; }
uint8_t u8g2_GetKerningByTable(u8g2_t* u8g2, const uint16_t* kt, uint16_t e1, uint16_t e2) { (void)u8g2; (void)kt; (void)e1; (void)e2; return 0; }
