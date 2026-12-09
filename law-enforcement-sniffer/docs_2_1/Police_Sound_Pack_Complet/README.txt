POLICE SOUND PACK COMPLET - sunete CSV pentru Flipper Zero
(totul in ASCII: fara diacritice nicaieri; t-cu-virgula = tz, s-cu-virgula = sh, a-cu-semn = a, i-cu-semn = i)

STRUCTURA
---------
01_sirene_politie                    wail, yelp, hi-lo, two-tone, phaser, rumbler, priority
02_ambulanta_pompieri_salvare        ambulanta, pompieri, salvare, protectie civila
03_alarme                            alarme de masina, de securitate, de fum, ceasuri desteptatoare
04_walkie_talkie_radio               roger beep, squelch, PTT, selcall, 10-4, 10-20, 10-33
05_masini_motor_frane_claxoane       frane, scrasnet de roti, motor, schimbari de viteza, claxoane
06_sonerii_clopotei_telefon          sonerii de usa, clopotei, telefon
07_radar_sonar_scifi                 radar, sonar, efecte sci-fi
08_alerte_notificari                 alerte si notificari
09_efecte_politie                    bataie la usa, catuse, fluier, elicopter, megafon, taser, caine K9
10_melodii_romanesti                 motive ro_* (politzia, manele, hora, hip-hop, party)
11_melodii_intl_si_motive           motive intl_* si generate, inspirate ca vibe de melodii cu tema politiei
12_morse                             cod Morse: coduri generale + injuraturi in romana si engleza

Fiecare folder contine doar fisiere .csv. Copiaza fisierele dorite in:
  /ext/apps_data/law_enforcement_sniffer/sounds/

VERIFICARI AUTOMATE
-------------------
- antet exact: freq_hz,freq_end_hz,duration_ms,volume_pct
- repeat_count si pause_between_cycles_ms prezente
- numai numere intregi, 4 coloane, LF, fara BOM
- totul ASCII, in nume de fisiere, foldere, comentarii si README
- frecvente 100-2500 Hz, volum 1-100, pasi 40-3000 ms, ciclu maxim 9 secunde
- maxim 24 de randuri pe fisier (exceptie: fisierele Morse de fraza intreaga)
- fara fisiere duplicate (continut sau nume identic)
Nu am putut rula fisierele pe un Flipper real; verificarea e pe format si limite.

COPYRIGHT
---------
Motivele muzicale sunt compuse original si nu reproduc melodii comerciale; titlurile
indica doar vibe-ul. Sirenele sunt efecte generice, nu semnale oficiale.
