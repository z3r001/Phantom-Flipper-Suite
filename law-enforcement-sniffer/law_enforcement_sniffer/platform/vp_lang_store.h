/**
 * vp_lang_store.h - the pack of a language that is not built in, read from the card into the heap while it is in use (2.0)
 *
 * Layer: 1 (platform)
 * The packs are assets of the .fap (assets/lang/<token>.lng): the firmware unpacks them to /ext/apps_assets/law_enforcement_sniffer/
 * when the app is launched, and the app reads them as APP_ASSETS_PATH("lang/<token>.lng"). One block holds the pack (its index and
 * the file, core/vp_lang_pack.h), taken only when the heap can give it (vp_heap_allows). A missing, damaged or empty pack gives
 * NULL: the screens show the English texts, the language stays chosen. Main thread.
 */
#pragma once

#include "core/vp_lang_pack.h"

// The pack of `language` (NULL for Romanian and English, which are built in, and for a pack that cannot be used).
VpLangPack* vp_lang_store_load(VpLanguage language);

// NULL is accepted.
void vp_lang_store_free(VpLangPack* pack);
