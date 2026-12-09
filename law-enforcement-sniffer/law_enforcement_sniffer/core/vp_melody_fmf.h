/**
 * vp_melody_fmf.h - the Flipper Music Format (.fmf) read into the same melody table as a .csv (2.2)
 *
 * Layer: 0 (core, pure)
 * A .fmf is the text file of the firmware's Music Player (lib/music_worker, music_worker_load_fmf_from_file), so the files of that
 * player work here as they are:
 *   Filetype: Flipper Music Format
 *   Version: 0
 *   BPM: 120                    beats (quarter notes) per minute, 1 .. FMF_BPM_MAX
 *   Duration: 4                 the length of a note without its own (4 = a quarter), 1 .. 128
 *   Octave: 4                   the octave of a note without its own, 0 .. 16
 *   Notes: 8F#., 4E, 16A3, 4P   [length][note A-G or P = pause][# or _][octave][dots] separated by commas
 * The same grammar and arithmetic as the firmware (a note's length = 240000 ms / BPM / length, +50 % per dot), kept in integers.
 * Added here, and invisible to the Music Player (it reads the keys it knows): repeat_count and pause_between_cycles_ms, as the
 * directives of a .csv (the same limits). Comment lines ("#") and unknown keys are ignored, keys are read in any case and any order, a
 * byte order mark and CRLF are accepted; the first occurrence of a key counts (as in the firmware).
 * What the piezo and the alert need, and what a .csv has too: every note is one step at 100 % of the Siren Volume; a note outside
 * MELODY_FREQ_MIN_HZ .. MAX is refused (a Flipper plays it, the speaker here would not be heard or would be clipped); a length is
 * rounded to the nearest SIREN_FRAME_MS (at least one frame); two equal notes in a row are told apart by a SIREN_FRAME_MS pause taken
 * from the first (the firmware restarts its speaker between notes).
 * A song is long (a Music Player file is 20 s and more), an alert is not: unlike a .csv, a .fmf that would pass MELODY_TOTAL_MAX_MS or
 * MELODY_STEPS_MAX plays up to the last whole note that fits, once (the result says how many notes in `cut_at`). The notes after the cut
 * are not read, so they are not checked either. A file longer than MELODY_FILE_MAX is read in part (`truncated`): the note that the
 * end of the part cut in two is dropped. Everything else that is wrong is refused whole, as in a .csv.
 */
#pragma once

#include "core/vp_melody.h"

#define FMF_BPM_MAX 999U

// Parses a .fmf image into `out` (as vp_melody_parse does for a .csv): on an error `out` holds no step and the result names the line.
// `truncated`: the image is only the first MELODY_FILE_MAX bytes of a larger file.
VpMelodyParse vp_melody_parse_fmf(const char* text, size_t len, bool truncated, VpMelody* out);
