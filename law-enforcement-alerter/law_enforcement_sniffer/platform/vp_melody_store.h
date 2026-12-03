/**
 * vp_melody_store.h - the melodies on the card: the folder, the example, the choice of a file and its check
 *
 * Layer: 1 (platform)
 * Main thread only (the start and the keys of the Custom rows), never a lock held while the card is used, never the GUI draw callback
 * or the sound timer. The folder is MELODY_DIR and nothing else: the names are base names that vp_melody_name_ok() accepts, sorted by
 * their bytes (strcmp), which is the order of LEFT / RIGHT at every start. No list of the folder is kept: the neighbours of the
 * chosen file and its position are found by one pass over the folder at each key (a folder of any size costs no RAM).
 * A file is read into a heap buffer (MELODY_FILE_MAX) and parsed into a melody of its own (core/vp_melody.c); both blocks are taken
 * only when the heap leaves HEAP_RESERVE_BYTES after them (vp_heap_allows). A melody that passed every check is handed to the sound
 * (vp_sound_set_melody) while Custom is On; a file that is missing, too large, unreadable or wrong leaves the built-in siren, says so
 * on the Custom File row and writes ONE line to the log (per check, never per frame).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

struct VineApp;

// The start (after vp_sound_init, before the settings are shown): MELODY_DIR is made when it is missing, the example
// MELODY_EXAMPLE_NAME is written when the folder holds no .csv (never over a file), the file of settings.cfg (or the first one) is
// chosen and checked.
void vp_melody_store_init(struct VineApp* app);

// LEFT (`step` < 0) / RIGHT (`step` > 0) on the Custom File row: the previous / next file is SHOWN (nothing is applied or kept yet),
// read and checked, and heard at once: one cycle of its melody (Custom On or Off; mute, stealth, the volume apply) or, when it is not
// valid, the two low beeps of VpSoundError. A new key cuts the sound of the key before. Nothing happens at either end of the folder.
void vp_melody_store_step(struct VineApp* app, int32_t step);

// OK on the Custom File row: a valid shown file becomes the melody of the siren (custom_file, Custom On, kept in settings.cfg) and
// the confirmation beep sounds; the file already in use is played again; a file that is not valid (or none) gives the error beep and
// changes nothing. Returns true when the choice changed.
bool vp_melody_store_apply(struct VineApp* app);

// The selection left the Custom File row (or the screen) while a file was shown and not applied: the row shows the file in use again.
void vp_melody_store_browse_end(struct VineApp* app);

// The folder is looked at again and the chosen file checked again (the Custom switch, Reset Settings): a file copied in or removed
// since is seen.
void vp_melody_store_refresh(struct VineApp* app);
