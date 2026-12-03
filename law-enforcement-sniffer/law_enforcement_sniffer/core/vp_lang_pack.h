/**
 * vp_lang_pack.h - the screens in the twelve languages that are not built into the program (2.0): one pack on the heap
 *
 * Layer: 0 (core, pure)
 * English and Romanian are in the program (core/vp_lang.c). Danish, German, Spanish, Finnish, French, Hungarian, Italian, Dutch,
 * Norwegian, Polish, Portuguese and Swedish each have a pack in the assets of the .fap (assets/lang/<token>.lng, unpacked by the
 * firmware to /ext/apps_assets/law_enforcement_sniffer/): only the pack of the language in use is read into the heap
 * (platform/vp_lang_store.c), so eleven of them cost no RAM at all.
 *
 * The file is 7-bit ASCII text (the fonts of the Flipper hold ASCII only: every letter is written the way its language
 * transliterates it, "ae" for the German a-umlaut, "a" for the Swedish one):
 *   VPT1                          the first line
 *   # a comment                   ignored, as are empty lines
 *   row_mode=Modus                a key of core/vp_lang.c (the name of its VpStr in snake case) and its text
 * A text is 1 .. LANG_PACK_VALUE_MAX printable characters, no blank at either end. An unknown key, a key given twice (the first
 * stays), a text that breaks a rule are skipped and counted (a key is matched by its 16-bit hash: the names of the keys are
 * not in the program; tests/check_source_contracts.py checks every key of every pack by its name); a text the pack does not give is the English one. The pack is
 * parsed in place: the texts are cut out of the file's own bytes (no copy).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_lang.h"

#define LANG_PACK_MAGIC_LINE "VPT1"
#define LANG_PACK_FILE_MAX   8192U // the largest pack that is read (an English pack is about 3 KB)
#define LANG_PACK_VALUE_MAX  120U // the longest text (the disclaimer of the About accordion)

typedef struct VpLangPack {
    VpLanguage language;
    uint16_t offset[VpStrCount]; // 1 + where the text of each VpStr begins in `text`; 0 = not in the pack (English)
    size_t length; // the bytes of the file in `text`
    char text[]; // the file, then its NUL; parsed in place
} VpLangPack;

typedef struct {
    bool header_ok;
    uint32_t accepted;
    uint32_t unknown; // a key that is no VpStr
    uint32_t duplicate;
    uint32_t invalid; // no "=", an empty or too long text, a character that is not printable ASCII, a blank at an end
} VpLangPackParse;

// The bytes of a pack whose file has `file_length` bytes (the block platform/vp_lang_store.c allocates).
size_t vp_lang_pack_bytes(size_t file_length);

// Parses the `pack->length` bytes of `pack->text` (pack->text[pack->length] must be '\0') in place for `language`.
VpLangPackParse vp_lang_pack_parse(VpLangPack* pack, VpLanguage language);

// The text of `id` in the pack, NULL when the pack is NULL, is another language's, or does not give it.
const char* vp_lang_pack_text(const VpLangPack* pack, VpLanguage language, VpStr id);

// The 16-bit hash a key is known by (FNV-1a of its characters, folded).
uint16_t vp_lang_pack_hash(const char* key, size_t length);
#ifdef VP_HOST_TESTS
// Host tests only (2.0: not in the image): the hash of the key of `id` (0 out of range), the key of `id` in a pack file
// ("row_mode", NULL out of range).
uint16_t vp_lang_pack_key_hash(VpStr id);
const char* vp_lang_pack_key(VpStr id);
#endif
