/**
 * vp_about.h - the content of the About accordion (the last row of the settings since 2.2, "By Ciocanul lui Calin")
 *
 * Layer: 0 (core, pure)
 * 2.0: the About screen of 1.x is gone; its content lies under its row of the settings (the last one) while that row is open (the
 * accordion, core/vp_settings_nav.h). In this order:
 *   - the disclaimer the owner asked for at the top: "Disclaimer: Works best with an external dev board and external antenna."
 *     (core/vp_lang.c, in the language of the screens);
 *   - the facts of this build and of this Flipper, read when the accordion opens (VpSysInfo, platform/vp_sysinfo.c): the version
 *     with its build stamp, the build in words, the size of the .fap on the card, the heap (free, total, the lowest free since
 *     the Flipper started), the firmware and its API, the radio that measures;
 *   - the author: name, e-mail, website, a short biography, the status line, the quotation.
 * Every string of the author is here, with the real Romanian spelling: the strings are UTF-8 in the program. This file is 7-bit
 * ASCII: every Romanian letter and typographic quote is written as a C universal character name (\u0103 = a-breve, \u00EE =
 * i-circumflex, \u0219 = s-comma, \u021B = t-comma, \u201E / \u201D / \u201C = the quotes), which the compiler turns into the
 * same UTF-8 bytes. An editor, a viewer or an archive tool that does not read UTF-8 cannot damage these texts;
 * tests/check_source_contracts.py keeps both About sources ASCII. The plain reading of each text is in the comment above it. 2.0:
 * the author's page is Romanian in every language (the owner's choice: the English page is gone from the sources and the image).
 * The fonts of the Flipper hold ASCII only: vp_about_accordion_text() folds every text (core/vp_text.c: a-breve -> a, s-comma
 * -> s, the quotes -> '"'), so the screen gets ASCII and nothing is lost.
 *
 * A contact line whose value is empty is not shown (nothing is invented): ABOUT_EMAIL, ABOUT_SITE and ABOUT_AUTHOR_NAME can
 * be redefined on the compiler command line, an empty value hides the line.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/vp_cc1101.h"
#include "core/vp_lang.h"

#ifndef ABOUT_AUTHOR_NAME
// Calin Catalin Alexandru (with a-breve in Calin and twice in Catalin)
#define ABOUT_AUTHOR_NAME "C\u0103lin C\u0103t\u0103lin Alexandru"
#endif
#ifndef ABOUT_EMAIL
#define ABOUT_EMAIL "c4talin@gmail.com"
#endif
#ifndef ABOUT_SITE
#define ABOUT_SITE "tulceni.ro"
#endif

// The brand, Ciocanul lui Calin, is the label of the accordion's row ("De / By Ciocanul lui Calin", core/vp_lang.c), not a block of it.
#define ABOUT_EMAIL_PREFIX    "E-mail: "
#define ABOUT_SITE_PREFIX     "Web: "
#define ABOUT_BIO_HEADING     "DESPRE MINE"
// Arhitect de sisteme, programator autodidact si specialist in retelistica, securitate IT si spectrul RF. 20+ ani de
// experienta pe cod curat (C, C++, Python, PHP, JS) si solutii autonome. Ma intereseaza exclusiv arhitectura din fundal si
// mecanismele ascunse, nu interfetele grafice. (with s-comma, i-circumflex, t-comma and a-breve where Romanian has them)
#define ABOUT_BIO                                                                                                      \
    "Arhitect de sisteme, programator autodidact \u0219i specialist \u00EEn re\u021Belistic\u0103, securitate IT \u0219i " \
    "spectrul RF. 20+ ani de experien\u021B\u0103 pe cod curat (C, C++, Python, PHP, JS) \u0219i solu\u021Bii autonome. "  \
    "M\u0103 intereseaz\u0103 exclusiv arhitectura din fundal \u0219i mecanismele ascunse, nu interfe\u021Bele grafice."
#define ABOUT_STATUS_HEADING  "STATUS"
// Single. Caut o prietena (sau prietene) pentru o relatie relaxata de prietenie cu beneficii.
#define ABOUT_STATUS          "Single. Caut o prieten\u0103 (sau prietene) pentru o rela\u021Bie relaxat\u0103 de prietenie cu beneficii."
// A Romanian rendering of the opening sentence of chapter I of Sun Tzu's "The Art of War" ("All warfare is based
// on deception"). It is an adaptation, not a quotation from a particular published Romanian edition.
// "Toate razboaiele se bazeaza pe inselaciune." between the Romanian quotes (low-9 opening, right double closing)
#define ABOUT_QUOTE           "\u201EToate r\u0103zboaiele se bazeaz\u0103 pe \u00EEn\u0219el\u0103ciune.\u201D"
// Sun Tzu, Arta razboiului, cap. I (adaptare)
#define ABOUT_QUOTE_SOURCE    "Sun Tzu, Arta r\u0103zboiului, cap. I (adaptare)"

typedef enum {
    AboutBlockContact = 0, // one short line (a fact, a contact): wrapped like the others when it is wider than the screen
    AboutBlockRule, // a horizontal rule between two groups (no text)
    AboutBlockHeading, // a section heading, drawn inverted
    AboutBlockBody, // a paragraph, wrapped over as many lines as it needs
    AboutBlockQuote,
    AboutBlockSource,
    AboutBlockKindCount,
} AboutBlockKind;

// The facts of this Flipper that the accordion shows, read when it opens (platform/vp_sysinfo.c). A value of 0 (an empty
// firmware name) was not given by the Flipper: the accordion says "unknown" for it, it never invents one.
typedef struct {
    uint32_t heap_free; // bytes free now
    uint32_t heap_min_free; // the fewest bytes that were free since the Flipper started
    uint32_t heap_total; // bytes of the whole heap
    uint32_t fap_size; // bytes of this .fap on the card
    uint16_t api_major; // the firmware's API version (87.1 for Momentum mntm-012)
    uint16_t api_minor;
    char firmware[24]; // the firmware's version name ("mntm-012"), ASCII
    VpRadioSource radio; // the radio that measures
    uint8_t ext_chip_version; // the VERSION register of the external CC1101 while it measures (0x14 / 0x04)
} VpSysInfo;

#define ABOUT_ACCORDION_MAX_BLOCKS 24U // the accordion has 19 blocks
#define ABOUT_ACCORDION_TEXT_MAX   1536U // the folded text of all of them (about 1 KB, the longest language)

// The content of the open accordion: the folded (ASCII) texts one after the other, each with its NUL.
typedef struct {
    char text[ABOUT_ACCORDION_TEXT_MAX];
    uint16_t start[ABOUT_ACCORDION_MAX_BLOCKS]; // where the text of each block begins in `text`
    uint8_t kind[ABOUT_ACCORDION_MAX_BLOCKS]; // its AboutBlockKind
    uint8_t count;
} AboutAccordionText;

// Builds the accordion in `language` (see the order above): `version` is the release with its stamp (APP_VERSION_FULL), `stamp`
// the build stamp (APP_BUILD_STAMP, said in words by vp_lang_build_text). A contact whose value is empty is left out; a block
// that does not fit in `out->text` any more is left out with everything after it (never cut in the middle). Returns how many
// blocks `out` holds.
size_t vp_about_accordion_text(
    VpLanguage language, const VpSysInfo* info, const char* version, const char* stamp, AboutAccordionText* out);

// "136.4 KB" (1 KB = 1024 B, one decimal, rounded) with the decimal mark of `language` ("136,4 KB" in Romanian) into `out`.
const char* vp_about_kilobytes(VpLanguage language, uint32_t bytes, char* out, size_t cap);
