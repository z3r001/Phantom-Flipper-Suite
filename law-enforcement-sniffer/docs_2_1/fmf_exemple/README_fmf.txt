FMF melodies (Flipper Music Format) for Law Enforcement Sniffer 2.2
===================================================================
Copy a .fmf into sounds/ on the SD card (apps_data/law_enforcement_sniffer/sounds/) exactly as a .csv: Settings -> Custom File
lists both kinds, LEFT / RIGHT play the shown file, OK makes it the siren's melody. A file that is not valid IS listed too: it gives
two low beeps when shown and OK does not keep it (the log says why).

The file is the one of the Flipper Music Player (so its songs work here too):
  Filetype: Flipper Music Format
  Version: 0
  BPM: 120          beats per minute (1..999)
  Duration: 4       length of a note without its own (4 = quarter), 1..128
  Octave: 5         octave of a note without its own, 0..16
  Notes: 4A, 8D#., 4P     [length][A-G or P=pause][# or _][octave][dots], separated by commas

Added by this app (the Music Player ignores them): repeat_count: 1..10 and pause_between_cycles_ms: 0..5000.

Limits of the app:
  - a note (or a pause) lasts at most 5 seconds, is rounded to 10 ms and sounds between 100 and 5000 Hz; one outside is refused;
  - one note = one step, at most 96 steps; the whole sound at most 10 seconds;
  - a LONGER song is NOT refused: it is played up to 10 seconds / 96 steps and cut there (the log says after how many notes);
    repeat_count is then 1. Only the notes before the cut are read, so the cut part may even hold errors;
  - a .fmf bigger than 2048 bytes is read in part (its first 2048 bytes), a .csv bigger than that is refused;
  - two equal notes in a row get a 10 ms silence taken from the first one so they are heard as two;
  - keys may be in any order and case, "#" starts a comment, other keys are ignored (a misspelled key is just ignored too).

Examples here: fmf_scale_c_major, fmf_alarm_dotted, fmf_two_tone_siren, fmf_long_cut_demo (32 notes = 16 s: cut at 10 s).
