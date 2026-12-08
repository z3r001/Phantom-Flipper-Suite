/**
 * vp_melody.h - the custom melody: a .csv of tones parsed into a fixed table, and the sound of a moment as a pure function of time
 *
 * Layer: 0 (core, pure)
 * The owner copies a .csv into MELODY_DIR (core/vp_config.h); with Settings -> Custom On the siren and its preview play it instead of
 * the built-in whoops (platform/vp_sound.c). The file is read and checked by the main thread (platform/vp_melody_store.c) into a
 * melody of its own; only a melody that passed every check is handed to the sound timer, which never touches the card.
 *
 * The file (ASCII, lines ending in LF or CRLF):
 *   # repeat_count=2                 optional directives, before the header only: comment lines of the form "# key=value"
 *   # pause_between_cycles_ms=200
 *   freq_hz,freq_end_hz,duration_ms,volume_pct      the header, exactly so, exactly once
 *   1200,1200,120,70                 one step per line: a fixed tone (start = end) ...
 *   1500,1900,180,85                 ... a glide (start != end), interpolated over the step ...
 *   0,0,100,0                        ... or a pause (both frequencies 0)
 * Blank lines and other comments ("#", not shaped like a directive) are ignored anywhere. Numbers are plain decimal digits (no sign,
 * no point, no blank); a row has exactly four of them. Anything else stops the parse with an error and its line: nothing of a file
 * that failed is ever played.
 * The limits (each a reason in the comment of its #define): the size of the file, the steps, the frequencies (the speaker HAL),
 * a step's duration (a multiple of the sound timer's frame), the repeats, the pause between them and the length of the whole sound.
 * The frame of a moment: the step of that moment; within a glide the frequency moves every SIREN_STEP_MS (as the built-in glide:
 * fewer restarts of the speaker's PWM), from the start frequency at the first ms to at most the end frequency; the volume is
 * volume_pct of the volume of the Siren Volume row (Low / Mid / High), 0 for Off.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_config.h"
#include "core/vp_siren.h"

// The largest file that is read: 64 rows of the longest step ("5000,5000,5000,100\r\n", 20 bytes) are 1280 bytes; the rest leaves room
// for the header, the directives and comments. It is a heap block of the main thread only while a file is read.
#define MELODY_FILE_MAX     2048U
// The steps of one cycle: 64 x 10 bytes is the whole table (a melody is one heap block of about 650 bytes while Custom is On).
#define MELODY_STEPS_MAX    64U
// A tone: the speaker HAL (targets/f7/furi_hal/furi_hal_speaker.c) divides 64 MHz / 500 = 128 kHz by the frequency into a 16-bit
// autoreload clamped to 2 .. 65535 (about 2 Hz .. 42.6 kHz are accepted). Below 100 Hz the piezo gives next to nothing; above
// 5 kHz the autoreload is under 25, the pitch is off by more than 2 % and the HAL clips the volume to half the period.
#define MELODY_FREQ_MIN_HZ  100U
#define MELODY_FREQ_MAX_HZ  5000U
// A step lasts whole frames of the sound timer (SIREN_FRAME_MS): what is written is what plays, to the frame.
#define MELODY_STEP_MIN_MS  SIREN_FRAME_MS
#define MELODY_STEP_MAX_MS  5000U
#define MELODY_VOLUME_MAX   100U
// The whole sound: every cycle, the pauses between them. An alert that sounds longer than this hides the next alert's start and keeps
// the speaker from every other program; the built-in siren lasts ALERT_SEQUENCE_MS.
#define MELODY_TOTAL_MAX_MS 10000U
#define MELODY_REPEAT_MAX   10U
#define MELODY_PAUSE_MAX_MS 5000U
// A file name, the extension and the NUL included (the room of the settings note under the Custom File row: 3 lines of 100 px).
// A folder name of sounds/ has the same room.
#define MELODY_NAME_CHARS   32U
// 2.2: the folders of sounds/: a melody may lie up to MELODY_DEPTH_MAX folders deep; custom_file keeps its path relative to MELODY_DIR
// ("sirens/ro/yelp.csv"), the NUL included. A deeper folder or a longer path is not listed.
#define MELODY_DEPTH_MAX    3U
#define MELODY_PATH_CHARS   96U
// The files the Custom File row counts: more are reachable with LEFT / RIGHT, the row shows "99+".
#define MELODY_FILES_MAX    99U

#define MELODY_HEADER "freq_hz,freq_end_hz,duration_ms,volume_pct"

_Static_assert(MELODY_TOTAL_MAX_MS <= UINT16_MAX, "The times of a melody are kept in 16 bits");
_Static_assert((MELODY_STEP_MAX_MS % SIREN_FRAME_MS) == 0U && (MELODY_PAUSE_MAX_MS % SIREN_FRAME_MS) == 0U, "Whole frames");
_Static_assert(MELODY_FREQ_MAX_HZ <= UINT16_MAX && MELODY_STEP_MAX_MS <= MELODY_TOTAL_MAX_MS, "A step fits its fields");
_Static_assert(MELODY_FILES_MAX <= UINT8_MAX, "The count of the files is a value count of a settings row");
_Static_assert(MELODY_PATH_CHARS > MELODY_NAME_CHARS, "A path holds at least a name");

typedef struct {
    uint16_t freq_hz; // 0 = a pause (then freq_end_hz is 0 too)
    uint16_t freq_end_hz;
    uint16_t duration_ms;
    uint16_t end_ms; // the end of the step within the cycle (the sum of the durations up to it): the frame finds its step by halves
    uint8_t volume_pct; // 0 .. 100 of the Siren Volume level
} VpMelodyStep;

typedef struct {
    uint16_t steps; // 1 .. MELODY_STEPS_MAX once parsed (0: nothing to play)
    uint16_t cycle_ms; // the sum of the durations
    uint16_t pause_ms; // between two cycles
    uint16_t total_ms; // repeat x cycle + (repeat - 1) x pause
    uint8_t repeat; // the cycles played by an alert (the preview plays one)
    VpMelodyStep step[MELODY_STEPS_MAX];
} VpMelody;

typedef enum {
    MelodyOk = 0,
    MelodyErrEmpty, // no byte at all
    MelodyErrTooBig, // more than MELODY_FILE_MAX bytes
    MelodyErrNotAscii, // a byte outside printable ASCII (a BOM, a NUL, a lone CR, UTF-8)
    MelodyErrDirective, // an unknown directive, a bad value, a directive after the header
    MelodyErrDuplicate, // a directive or the header given twice
    MelodyErrHeader, // a row before the header, or a header that is not exactly MELODY_HEADER
    MelodyErrRow, // not four plain decimal numbers
    MelodyErrFrequency, // a tone out of MELODY_FREQ_MIN_HZ .. MAX, or a pause with one frequency not 0
    MelodyErrDuration, // out of MELODY_STEP_MIN_MS .. MAX or not whole frames
    MelodyErrVolume, // above MELODY_VOLUME_MAX
    MelodyErrSteps, // more than MELODY_STEPS_MAX steps
    MelodyErrNoSteps, // a header and no step
    MelodyErrTooLong, // the whole sound is longer than MELODY_TOTAL_MAX_MS
    MelodyErrCount,
} VpMelodyError;

typedef struct {
    VpMelodyError error;
    uint32_t line; // the line of the error (1-based), 0 when it is about the whole file
} VpMelodyParse;

// 2.2: what the Custom File row shows in the folder it browses: "..", the parent (first, in every folder but sounds/ itself), then the
// subfolders, then the .csv files, each group in the byte order of the names (strcmp).
typedef enum {
    MelodyEntryNone = 0, // an empty folder
    MelodyEntryUp, // ".." : OK (or Back) goes up one folder
    MelodyEntryFolder, // a subfolder: OK opens it
    MelodyEntryFile, // a .csv: LEFT / RIGHT play it, OK makes it the siren's melody
} VpMelodyEntry;

// What the Custom rows of the settings show (a copy in the shared state, under state_lock, and in the settings view's values).
// The Custom File row SHOWS an entry of a folder and the siren USES one file: LEFT / RIGHT move the shown entry (a file is auditioned),
// OK opens a folder or makes the shown file the one in use. They differ only while the owner browses (`browsing`); leaving the row
// shows the one in use again (in its own folder). 2.2: the folder shown and the path of the file in use are kept next to this copy in
// the shared state (VineApp.melody_dir, melody_active), not in it: the copy stays small on the stacks of the settings view.
typedef struct {
    bool on; // Custom is On (sound_type=custom)
    bool valid; // the SHOWN entry is a file that was read and passed every check
    bool active_valid; // the file in use passed every check: it is the melody of the siren while `on`
    bool more; // more than MELODY_FILES_MAX entries: the count shows "99+"
    bool has_prev; // an entry sorts before the shown one (LEFT can move)
    bool has_next; // an entry sorts after it (RIGHT can move)
    uint8_t rank; // the position of the shown entry in its folder, 0-based (at most MELODY_FILES_MAX - 1 shown)
    uint8_t count; // the entries counted (0 = none), at most MELODY_FILES_MAX
    uint8_t kind; // VpMelodyEntry of the shown entry
    bool browsing; // anything but the file in use is shown (another file, a folder, "..", another folder)
    bool in_folder; // the folder shown is not sounds/ itself (".." is in it, Back goes up)
    char name[MELODY_NAME_CHARS]; // the shown entry: a file, a folder or ".." ("" when the folder is empty)
} VpMelodyChoice;

// Parses a file image into `out`. On an error `out` holds no step (steps = 0: it plays nothing) and the result names the line.
VpMelodyParse vp_melody_parse(const char* text, size_t len, VpMelody* out);

// A short English name of an error, for the log ("bad row").
const char* vp_melody_error_name(VpMelodyError error);

// True when `name` (`len` bytes, no NUL needed) may be a melody file: 5 .. MELODY_NAME_CHARS - 1 characters of A-Z a-z 0-9 _ - . , and
// (2.2) inner spaces, ending in ".csv" (any case), not starting with "." and without "..": nothing outside MELODY_DIR can be named.
bool vp_melody_name_ok(const char* name, size_t len);
// 2.2: true when `name` may be a folder of sounds/: 1 .. MELODY_NAME_CHARS - 1 characters of the same set, not starting with ".", no "..".
bool vp_melody_dir_ok(const char* name, size_t len);
// 2.2: true when `path` is a melody relative to MELODY_DIR: at most MELODY_DEPTH_MAX folders that vp_melody_dir_ok accepts, then a
// name that vp_melody_name_ok accepts, joined by single "/" (none at either end), shorter than MELODY_PATH_CHARS.
bool vp_melody_path_ok(const char* path, size_t len);
// 2.2: the length of the folder part of a path ("a/b/x.csv" -> 3, the length of "a/b"; 0 for a name in sounds/ itself).
size_t vp_melody_path_dir_len(const char* path, size_t len);
// 2.2: `dir` and `name` joined ("a" + "x.csv" -> "a/x.csv", "" + "x.csv" -> "x.csv") into `out`; false when it does not fit `cap`.
bool vp_melody_join(const char* dir, const char* name, char* out, size_t cap);
// The length of a name kept in a MELODY_NAME_CHARS array: MELODY_NAME_CHARS when the array holds no NUL (never a valid name).
size_t vp_melody_name_len(const char* name);
// 2.2: the same for a path kept in a MELODY_PATH_CHARS array.
size_t vp_melody_path_len(const char* path);

// The sound `t_ms` after the start: the frame (silent in a pause, at volume 0, past the end) and false once `t_ms` is past the end.
// `preview`: one cycle (the Siren Volume row and the Custom rows), otherwise every cycle with the pauses between them.
bool vp_melody_frame(const VpMelody* melody, uint32_t t_ms, SirenLevel level, bool preview, SirenFrame* out);
