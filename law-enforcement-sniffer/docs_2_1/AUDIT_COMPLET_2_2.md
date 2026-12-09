# Audit complet 2.2: întreg codul aplicației (110 fișiere, aproximativ 9.840 de linii de C)

Partea A (§1–§6) este suportul FMF și relaxarea parserului de melodii. Partea B (§7–§10) este restul aplicației.

Data: 2026-12-08. Auditor: Claude (Opus). Codul auditat a fost scris înainte de audit (pe Sonnet), iar remedierile de mai jos se scriu tot pe Sonnet.
Etichete: **[CONFIRMAT]** (cod, execuție sau hartă de linkare), **[NEVERIFICAT]** (are nevoie de un Flipper real).

## 1. Ce s-a auditat

| Zona | Fișiere |
|---|---|
| Parserul FMF (nou) | `core/vp_melody_fmf.c` (265 de linii), `core/vp_melody_fmf.h` |
| Regulile de nume | `core/vp_melody.c` (`name_ends_in`, `vp_melody_name_ok`, `vp_melody_name_is_fmf`), `core/vp_melody.h` |
| Alegerea parserului | `platform/vp_melody_store.c` `melody_read()` |
| Relaxarea CSV 2.2 | `core/vp_melody.c` (`frames_rounded`, directivele-comentariu, reducerea repetărilor), `MELODY_STEPS_MAX` 96 |
| Testele | `tests/test_fmf.inc`, `tests/check_melody_files.py`, scenariile `melody_fmf` și `melody_pack`, `tests/run_mutation_controls.py` |
| Textele afișate | `core/vp_lang.c`, `assets/lang/*.lng` |

**Fluxul datelor:** fișierul de pe card trece prin `melody_read` (thread-ul principal, cel mult `MELODY_FILE_MAX` octeți în heap), apoi prin `vp_melody_parse_fmf` sau `vp_melody_parse`, după extensie. Rezultatul e același `VpMelody` (96 × 10 B). Timer-ul de sunet îl redă cu `vp_melody_frame`, partea pură, comună ambelor formate. **[CONFIRMAT]**

**Formatul de referință:** `lib/music_worker/music_worker.c` din Momentum. Fișierul e citit cu `flipper_format` în mod non-strict: cheile sunt căutate înainte în fișier, iar cheile necunoscute sunt sărite (`flipper_format_stream_seek_to_key`, `strict_mode=false`). Ordinea cheilor pe Flipper este BPM, Duration, Octave, Notes. **[CONFIRMAT]**

## 2. Verificările făcute

| Verificare | Rezultat |
|---|---|
| Fuzzing ASan + UBSan, 3.000.000 de fișiere mutate (307.415 valide, 2.692.585 refuzate). La fiecare fișier valid: 1–96 pași, sumă = `cycle_ms`, `end_ms` crescător, pași de 10–5000 ms multipli de 10, frecvențe 100–5000 Hz, total ≤ 10 s, total = repeat × cycle + pauze. Un fișier refuzat nu lasă niciun pas | **[PASS]**, 0 crash-uri, 0 invarianți încălcați |
| `tests/run_logic_tests.py` | **[PASS]** 1.873.487 verificări, 0 erori |
| Simulator `melody_fmf`, `melody_custom`, `melody_pack`, `melody_folders` | **[PASS]** |
| `check_stack_frames.py` (423 de funcții), contracte, arhitectură, API, analiză statică | **[PASS]** |
| Imaginea din RAM a `.fap`-ului | **[PASS]** 72.859 B din 74.000 B (doar 1.141 B rămași, vezi A2) |
| Fișierele `.fmf` reale din Momentum (`rick.fmf`, `Marble_Machine.fmf`) | **[FAIL funcțional]** amândouă refuzate (vezi A1) |
| Pe Flipper real | **[HARDWARE REQUIRED]** |

## 3. Constatări

