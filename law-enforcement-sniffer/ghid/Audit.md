# Auditul versiunii 2.4.0

Law Enforcement Sniffer („Vine Poliția PRO”) · decembrie 2026 · Călin Cătălin Alexandru

Tot codul aplicației a fost citit cap-coadă, iar radioul, sunetul, pornirea și oprirea încă o dată la sfârșit. Apoi totul a fost rulat pe un Flipper simulat.
Pentru fiecare problemă găsită s-a scris întâi un test care o arată pe codul vechi, apoi reparația, apoi o „stricăciune” pusă intenționat la loc, ca să se
vadă că testul chiar o prinde.

Ce înseamnă literele din tabele: **P1** grav, **P2** se simte în folosire, **P3** mărunt. **Demonstrat** = codul vechi pică testul. **Calculat** = rezultatul
iese dintr-un calcul pe lista reală de canale, nu dintr-o măsurătoare.

## 1. Ce s-a verificat

| Parte | Ce face | Fișiere |
|---|---|---|
| `core/` | logica: praguri, transmisii, taste, melodii, formate de fișiere | C curat, fără firmware |
| `platform/` | radio, card, difuzor, alimentarea de 5 V | singurul loc care atinge aparatul |
| `workers/` | firul radio și firul GPS | |
| `ui/` | radarul și Setările | |
| `app/` | pornire, oprire | |

În afara aplicației: testele, simulatorul, documentația, ghidul, manualele.

Limite asumate de la început: totul rulează pe un calculator. Radioul, cardul, difuzorul și GPS-ul sunt modele. Nimic nu a fost măsurat pe un Flipper.

## 2. Ce s-a găsit

### Greșeli

| Nr. | Grad | Unde | Ce se întâmpla | Dovada |
|---|---|---|---|---|
| F20 | P1 | `ui/vp_view_settings.c` | Aplicația se bloca dacă era închisă de pe telefon sau calculator cât timp în Setări era arătată o melodie nealeasă. Ieșirea din ecran folosea sunetul deja eliberat. | demonstrat, `closed_from_outside` |
| F2 | P1 | `workers/vp_radio_tx.c` | Un walkie-talkie puternic punea sirena de poliție pe pauză 31 de secunde și înghițea cu totul o alertă TETRA venită în următoarele 1,5 secunde. | demonstrat, `bands_apart` |
| F11 | P2 | `platform/vp_radio.c` | Dacă radioul nu se putea acorda pe niciun canal din listă, firul radio nu mai lăsa loc nimănui: apăsările lungi nu mai mergeau și nu se putea ieși. 285.957 de încercări în 1,5 secunde. | demonstrat, `no_lock_leaves_time` |
| F21 | P2 | `workers/vp_radio_worker.c` | Schimbarea modului în timpul unei transmisii îi scria sfârșitul în raport, deși ea continua. La întoarcerea pe o bandă, o stație aflată în emisie nu mai era anunțată. | demonstrat, `mode_change_keeps_activity` |
| F18 | P2 | `platform/vp_sound.c` | Sirena suna și când Flipperul era în Stealth Mode-ul lui propriu. | demonstrat, `flipper_stealth` |
| F12 | P3 | `workers/vp_radio_log.c` | „Șterge rapoartele” în timpul unei transmisii lăsa în raportul nou un sfârșit fără început. | demonstrat, `clear_reports_live` |
| F22 | P3 | `workers/vp_radio_files.c` | „Șterge lista uplink” pe un card care refuză păstra lista, dar încheia transmisia urmărită. | demonstrat, `clear_uplinks_refused` |

### Viteză și consum

| Nr. | Grad | Unde | Înainte | După | Dovada |
|---|---|---|---|---|---|
| F23 | P2 | `workers/vp_calibration.c` | calibrarea completă: 16,4 s în care radarul nu vede nimic | 7,0 s, cu toate canalele măsurate | simulator, `full_calibration` |
| F4 | P2 | `core/vp_channels.c` | canalele vecine ascultate unul după altul, apoi 2 secunde de liniște | vecinii ascultați la distanță unul de altul | calculat |
| F24 | P3 | `core/vp_config.h` | 60 ms pe fiecare uplink | 52 ms, cât îi trebuie ca să nu scape nicio stație; turul listei scade cu o optime | calculat, `test_tdma.inc` |
| F3 | P2 | `workers/vp_radio_tx.c` | 463 ms de la apăsare la alertă | 266 ms | simulator, `alert_latency` |
| F15 | P2 | `workers/vp_radio_tx.c` | rândul din raport se scria înaintea alertei: peste 4 s pe un card lent | alerta întâi: 241 ms | simulator, `alert_before_card` |
| F19 | P2 | `platform/vp_sound.c` | sirena aștepta până la 10 s melodia ascultată în Setări | o întrerupe, sună la 0,12 s după lumini | simulator, `siren_cuts_audition` |
| F13 | P3 | `core/vp_config.h` | calibrarea de la pornire: 86 de ferestre | 56 | numărat |
| F1 | P3 | `ui/` | ambele ecrane se împrospătau de 10 ori pe secundă, 150 de blocări/s | doar cel arătat, 89/s | simulator, `only_the_shown_screen` |
| F5 | P3 | `platform/vp_diag.c` | întrebări puse la fiecare pas așteptau după card | nu mai așteaptă | control |
| F6 | P3 | `platform/vp_datadir.c` | 7 verificări de foldere la o setare, o alertă și un raport | 0 | simulator, `card_lookups` |
| F7 | P3 | `platform/vp_melody_store.c` | folderul citit de două ori la fiecare apăsare | o dată | simulator, `melody_one_pass` |
| F8 | P3 | `app/vp_app.c` | radioul pornea după citirea melodiilor | pornește primul | cod |
| F14 | P3 | `workers/vp_gps.c` | GPS-ul trezea firul la fiecare octet, de 960 de ori pe secundă | de vreo 30 de ori | simulator, `gps` |

