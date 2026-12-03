/* 2.0: the language packs (core/vp_lang_pack.c) and the texts the screens take from them (core/vp_lang.c). Included by test_pure.c. */

static VpLangPack* langpack_make(const char* file) {
    const size_t n = strlen(file);
    VpLangPack* pack = malloc(vp_lang_pack_bytes(n));
    pack->length = n;
    memcpy(pack->text, file, n + 1U);
    return pack;
}

static void test_langpack(void) {
    /* every key: unique, snake case, and found again by the parser */
    for(int a = 0; a < (int)VpStrCount; a++) {
        const char* key = vp_lang_pack_key((VpStr)a);
        CHECK(key != NULL && key[0] != '\0');
        for(const char* p = key; key && *p; p++) CHECK((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_');
        for(int b = a + 1; b < (int)VpStrCount; b++) CHECK(strcmp(key, vp_lang_pack_key((VpStr)b)) != 0);
    }
    for(int a = 0; a < (int)VpStrCount; a++) {   /* 2.0: the program knows the keys by their hashes: each the hash of its name, no two alike */
        const char* key = vp_lang_pack_key((VpStr)a);
        CHECK(vp_lang_pack_key_hash((VpStr)a) == vp_lang_pack_hash(key, strlen(key)));
        for(int b = a + 1; b < (int)VpStrCount; b++) CHECK(vp_lang_pack_key_hash((VpStr)a) != vp_lang_pack_key_hash((VpStr)b));
    }
    CHECK(vp_lang_pack_key_hash(VpStrCount) == 0U);
    CHECK(vp_lang_pack_key(VpStrCount) == NULL && !strcmp(vp_lang_pack_key(VpStrRowMode), "row_mode") && !strcmp(vp_lang_pack_key(VpStrGpsNote), "gps_note"));

    /* a pack: texts taken in place, comments and empty lines ignored, CR LF accepted, the rules counted */
    VpLangPack* p = langpack_make("VPT1\r\n# Deutsch\n\nrow_mode=Modus\r\nrow_gps=GPS\nrow_mute=Stumm\nrow_mute=Leise\nnot_a_key=x\nrow_noise_dl= Eigenes\n"
                                  "row_stealth=\nrow_debug=Debug\x01\nno equals sign\nsettings_title=EINSTELLUNGEN");
    VpLangPackParse r = vp_lang_pack_parse(p, VpLanguageDe);
    CHECK(r.header_ok && r.accepted == 4U && r.duplicate == 1U && r.unknown == 1U && r.invalid == 4U);
    CHECK(!strcmp(vp_lang_pack_text(p, VpLanguageDe, VpStrRowMode), "Modus") && !strcmp(vp_lang_pack_text(p, VpLanguageDe, VpStrRowMute), "Stumm"));
    CHECK(!strcmp(vp_lang_pack_text(p, VpLanguageDe, VpStrSettingsTitle), "EINSTELLUNGEN"));   /* the last line has no end */
    CHECK(vp_lang_pack_text(p, VpLanguageDe, VpStrRowNoiseDl) == NULL && vp_lang_pack_text(p, VpLanguageDe, VpStrRowStealth) == NULL);
    CHECK(vp_lang_pack_text(p, VpLanguageFr, VpStrRowMode) == NULL && vp_lang_pack_text(NULL, VpLanguageDe, VpStrRowMode) == NULL);
    CHECK(vp_lang_pack_text(p, VpLanguageDe, VpStrCount) == NULL);
    /* the screens: the pack's text for its language, English for what it does not give and for every other language */
    vp_lang_use_pack(p);
    CHECK(!strcmp(vp_str(VpLanguageDe, VpStrRowMode), "Modus") && vp_str(VpLanguageDe, VpStrRowNoiseDl) == vp_str(VpLanguageEn, VpStrRowNoiseDl));
    CHECK(vp_str(VpLanguageFr, VpStrRowMode) == vp_str(VpLanguageEn, VpStrRowMode) && strcmp(vp_str(VpLanguageRo, VpStrRowMode), "Modus") != 0);
    CHECK(!strcmp(vp_settings_label(SettingsItemMode, VpLanguageDe), "Modus"));
    vp_lang_use_pack(NULL);
    CHECK(vp_str(VpLanguageDe, VpStrRowMode) == vp_str(VpLanguageEn, VpStrRowMode));
    free(p);
    /* not a pack: no magic line, another magic, an empty file: nothing is taken */
    static const char* const bad[] = {"row_mode=Modus\n", "VPT2\nrow_mode=Modus\n", "", "VPT1x\nrow_mode=M\n", "\nVPT1\nrow_mode=M\n"};
    for(size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        p = langpack_make(bad[i]);
        r = vp_lang_pack_parse(p, VpLanguageDe);
        CHECK(!r.header_ok && r.accepted == 0U && vp_lang_pack_text(p, VpLanguageDe, VpStrRowMode) == NULL);
        free(p);
    }
    /* the longest text, one more, every key once: the bound and the whole table */
    {   char file[LANG_PACK_FILE_MAX + 64]; size_t at = (size_t)snprintf(file, sizeof file, "VPT1\nrow_mode=");
        memset(&file[at], 'x', LANG_PACK_VALUE_MAX); at += LANG_PACK_VALUE_MAX;
        at += (size_t)snprintf(&file[at], sizeof file - at, "\nrow_mute="); memset(&file[at], 'y', LANG_PACK_VALUE_MAX + 1U); at += LANG_PACK_VALUE_MAX + 1U; file[at] = 0;
        p = langpack_make(file); r = vp_lang_pack_parse(p, VpLanguageIt);
        CHECK(r.accepted == 1U && r.invalid == 1U && strlen(vp_lang_pack_text(p, VpLanguageIt, VpStrRowMode)) == LANG_PACK_VALUE_MAX); free(p); }
    {   char file[LANG_PACK_FILE_MAX]; size_t at = (size_t)snprintf(file, sizeof file, "VPT1\n");
        for(int a = 0; a < (int)VpStrCount; a++) at += (size_t)snprintf(&file[at], sizeof file - at, "%s=T%d\n", vp_lang_pack_key((VpStr)a), a);
        CHECK(at < LANG_PACK_FILE_MAX);
        p = langpack_make(file); r = vp_lang_pack_parse(p, VpLanguageSv);
        CHECK(r.header_ok && r.accepted == (uint32_t)VpStrCount && r.unknown == 0U && r.invalid == 0U);
        for(int a = 0; a < (int)VpStrCount; a++) { char want[16]; snprintf(want, sizeof want, "T%d", a); CHECK(!strcmp(vp_lang_pack_text(p, VpLanguageSv, (VpStr)a), want)); }
        free(p); }
    /* random bytes never crash the parser and never give a text that breaks the rules */
    for(int it = 0; it < 3000; it++) {
        char file[600]; const size_t n = rnd() % 590U;
        static const char alphabet[] = "VPT1\n\r=#row_mode_gpsettings x\x01\xFF";
        for(size_t k = 0; k < n; k++) file[k] = (it % 4 == 0) ? (char)(rnd() & 0xFFU) : alphabet[rnd() % (sizeof alphabet - 1U)];
        file[n] = 0;
        if(it % 2 == 0 && n > 5U) memcpy(file, "VPT1\n", 5U);
        p = langpack_make(file); (void)vp_lang_pack_parse(p, VpLanguageNo);
        for(int a = 0; a < (int)VpStrCount; a++) {
            const char* t = vp_lang_pack_text(p, VpLanguageNo, (VpStr)a);
            if(t) { const size_t l = strlen(t); CHECK(l >= 1U && l <= LANG_PACK_VALUE_MAX && t[0] != ' ' && t[l - 1U] != ' ');
                    for(size_t k = 0; k < l; k++) CHECK(t[k] >= 0x20 && t[k] <= 0x7E); }
        }
        free(p);
    }
}
