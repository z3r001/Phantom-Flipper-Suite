# Auditul versiunii 2.6.1

TETRA Sniffer („Vine Poliția PRO”) · decembrie 2026 · Călin Cătălin Alexandru

Partea care ascultă și hotărăște a fost luată de la capăt: cum se acordează radioul, ce înseamnă un semnal, când începe și când se termină o transmisie. Restul
codului a fost recitit acolo unde se leagă de ea. Apoi totul a fost rulat pe un Flipper simulat. Pentru fiecare greșeală din primul tabel există un test
care pică dacă pui codul vechi la loc.

Ce înseamnă literele din tabele: **P2** se simte în folosire, **P3** mărunt. **Demonstrat** = cu codul vechi, testul pică. **Calculat** = rezultatul iese
dintr-un model care folosește chiar funcțiile aplicației și zgomotul din documentele Texas Instruments, nu dintr-o măsurătoare.

## 1. Ce s-a verificat

| Parte | Ce face |
|---|---|
| `core/` | logica: praguri, rafale, ordinea scanării, transmisii, taste, melodii, formate de fișiere; C curat, fără firmware |
| `platform/` | radio, card, difuzor, alimentarea de 5 V; singurul loc care atinge aparatul |
| `workers/` | firul radio și firul GPS |
| `ui/` | radarul și Setările |
| `app/` | pornire, oprire |

În afara aplicației: testele, simulatorul, documentația, ghidul, manualele, paginile de pe site.

Limite asumate de la început: totul rulează pe un calculator. Radioul, cardul, difuzorul și GPS-ul sunt modele. Simulatorul radio a fost făcut mai aspru decât
înainte: nivelul urmează acordul cu întârzierea cipului adevărat, filtrul are margini, zgomotul tremură. Nimic nu a fost măsurat pe un Flipper.

## 2. Ce s-a găsit

### Greșeli

| Nr. | Grad | Unde | Ce se întâmpla | Dovada |
|---|---|---|---|---|
| F25 | P2 | `core/vp_detect.c` | Sensibilitate 15, 16 și 17 nu schimbau nimic la pragul Auto. Fiecare canal cerea oricum 6 dB peste nivelul lui obișnuit. | demonstrat, testele de logică |
| F26 | P2 | `workers/vp_radio_tx.c` | O transmisie care începea slab sau era auzită întâi pe canalul vecin nu mai primea sirenă, oricât s-ar fi apropiat. | demonstrat, `siren_when_close` |
| F27 | P2 | `workers/vp_radio_worker.c` | Clicurile unui motor sau ale unui întrerupător treceau drept stație. După 12 secunde canalele ajungeau pe mut, ca o purtătoare care nu se mai oprește, și radarul surzea. | demonstrat, `clicks_are_no_handset` |
| F28 | P2 | `workers/vp_radio_tx.c` | Canalul din alertă era ales după cel mai tare vecin. În filtru însă toți se aud la fel de tare, deci nimerea și vecinul. | demonstrat, `the_right_channel` |
| F29 | P3 | `core/vp_txtrack.c` | O pauză de două secunde între două apăsări dădea o alertă și două rânduri „Activity ended”. | demonstrat, `two_handsets` |
| F30 | P3 | `workers/vp_calibration.c` | Un releu din apropiere intra în listă și pe cele două canale de lângă el. Turul se lungea degeaba. | demonstrat, `neighbour_smear` |
| F31 | P3 | `workers/vp_radio_worker.c` | O tastă apăsată imediat după Back, cât se scria cardul, lucra pe radar deși urma o calibrare. | demonstrat, `calibration_no_gap` |
| F38 | P2 | `platform/vp_cc1101_spi.c` | Un modul extern putea trece drept lipsă. Dacă Flipperul avea altă treabă exact când modulul se trezea, timpul de așteptare trecea, iar aplicația nu mai întreba o dată. Rămânea pe radioul din interior toată sesiunea. | demonstrat, `ext_processor_taken` |
| F39 | P3 | `platform/vp_radio.c` | Când schimbarea de frecvență începea târziu, primul nivel citit era încă al frecvenței dinainte. La calibrare, un releu își putea aduce vecinul în listă. | demonstrat, `late_tunes` |
| F40 | P3 | `core/vp_look.c` | O apăsare terminată odată cu alerta putea primi numele canalului de dedesubt, deși acolo nu e niciun releu: sfârșitul ultimei rafale se auzea numai pe latura ascultată prima. | demonstrat, `alert_latency` |
| F41 | P2 | `workers/vp_radio_worker.c` | Cu un motor sau un întrerupător care clicăie în apropiere, a doua apăsare a unei stații putea rămâne neanunțată: trecea drept prima. | demonstrat, `clicks_are_no_handset` |