F4 și F24 pe larg: pentru o listă cu 31 din 34 de canale lipite unul de altul, o apăsare de o secundă a unei stații puternice era prinsă în 44 % din cazuri în TETRA
și 40 % în Hibrid. Acum, de fiecare dată. Cel mai lung timp fără nicio privire scade de la 2,00 la 0,71 secunde, respectiv de la 2,27 la 0,82. O stație slabă, auzită pe un
singur canal, câștigă doar din privirea mai scurtă: 45 % în loc de 38 % la o apăsare de o secundă, 99 % în loc de 85 % la două secunde.

F23 pe larg: din cele 16 secunde, 12,5 se duceau pe cele 200 de uplinkuri, câte o fereastră întreagă pe fiecare, deși de acolo iese doar o mediană. Vârful zgomotului
depinde de câte măsurători are în spate, nu de canalul de pe care vin: acum fiecare canal primește un sfert de fereastră, iar patru vecini fac una. Zgomotul de fond
iese la fel, cu cel mult 1 dB diferență.

### Texte și curățenie

- F9: explicații din cod rămase de la versiuni vechi, unele pe dos (Back scurt și Back lung). Refăcute toate.
- F10: numere de versiune presărate prin comentarii. Scoase; istoria stă în `CHANGELOG.md`.
- F16: o dependență din manifest pe care nu o mai folosea nimeni. Scoasă.
- F17: un sunet terminat, dar încă nestrâns, întârzia următorul cu până la 100 ms. Se strânge pe loc.
- Manualele PDF și paginile de pe site descriau altceva decât face aplicația: că Sus / Jos derulează o listă (nu există), că Back ținut în Setări închide aplicația.
  Rescrise după cod, cu ecranele reale. Scriptul care le scoate se oprește dacă un rând din Setări se mută sau își schimbă numele.

## 3. Ce s-a adăugat la cerere

- **Bip la intrarea și la ieșirea din Setări**: 2000 Hz, respectiv 1500 Hz, câte 40 ms. Tac cu alertele pe mut, în Mod discret, la volum Oprit și cât sună o alertă.
- **Butoanele de direcție inversate**: Sus / Jos trec prin moduri, Stânga / Dreapta schimbă sensibilitatea. Apăsările lungi s-au mutat odată cu ele: Jos ținut
  pornește Modul discret, Dreapta ținut face calibrarea completă.

## 4. Ce putea strica reparația și cum s-a verificat

| Schimbare | Riscul | Verificarea |
|---|---|---|
| ordinea de scanare | un canal uitat sau vizitat de două ori | test pe liste de 0 … 200 de canale: fiecare o dată pe tur |
| privirea mai scurtă | rafala unei stații cade între două măsurători | încercată fiecare poziție din cadrul TETRA, cu un radio mai leneș decât spune producătorul |
| calibrarea scurtată | prag prea jos, alarme false | același zgomot măsurat în ambele feluri, de 40 de ori: cel mult 1 dB diferență |
| centrarea fără dublă măsurare | centru greșit la o rafală pierdută | a doua privire rămâne când lipsește un sfert din măsurători; `pmr_splatter_centre`, `ptt_one_alert` |
| pauze separate pe benzi | sirena și bipul se încalecă | difuzorul are un singur stăpân; `bands_apart`, `siren_busy` |
| foldere create doar la nevoie | prima scriere pe un card gol eșuează | `fresh_start`, `storage_failures` |
| ecranul ascuns nu se împrospătează | radarul arată date vechi la întoarcere | se împrospătează la intrare; `only_the_shown_screen` |
| schimbarea modului nu mai încheie tot | o transmisie rămâne deschisă pe o bandă părăsită | banda părăsită se închide; `mode_change_keeps_activity` |

## 5. Verificarea

| Ce | Rezultat |
|---|---|
| Teste de logică (ASan, UBSan) | **PASS**, {{LOGIC_CHECKS}} de verificări |
| Reguli de cod | **PASS**, {{CONTRACTS}} |
| Straturi și dependențe | **PASS**, {{ARCH_FILES}} de fișiere |
| Aplicația întreagă pe simulator, ASan + UBSan | **PASS**, {{SCENARIOS}} de scenarii, {{ASAN_CHECKS}} de verificări |
| Aceeași, cu detector de conflicte între fire (TSan) | **PASS**, {{TSAN_CHECKS}} de verificări |
| Aceeași, pe un modul extern (ambele cablări) | **PASS** |
| Stricăciuni puse intenționat | **PASS**, {{MUT_ROWS}} din {{MUT_ROWS}} prinse |
| Stivă, simboluri, constante, analiză statică | **PASS** |
| Compilare | **PASS**, {{REL_SIZE}} B, imagine de {{REL_IMAGE}} B din 74.000 |
| Pe un Flipper real: sunet, vibrație, taste, recepție, baterie | **NEVERIFICAT**, cere aparatul |

Comanda care le rulează pe toate: `python3 -I tests/run_release_checks.py`. Sursele verificate au amprenta `{{TREE_DIGEST}}`.

## 6. Ce rămâne

- De ascultat și de simțit pe aparat: cele două bipuri, butoanele, bipul de walkie-talkie, o melodie proprie.
- De măsurat cu o stație reală: cât se întinde semnalul pe canalele vecine. De asta depind câștigul de la F4 și F24 și o singură alertă la o apăsare.
- Banda 380–385 MHz e sub limita garantată a cipului. Pe Flipperul autorului se recepționează, pe altul nu se știe.

Lista completă a limitelor e în `KNOWN_ISSUES.md`.