| ID | Prioritate | Încredere | Unde | Defect | Impact | Remediere |
|---|---|---|---|---|---|---|
| **A1** | **P1** | CONFIRMAT (execuție) | `vp_melody_fmf.c` `add_step` → `MelodyErrTooLong` / `MelodyErrSteps` | O melodie FMF mai lungă de 10 s sau cu peste 96 de note e refuzată întreagă. Ambele fișiere reale găsite (2/2) sunt refuzate: au 46 de note, cam 18 s. | Suportul FMF nu funcționează cu cântecele reale, care sunt aproape toate mai lungi de 10 s. | Pentru `.fmf`: se taie la ultima notă întreagă care încape în 10 s și în 96 de pași, nu se refuză. Detalii în §4 R1. |
| **A2** | **P2** | CONFIRMAT (harta de linkare) | `vp_melody_fmf.c` `note_hz` și `add_note` (`uint64_t`) | Calculul pe 64 de biți aduce din libgcc `__aeabi_uldivmod`, `__aeabi_ldivmod` și `__udivmoddi4` (0x2BA + 0xA0 + …, aproape 1 KB). În hartă apar ca „included to satisfy reference by vp_melody_fmf.o”. | Imaginea a urcat de la 69.951 la 72.859 B; rămân 1.141 B până la limita de 74.000. | Totul încape în 32 de biți: `bpm × length ≤ 127.872`, `centi ≤ 3.000.000`, `49388 << 13 = 404.586.496 < 2³²`. Detalii în §4 R2. |
| **A3** | **P2** | CONFIRMAT (cod) | `core/vp_lang.c:29-30`, 12 × `assets/lang/*.lng` `custom_no_file` | Textele spun încă „CSV”: rândul RO „Fisier CSV” și nota „No valid CSV in sounds/” / „Niciun CSV valid in sounds/”, în toate limbile. | Utilizatorul crede că `.fmf` nu e acceptat. | Texte neutre („melodie”). Detalii în §4 R3. |
| **A4** | P2 | CONFIRMAT (cod) | `vp_melody_store.c` `melody_read` (`too_big`) | Un `.fmf` peste 2048 B e refuzat cu „file too large”, deși la Music Player `Notes` e ultima linie, deci începutul cântecului se poate folosi. | Cântecele mari din comunitate (2–6 KB) sunt refuzate. | Pentru `.fmf` se citesc primii `MELODY_FILE_MAX` octeți, iar parserul ignoră ultimul token neterminat. Detalii în §4 R1. |
| A5 | P3 | CONFIRMAT (cod) | `tests/sim/scenarios_melody.inc` `s_melody_pack`, `tests/run_simulation.py` | Fără `SIM_PACK_DIR` în mediu, scenariul se oprește și raportează „ok”. `run_release_checks.py` nu setează variabila. | Testul pachetului nu rulează în release, dar raportul spune că a trecut. | `run_simulation.py` pune implicit `SIM_PACK_DIR=<root>/docs_2_1/Police_Sound_Pack_Complet`. Scenariul dă **FAIL**, nu skip, dacă folderul lipsește. |
| A6 | P3 | CONFIRMAT (cod) | `tests/run_mutation_controls.py` | Testele FMF nu au controale negative: nu s-au văzut niciodată căzând. | Un test „orb” poate trece neobservat. | 4 rânduri de mutație, vezi §4 R4. |
| A7 | P3 | CONFIRMAT (simulator) | `docs_2_1/fmf_exemple/README_fmf.txt` | Afirmație falsă: „Not listed in the app: a file that is not valid”. Scenariul `melody_fmf` arată că un fișier invalid E listat, cu două bipuri joase și nota „invalid”. | Documentație greșită. | Fraza se corectează. Tot aici: în `Documentatie_Setari_Aplicatie.md`, fraza „au prioritate aceleași reguli de nume” e stâlcită și se reformulează. Cifrele de imagine din CHANGELOG VP-253 și KB Q95 se refac după R2. |
| A8 | P3 | CONFIRMAT (cod) | `vp_melody_fmf.c` `header_line` `pause_between_cycles_ms` | Limita e `n ≤ 5000`, pe când în CSV e `≤ 5000 + 4` (apoi rotunjit). | Neconsecvență minoră. | Aceeași limită ca în CSV: `MELODY_PAUSE_MAX_MS + SIREN_FRAME_MS/2 - 1`. |
| A9 | P3 | CONFIRMAT (aritmetică) | `vp_melody_fmf.c` `add_note` | Durata e rotunjită de două ori (1/100 ms → ms → 10 ms). Exemplu: 1124,5 ms dă 1130 în loc de 1120. | Cel mult 10 ms de abatere. | O singură rotunjire, direct la cadre: `((centi + 500) / 1000) * 10`. Așa dispare și o împărțire. |
| A10 | P3 | NEVERIFICAT | `platform/vp_sound.h:80-81` | Cu 96 de pași, un `VpMelody` are 970 B (înainte 650). Pot exista temporar 4 instanțe (2 sloturi × curent/următor), deci cel mult +1,28 KB de heap. | Mai puțin heap liber cât timp e activ Custom. `vp_heap_allows` verifică înainte de fiecare citire. | Nu se schimbă codul. Heap-ul liber se măsoară pe Flipper (KI nou în KNOWN_ISSUES). |
| A11 | info | CONFIRMAT | `vp_melody.c` `parse_directive` | O directivă scrisă greșit în CSV („# repeat_cout=3”) e acum doar un comentariu, deci melodia se aude o singură dată, fără niciun mesaj. | Compromis acceptat la relaxarea parserului. | Se notează în documentație. Codul rămâne cum e. |

Nu s-au găsit: depășiri de memorie, citiri în afara bufferului, overflow de întregi, stări ilegale în `VpMelody`, probleme de concurență (parsarea rămâne pe thread-ul principal, ca la CSV), căi în afara `sounds/` (numele trec prin `vp_melody_path_ok` și au extensia `.csv` sau `.fmf`).

## 4. Remedierile de scris (specificație exactă pentru Sonnet)

### R1 (A1 + A4): melodiile FMF lungi se taie, nu se refuză
- `core/vp_melody.h`: `VpMelodyParse` primește câmpul `uint16_t cut_at`: numărul de note citite când s-a tăiat (0 = netăiat). Inițializările existente rămân valide, pentru că sunt cu nume de câmp.
- `core/vp_melody_fmf.h/.c`: semnătura devine `VpMelodyParse vp_melody_parse_fmf(const char* text, size_t len, bool truncated, VpMelody* out);`.
  - `truncated == true`: fișierul a fost citit doar parțial. Dacă linia `Notes` ajunge la capătul bufferului, ultimul token, care nu e urmat de virgulă, se ignoră.
  - În `add_notes`: dacă o notă ar depăși 10 s (`cycle + duration > MELODY_TOTAL_MAX_MS`) sau 96 de pași, inclusiv pasul de liniște, citirea se oprește aici. O pauză de 10 ms deja adăugată se retrage (pasul scos, iar nota de dinainte își recapătă durata). Notele numărate merg în `cut_at`, rezultatul e `MelodyOk` și `repeat` devine 1 (un cântec tăiat nu se repetă).
  - Erorile adevărate rămân erori: notă invalidă, frecvență în afara limitelor, antet lipsă. O notă invalidă AFLATĂ DUPĂ punctul de tăiere nu se mai citește, la fel ca la Music Player, care ar fi redat-o.
- `platform/vp_melody_store.c` `melody_read`: pentru `.fmf` se citesc `min(size, MELODY_FILE_MAX)` octeți și se trimite `truncated = size > MELODY_FILE_MAX`. Pentru `.csv`, comportamentul rămâne strict, cu `too_big`. Logul: `Melody %s: %u steps, %u ms (cut after %u notes)` când `cut_at > 0`.
- Testele: în `test_fmf.inc`, cazurile `TooLong` și `Steps` devin cazuri de tăiere. De verificat: `cut_at`, pașii, `total ≤ 10000`, `repeat == 1`, retragerea pauzei de 10 ms, un buffer trunchiat cu ultimul token întrerupt și antetul după Notes cu trunchiere, care dă `MelodyErrHeader`. În `check_melody_files.py` se adaugă `truncated=false`. Se adaugă un exemplu `fmf_exemple/` mai lung de 10 s (compoziție proprie, nu `rick.fmf`). În simulator, `d_long.fmf` devine valid și tăiat (de verificat că se aude și că rămâne valid).

### R2 (A2 + A9): totul pe 32 de biți, o singură rotunjire
- `note_hz`: `uint32_t centi = c4_centi[semitone];` deplasările rămân la fel, pe `uint32_t` (maximum 49388 << 13 < 2³²).
- `add_note`: `uint32_t centi = 24000000U / (state->bpm * length);`. Punctele: `centi += centi / 2U` atât timp cât `centi <= FMF_CENTI_MAX` (maximum 3.000.000). Apoi `duration = ((centi + 500U) / 1000U) * SIREN_FRAME_MS;` (o singură rotunjire, la 10 ms) și minimum `MELODY_STEP_MIN_MS`.
- De verificat după build: niciun `__aeabi_uldivmod`/`__aeabi_ldivmod` în `law_enforcement_sniffer_d.elf.map`. Imaginea așteptată e de aproape 71,9 KB (se măsoară, nu se presupune). Testul cu 4A.. rămâne 1130 ms (centi 112500 → 1130).

### R3 (A3): textele afișate
- `core/vp_lang.c`: `VpStrRowCustomFile` "Fisier sunet" / "Custom File"; `VpStrCustomNoFile` "Nicio melodie valida in sounds/" / "No valid melody in sounds/" (lățimea se verifică cu testele de limbă și cu desenul).
- `assets/lang/*.lng` (12 fișiere): `custom_no_file` se traduce cu sensul „nicio melodie validă în sounds/”. Numărul de texte per pachet nu se schimbă.

### R4 (A6): controale negative noi (`run_mutation_controls.py`, `logic`)
1. Punctul înmulțește cu 2 în loc de 1,5 (`centi += centi / 2U` devine `centi += centi`).
2. Fără pauză de 10 ms între note egale (condiția `last->freq_hz == freq` devine `false`).
3. `.fmf` nu mai e un nume valid (`|| name_ends_in(name, len, "fmf")` scos).
4. Tăierea refuză în loc să taie (după R1).

### R5 (A5, A7, A8, A10, A11): teste, documentație, consecvență
- A5: `tests/run_simulation.py` setează `SIM_PACK_DIR` dacă lipsește. Scenariul dă FAIL dacă folderul nu există.
- A7: se corectează README_fmf.txt (fișierele invalide sunt listate, cu două bipuri și nota „invalid”), fraza din Documentatie și cifrele de imagine (CHANGELOG VP-253, KB Q95) după build.
- A8: limita pauzei egală cu cea din CSV.
- A10: KI nou în `KNOWN_ISSUES.md`: heap-ul cu 96 de pași, de măsurat pe Flipper.
- A11: o propoziție în Documentatie și în KB Q94 despre directivele scrise greșit.
- CHANGELOG: VP-255 (tăierea FMF, citirea parțială), VP-256 (32 de biți, imaginea), VP-257 (textele), VP-258 (testele și controalele). Apoi `gen_changelog_md.py`.

## 5. Recul (ce schimbă remedierile)
- **R1** schimbă un refuz în redare parțială, numai pentru `.fmf`. CSV-ul rămâne strict și testele lui nu se ating. O alertă nu poate depăși 10 s, pentru că tăierea respectă aceeași limită. Interfața: o singură funcție (`vp_melody_parse_fmf`), apelată doar din `melody_read` și din `check_melody_files.py`.
- **R2** nu schimbă niciun rezultat al testelor, cu o excepție intenționată: rotunjirea unică (A9) poate muta cu 10 ms o notă aflată exact la jumătatea dintre două cadre. Toate cazurile din `test_fmf.inc` dau aceleași valori (verificat de mână: 500, 250, 1000, 750, 1130, 130, 10).
- **R3** schimbă doar textul afișat. Pachetele de limbă își păstrează cheile.
- Ce trebuie rerulat după cod: testele logice, `check_melody_files`, simulatorul (melodiile, apoi toată suita ASan/TSan/ext), stack, contracte, analiza statică, mutațiile, build release + debug, `verify_fap` (imaginea).

## 6. Starea finală a auditului
- Remediat în audit: nimic din cod. Conform cererii, codul se scrie pe Sonnet. Excepție: 4 ancore de mutație învechite, reparate înainte de audit; fiecare a fost rulată și prinde defectul.
- Riscuri acceptate: A10 și A11.
- Ce nu acoperă auditul: sunetul real pe piezo, timpii de citire pe card, heap-ul liber pe Flipper **[HARDWARE REQUIRED]**.


---

# Partea B: restul aplicației

## 7. Inventar și metodă
- **Structura** (`check_architecture.py`, [CONFIRMAT]): 5 straturi, core < platform < workers < ui < app; 110 fișiere, 299 de include-uri, fiecare `.c` sub 400 de linii. Firele de execuție sunt: thread-ul principal (ViewDispatcher, tick de 10 Hz), radio worker (stivă de 4096 B, deține CC1101, calibrarea și toate scrierile pe card), GPS worker (doar cât e pornit GPS-ul) și serviciul de timere al firmware-ului (sunetul). Lacăte: `state_lock`, `freq_list_lock`, `sound->lock` și lacătul din `diag`.
- **Ce am rulat:**
  - fuzzing cu ASan și UBSan pe toate parserele care citesc date din afară: `settings.cfg` (`vp_prefs_parse`), `uplink.cfg` (`vp_config_parse`), pachetele de limbă `.lng` (`vp_lang_pack_parse`, cu verificarea fiecărui text: 1–120 de caractere ASCII tipăribile), NMEA de la GPS (`vp_nmea_feed`/`vp_nmea_parse`), breadcrumb (`vp_breadcrumb_parse`), CSV și FMF. 3.000.000 de iterații × 5 parsere, plus 3.000.000 pentru FMF. **[PASS]**: 0 crash-uri, 0 comportamente nedefinite, 0 invarianți încălcați.
  - `clang-tidy` (bugprone, cert, clang-analyzer, misc-redundant-expression) pe `core/`. **[PASS]**: tot ce a semnalat am verificat de mână și sunt fals-pozitive (`memset_s`, `config_put` cu santinelă, conversia `int8_t`, ramuri identice intenționate în `vp_keys.c`).
  - `run_static_analysis.py` (clang --analyze, țintă ARM, 55 de fișiere): 0 avertismente. `check_stack_frames.py`: 423 de funcții, 0 depășiri. Contractele sursă, simbolurile API, testele logice și simulatorul (108 scenarii ASan înainte de FMF, plus scenariile noi de melodii) **[PASS]**.
  - Ordinea lacătelor, verificată în cod: `sound->lock` apoi `state_lock` (în `sound_start`); invers nu există nicăieri. Nicio cerere de sunet nu se face cu `state_lock` ținut (verificat automat pe toate fișierele). `state_lock` și `freq_list_lock` nu sunt ținute niciodată în același timp (`vp_state_take_snapshot` le ia pe rând). **[CONFIRMAT]**
  - Fișiere citite integral: entry point, `app/vp_app.c`, `platform/vp_sound.c`, `platform/vp_storage.c`, `platform/vp_csvlog_file.c`, `platform/vp_melody_store.c`, `workers/vp_radio_worker.c`, `core/vp_prefs.c` (parserul), `core/vp_cfgtext.c`.
- **Ce NU acoperă auditul:** comportamentul radio real (CC1101, PLL, RSSI), timpii pe card, heap-ul pe Flipper, sunetul pe piezo **[HARDWARE REQUIRED]**. `ui/` și `workers/vp_calibration.c` au fost acoperite prin simulator și teste, nu citite linie cu linie.

## 8. Constatări (partea B)

| ID | Prioritate | Încredere | Unde | Defect | Condiție | Impact | Remediere |
|---|---|---|---|---|---|---|---|
| **B1** | P2 | CONFIRMAT (aritmetică pe cod) | `platform/vp_storage.c` `storage_read_head` + `app/vp_app.c` `prefs_save_request = !prefs_found` | Un `settings.cfg` care EXISTĂ, dar e de nefolosit, e suprascris cu valorile implicite. Exemple: peste 4096 B fără niciun rând terminat în primii 4096, sau fără VPS1 și fără niciun rând înțeles. | Fișier editat de mână, stricat de un editor sau cu o greșeală pe fiecare rând. | Munca utilizatorului (notițele, valorile) se pierde fără niciun avertisment. | Valorile implicite se scriu peste fișier doar când acesta LIPSEȘTE. Un fișier existent și de nefolosit se redenumește întâi în `settings.cfg.bad` (cu `storage_common_rename`, păstrând eventualul `.bad` mai vechi), apoi se scriu valorile implicite. Un rând în log. Test în simulator: fișier de 5000 B fără niciun `\n`, iar după pornire există `settings.cfg.bad` cu conținutul original. |
| **B2** | P3 | CONFIRMAT (aritmetică) | `platform/vp_melody_store.c` `folder_scan` (`room`) | Pentru un folder a cărui cale relativă are exact 95 de caractere, `MELODY_PATH_CHARS - 1 - strlen(dir) - 1` dă sub zero (`size_t`), deci practic orice lungime de nume trece. | Foldere cu nume foarte lungi pe 3 niveluri. | Inofensiv, dar urât: sunt listate intrări care nu se pot alege (OK dă eroare, fișierele apar „invalid”). | `room` calculat fără să coboare sub zero, iar un folder intră în listă doar dacă lasă loc pentru „/” plus cel mai scurt nume (`x.csv`, 5 caractere): `len + 6 <= room`. Test: un folder cu calea de 95 de caractere nu apare. |
| **B3** | P3 | CONFIRMAT (cod) / timpii NEVERIFICAȚI | `platform/vp_csvlog_file.c` `vp_csvlog_reports_clear` | Pentru fiecare raport șters se reia citirea folderului de la început, deci n²/2 citiri de intrări. Rulează pe radio worker, iar monitorizarea stă pe loc tot timpul ăsta. | Sute de rapoarte (o sesiune pe zi timp de un an). | Câteva secunde, poate zeci, fără scanare radio [HARDWARE REQUIRED]. | Se strâng până la 8 nume pe trecere (bloc pe heap, aproximativ 8 × 48 B, ca la `Work`), se închide folderul și se șterg toate 8. Siguranța față de FatFs rămâne (nu se șterge cu folderul deschis). Test în simulator: 50 de rapoarte, toate șterse, `reports_cleared == 50`. |
| **B4** | P3 | CONFIRMAT (cod) | `workers/vp_radio_worker.c` `worker_auto_due` | Diferența de tick-uri e comparată cu o perioadă în **ms**. E corect doar pentru că tick-ul Flipper e de 1 kHz; restul codului folosește peste tot `furi_ms_to_ticks`. | Un firmware cu altă frecvență de tick. | Auto Scan sau Auto Calibration ar rula la alte intervale. | Se compară cu `furi_ms_to_ticks(period_ms)`. |
| **B5** | P3 | CONFIRMAT (sim/cod) | `platform/vp_sound.c` `vp_sound_deinit` | Dacă serviciul de timere nu termină sunetul în 500 ms, `sound_reap` oprește timerul, dar difuzorul rămâne „ținut” de thread-ul serviciului de timere. Nu poate fi eliberat din thread-ul principal (mutex cu proprietar). | Serviciul de timere blocat peste 500 ms la ieșire [PRESUPUNERE: foarte rar]. | Difuzorul rămâne ocupat până la repornire, iar alte aplicații nu mai au sunet. | Așteptarea crește la `SIREN_RELEASE_MS + 1000` ms, iar în caz de timeout difuzorul e eliberat de callback-ul timerului. Concret: timerul nu se oprește înainte de `done`; se lasă `quit` setat și se așteaptă încă o perioadă, cu log. Varianta minimă acceptabilă: se documentează în KNOWN_ISSUES. |
| **B6** | P3 | CONFIRMAT (cod) | `law_enforcement_sniffer.c:9,38`, `core/vp_about.h:2,5`, `app/vp_app.c:105-106`, `core/vp_lang.h:65` | Comentarii învechite: „Remember Mode” (scos în 2.1), „About = primul rând” (din 2.2 e ultimul), „the choice of its .csv” (acum și `.fmf`). | Citirea codului. | Induc în eroare pe cine întreține codul. | Comentariile se aduc la zi. |
| **B7** | P2 | CONFIRMAT (build) | imaginea `.fap` | Doar 1.141 B rămași până la limita de 74.000 B a imaginii (vezi A2). | Orice funcție nouă. | Build-ul pică la `verify_fap.py`. | R2 (32 de biți) recuperează aproape 1 KB. În plus, `verify_fap.py` să avertizeze sub 2.000 B rămași. |

Nu s-au găsit în partea B: depășiri de buffer, citiri în afara limitelor, căi în afara folderelor aplicației (`custom_file` trece prin `vp_melody_path_ok`, pachetul de limbă are cale fixă, numele rapoartelor sunt generate), deadlock-uri (ordinea lacătelor e consecventă), eliberări duble (blocurile de melodie au un singur proprietar, `vp_sound_set_melody`, iar schimbul se face doar la reap, după `furi_timer_flush`), scurgeri pe căile de eroare citite.

## 9. Remedierile de scris (partea B, pentru Sonnet)
- **R6 (B1):** în `platform/vp_storage.c`, `vp_storage_load_prefs` primește un al doilea rezultat: `VpPrefsLoad { found, existed }`, sau semnătura `bool vp_storage_load_prefs(VpPrefs*, bool* existed)`. Când fișierul exista și e de nefolosit: `storage_common_rename(PREFS_FULL_PATH, STORAGE_PATH "/settings.cfg.bad")`, după ce un `.bad` vechi a fost șters, plus `FURI_LOG_W`. Entry point-ul și `vp_app_alloc` rămân neschimbate ca logică: `prefs_save_request = !found` scrie acum valorile implicite într-un loc liber. Constanta nouă `PREFS_BAD_PATH` în `core/vp_config.h`. Scenariu nou în simulator, `prefs_unusable_kept`.
- **R7 (B2):** în `folder_scan`: `const size_t used = strlen(dir) + ((dir[0] != '\0') ? 1U : 0U); const size_t room = (used < (MELODY_PATH_CHARS - 1U)) ? (MELODY_PATH_CHARS - 1U - used) : 0U;`. Fișierele intră cu `len <= room`, folderele cu `len + 6U <= room`. Un caz în `melody_folders` sau într-un scenariu nou.
- **R8 (B3):** în `vp_csvlog_reports_clear`, un bloc pe heap `char names[8][CSVLOG_NAME_MAX + 16U]`. Bucla strânge până la 8 rapoarte, închide folderul, le șterge. Se oprește la o trecere fără rapoarte sau la un fișier care nu se lasă șters. Scenariul `clear_reports` cu 50 de fișiere. Se actualizează contractul sursă care cere „folder închis la ștergere”.
- **R9 (B4):** `worker_auto_due` compară `(uint32_t)(now - clock->since_tick) < furi_ms_to_ticks(period_ms)`.
- **R10 (B5):** `SOUND_EXIT_WAIT_MS` devine `SIREN_RELEASE_MS + 1000U`, iar comentariul explică de ce difuzorul nu se poate elibera din alt thread. Se adaugă un KI în KNOWN_ISSUES.
- **R11 (B6, B7):** comentariile din B6 se aduc la zi. `verify_fap.py` afișează `WARN` sub 2.000 B rămași (fără să cadă).
- După toate: CHANGELOG (VP-259 … VP-262), KNOWLEDGE_BASE Q96 (rezumatul auditului complet), KNOWN_ISSUES. Apoi toate verificările din §5, release complet (`run_release_checks.py`, inclusiv mutațiile) și build.

## 10. Starea finală
- **Defecte materiale găsite:** 1 grav (A1), 5 medii (A2, A3, A4, B1, B7), restul minore.
- **Nimic critic (P0)**: nicio corupere de memorie, nicio problemă de securitate demonstrabilă, nicio cursă de date găsită.
- **Codul nu a fost modificat în audit.** Remedierile R1–R11 sunt specificate pentru Sonnet.
- **Rămâne pentru Flipper:** heap-ul cu 96 de pași, timpul pentru Clear Reports cu multe fișiere, sunetul real, radio-ul **[HARDWARE REQUIRED]**.