### Viteză, auz, memorie

| Nr. | Unde | Înainte | După | Dovada |
|---|---|---|---|---|
| F32 | `core/vp_look.c` | un canal pe rând: 1,87 s pentru 34 de canale | două canale dintr-o privire, două priviri într-un cadru: 0,56 s | calculat |
| F33 | `core/vp_burst.c` | o stație slabă, la 6–8 dB peste zgomot, care vorbește o secundă: niciodată prinsă | de fiecare dată | calculat |
| F34 | `workers/vp_radio_tx.c` | 266 ms de la apăsare la alertă, cu un canal în listă | 155–230 ms: întâi alerta, apoi întrebarea „care canal” | simulator, `alert_latency` |
| F35 | `core/vp_look.c` | 144 ms pentru cele 16 canale PMR446 | 36 ms, câte patru deodată | numărat |
| F36 | `core/vp_prefs.c` | setările citite, scrise și verificate de trei bucăți de cod | un singur tabel, cu 892 de octeți mai puțin | măsurat pe fișierul compilat |
| F37 | `platform/vp_state.h` | 216 stări de canal ținute în memorie | 104, una pentru fiecare privire: 1,3 KB înapoi | măsurat |

F32 pe larg, pentru o listă cu 31 din 34 de canale lipite unul de altul: o stație puternică ce vorbește o jumătate de secundă e prinsă de 96 de ori din 100, față de 61. La
o treime de secundă, de 63 de ori față de 31. De la apăsare la alertă trec în medie 0,30 secunde în loc de 0,54.

F33 pe larg: un singur nivel spune puțin, zgomotul sare cu câțiva dB de la o citire la alta. Dar o stație TETRA emite 12,8 ms din fiecare 56,7, mereu în același loc.
Aplicația ascultă un cadru întreg și caută zece niveluri la rând care ies din liniștea din jur, de trei ori, în același loc. În 60 de ore de zgomot
calculat nu a apărut nicio alarmă falsă.

F27 pe larg: cu 25 de clicuri pe secundă, versiunea veche dădea o alarmă falsă în fiecare minut. Cea nouă, niciuna în șase ore. Cu clicuri lungi de 8 ms, de 40 de ori pe
secundă și la sensibilitatea maximă, se mai păcălește în 3 minute din 120.

## 3. Ce s-a adăugat la cerere

- **Lista de butoane la prima pornire**: două pagini scurte, în toate cele 14 limbi. Apare o singură dată, și după actualizare. Ocupă sub un kilobyte din program și nu
  cere memorie când e pe ecran.
- **Detecțiile pe Stânga / Dreapta**: ultimele 16 transmisii, cu canal, putere, oră și durată. Modurile rămân pe Sus / Jos.
- **Numele nou**, TETRA Sniffer (2.6): prima pornire mută folderul cu setări, uplinkuri, melodii și rapoarte. Dacă cardul refuză, cel vechi rămâne întreg: `old_name`.
- **Raportul pe telefon** (2.6.1): cât e deschis un raport, Flipperul e un tag NFC de tip 4 care ține chiar fișierul CSV, împachetat într-un link. Pagina îl desface în telefon și îl
  salvează. Radioul tace doar cât telefonul pune întrebări. Programul a crescut cu 4,5 KB, iar limita a urcat la 82.000 B.
- **Citește rapoarte** (2.6): primul rând din Setări. Fișierul CSV de pe card devine text: câte detecții, când, ce, cât a durat, cât de tare s-a auzit. Se citește
  bucată cu bucată, așa că un raport lung nu cere mai multă memorie decât unul scurt: vreo 4 KB cât se deschide, apoi 2,4. Programul a crescut cu 3 KB, iar limita lui a
  urcat de la 74.000 la 78.000 B.

## 4. Ce putea strica schimbarea și cum s-a verificat

