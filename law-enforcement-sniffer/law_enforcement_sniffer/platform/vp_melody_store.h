/**
 * vp_melody_store.h - the melodies on the card: the folder, the example, the choice of a file and its check
 *
 * Layer: 1 (platform)
 * Main thread only (the start and the keys of the Custom rows), never a lock held while the card is used, never the GUI draw callback
 * or the sound timer. 2.2: MELODY_DIR and its folders, up to MELODY_DEPTH_MAX deep: the Custom File row browses ONE folder at a time
 * (".." first, then its folders, then its .csv files, each group sorted by the bytes of the names, strcmp), OK opens a folder, ".."
 * or Back goes up. No list of a folder is kept: the neighbours of the shown entry and its position are found by one pass over the
 * folder at each key (hundreds of files in many folders cost no RAM, only the time of a pass). The file in use is kept in
 * settings.cfg by its path relative to MELODY_DIR (custom_file=sirens/ro/yelp.csv) and the row opens in its folder.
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

// LEFT (`step` < 0) / RIGHT (`step` > 0) on the Custom File row: the previous / next entry is SHOWN (nothing is applied or kept yet).
// A file is read, checked and heard at once: one cycle of its melody (Custom On or Off; mute, stealth, the volume apply) or, when it is
// not valid, the two low beeps of VpSoundError; a folder and ".." are silent. A new key cuts the sound of the key before. Nothing
// happens at either end of the folder.
void vp_melody_store_step(struct VineApp* app, int32_t step);

// OK on the Custom File row: a folder opens (its first entry after ".." is shown), ".." goes up; a valid shown file becomes the melody
// of the siren (custom_file, Custom On, kept in settings.cfg) and the confirmation beep sounds; the file already in use is played again;
// a file that is not valid (or none) gives the error beep and changes nothing. Returns true when the choice changed.
bool vp_melody_store_apply(struct VineApp* app);

// 2.2: Back on the Custom File row: the folder above the shown one (the row shows the folder it came from). False in sounds/ itself
// (Back then leaves the screen as everywhere else).
bool vp_melody_store_back(struct VineApp* app);

// The selection left the Custom File row (or the screen) while anything but the file in use was shown: the row shows the file in use
// again, in its own folder.
void vp_melody_store_browse_end(struct VineApp* app);

// The folder is looked at again and the chosen file checked again (the Custom switch, Reset Settings): a file copied in or removed
// since is seen.
void vp_melody_store_refresh(struct VineApp* app);