| Schimbare | Riscul | Verificarea |
|---|---|---|
| două canale dintr-o privire | un canal de la marginea filtrului se aude slab sau deloc | socoteala lățimilor, păzită la compilare; simulatorul are marginile filtrului; `the_right_channel` |
| două priviri pe rând | rafala cade când radioul ascultă în altă parte | încercată fiecare poziție din cadru, cu un radio leneș și cu timp furat de alt fir: `test_tdma.inc` |
| ordinea nouă a turului | o privire uitată sau vizitată de două ori | liste de 0 … 200 de canale: fiecare o dată pe tur; `test_look.inc` |
| recunoașterea după formă | zgomotul seamănă cu o stație | 60 de ore de zgomot calculat, `faint_handset`, `clicks_are_no_handset` |
| alerta înaintea canalului | numele greșit rămâne pe ecran și în raport | bannerul se corectează în vreo 0,2 s; rândul din raport așteaptă o secundă |
| sfârșitul spus mai târziu | două stații diferite lipite într-una | ce vine de pe alt canal după 1,5 s e o transmisie nouă; `two_handsets` |
| tabelul setărilor | un fișier vechi citit altfel | toate combinațiile scrise și citite înapoi; fișiere de la 1.1 la 2.4; `settings_persist` |
| lista de butoane | apare de fiecare dată sau acoperă o alertă | `keys_page`: prima pornire, actualizarea, a doua pornire, alerta din timpul citirii |
| raportul dat telefonului prin NFC | fișierul ajunge altfel decât e pe card; un cititor cere mai mult decât are tag-ul; radioul și cipul NFC se încurcă | fișierul refăcut de pagină e comparat bit cu bit; întrebări la întâmplare către tag; `nfc_report`, `heap_low` |
| raportul citit pe ecran | se citește un fișier stricat, uriaș sau scris chiar atunci | fișiere cu zgomot, 1.500 de transmisii, un raport al sesiunii în curs: `test_reader.inc`, `reports_read` |
| programul mai mare | nu mai încape în memorie | limita e verificată la fiecare compilare; memoria de lucru a scăzut cu 1 KB |

## 5. Verificarea

| Ce | Rezultat |
|---|---|
| Teste de logică (ASan, UBSan) | **PASS**, 5.237.854 de verificări |
| Reguli de cod | **PASS**, 339 |
| Straturi și dependențe | **PASS**, 130 de fișiere |
| Aplicația întreagă pe simulator, ASan + UBSan | **PASS**, 159 de scenarii, 50.814 de verificări |
| Aceeași, cu detector de conflicte între fire (TSan) | **PASS**, 51.127 de verificări |
| Aceeași, pe un modul extern (ambele cablări) | **PASS** |
| Stricăciuni puse intenționat | **PASS**, toate cele 359 prinse |
| Stivă, simboluri, constante, analiză statică | **PASS** |
| Compilare | **PASS**, 198.812 B, imagine de 81.399 B din 82.000 |
| Pe un Flipper real: recepție, sunet, vibrație, taste, baterie | **NEVERIFICAT**, cere aparatul. Văzute pe unul la 2.6.0: pornirea și mutarea setărilor sub numele nou |

La prima rulare completă, patru dintre stricăciunile puse intenționat au trecut nevăzute: după schimbarea scanării, scenariile lor nu mai ajungeau în situația care le
dă de gol. Au fost completate scenariile, nu scoase stricăciunile, și totul a fost rulat din nou.

Comanda care le rulează pe toate: `python3 -I tests/run_release_checks.py`. Sursele verificate au amprenta `e3950abf2e416bd8b67d0ad1febd6e0bdda78db94df01e7cc6cf9c7910355550`.

## 6. Ce rămâne

- De văzut pe aparat: lista de butoane, detecțiile, dacă bannerul își corectează canalul destul de repede.
- De comparat cu o stație reală: canalul anunțat, timpul până la alertă, cât de departe se aude acum.
- De urmărit bateria: radioul își schimbă frecvența de vreo 140 de ori pe secundă, față de 18.
- Banda 380–385 MHz e sub limita garantată a cipului. Pe Flipperul autorului se recepționează, pe altul nu se știe.

Lista completă a limitelor e în `KNOWN_ISSUES.md`.
