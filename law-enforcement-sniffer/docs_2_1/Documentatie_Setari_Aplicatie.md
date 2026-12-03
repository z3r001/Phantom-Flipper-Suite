# Setările aplicației — ghid pe înțelesul tuturor

**Aplicație:** Law Enforcement Sniffer („LE Sniffer”) pentru Flipper Zero · **Versiune:** 2.0.0 + modificările 2.1 (meniul reordonat, „Resetează setările”, banda Custom și sunetul WAV scoase)
**Autor:** Călin Cătălin Alexandru — „Ciocanul lui Călin” (tulceni.ro)

> Ghidul explică meniul **Setări** rând cu rând, în ordinea de pe ecran. Valorile, intervalele și valorile implicite sunt luate din sursă.

---

## 1. Pe scurt: câte rânduri sunt?

În listă sunt **24 de rânduri, toate vizibile mereu** (în colțul ecranului scrie `1/24` … `24/24`). Banda Custom, sunetul WAV și rândul „Ton sirenă” au fost **scoase** la cererea autorului (2026-12-02). În locul sunetului WAV, sirena poate cânta o **melodie din fișier `.csv`** (rândurile *Custom* și *Fișier CSV*, imediat după *Volum sirenă*).

**Logica ordinii.** **Deasupra** primului rând stă avertismentul fix („funcționează cel mai bine cu o placă de dezvoltare și o antenă externă”). Apoi vin **setările pe care le poți schimba**, de la cele mai importante la cele mai puțin: ce ascultă radarul, cum te avertizează, măsurătorile, jurnalul, apoi praguri și limbă. La urmă vin **rândurile doar pentru citit** (zgomotul de fond, antena), apoi butonul **Resetează setările**, iar **ultimul rând** este secțiunea „De Ciocanul lui Călin”.

În colțul de sus scrie **poziția ta din totalul rândurilor vizibile**, de exemplu `14/24`. Numărătoarea pornește de la 1.

---

## 2. Cum te miști prin Setări

**Intri** din radar apăsând **lung pe OK**. **Ieși** cu **Back**. Dacă secțiunea „De Ciocanul lui Călin” e deschisă, primul Back o închide, al doilea te duce la radar.

| Buton | Ce face în Setări |
|---|---|
| **Sus / Jos** (scurt) | Rândul de deasupra / de dedesubt. La capăt, sari de partea cealaltă a listei (de la „De Ciocanul lui Călin” la „Mod”). |
| **Sus / Jos** (ținut) | Derulează repede și **se oprește la capete**. |
| **Stânga / Dreapta** | Valoarea anterioară / următoare. **Fără învârtire**: la prima sau la ultima valoare nu se întâmplă nimic. |
| **OK** | Comută un întrerupător sau o alegere cu două valori, pornește o acțiune, declanșează butoanele (calibrări, ștergerea listei, resetarea). |
| **OK lung** | Pe ultimul rând: deschide/închide „De Ciocanul lui Călin”. |
| **Back** | Închide secțiunea deschisă, apoi te întoarce la radar. |

Pe ecran se văd **3 rânduri deodată**. Tipul controlului îți spune ce poți face:

- **Întrerupător** (Da/Nu) — o valoare de tip adevărat/fals.
- **Alegere `< valoare >`** — o valoare dintr-o listă; o schimbi cu Stânga/Dreapta.
- **Buton** — o acțiune; o pornești cu OK.
- **Insignă de măsurare** sau **cifră pe fond inversat** — rânduri doar pentru citit.

---

## 3. Mic dicționar

- **dBm** — unitatea în care se măsoară cât de „tare” e un semnal radio. Numerele sunt **negative**: **−60 e mai puternic decât −90** (emițătorul e mai aproape).
- **RSSI** — „cât de tare e semnalul”, în dBm. Aplicația măsoară doar **energia** de pe un canal; **nu poate descifra** ce se spune și nu află cine emite.
- **Zgomot de fond** — nivelul „liniștii” radio pe un canal, când nu emite nimeni (de exemplu −100 dBm).
- **Prag** — linia peste care un semnal e socotit „activitate” și poate declanșa o alertă.
- **Uplink (UL)** — canalul pe care stațiile mobile transmit către stația de bază. **Downlink (DL)** — canalul stației de bază. În TETRA, uplink = downlink − 10 MHz.
- **TETRA** — radioul digital folosit de servicii (grila DL: 390,0125–394,9875 MHz, 200 de canale la 25 kHz). **PMR446** — stațiile portabile fără licență (16 canale).
- **CC1101** — cipul radio din Flipper (sau de pe placa de dezvoltare, dacă o ai).

---

## 4. Rând cu rând (ordinea de pe ecran)

Numerotarea este cea de pe ecran (**22 de rânduri**). Deasupra rândului 1 stă avertismentul fix.

### 1. Mod
Alege **ce ascultă radarul**:
- **Hibrid** — alternează un uplink salvat cu un canal PMR446. Cu el pornește aplicația.
- **TETRA** — trece pe rând prin uplink-urile salvate (ferestre de 60 ms, mai lungi decât un cadru TETRA) și anunță activitatea.
- **PMR** — urmărește cele 16 canale PMR446 (446,00625 MHz + n × 12,5 kHz).

Același lucru îl faci din radar cu Stânga/Dreapta. Fără învârtire.

### 2. Scan auto *(Oprit / 30 m / 60 m / 90 m)*
Repetă **singură** calibrarea completă pe care o pornești cu **Back lung** din radar (toate canalele de downlink, uplink și PMR, plus descoperirea stațiilor de bază), la intervalul ales.
- **Oprit** (implicit): nu pornește nimic singur.
- **30 / 60 / 90 m**: după ce trece intervalul, aplicația pornește ea calibrarea completă. Cât ține (circa 16 secunde plus descoperirea) radarul arată ecranul de calibrare și **nu urmărește**, exact ca după Back lung.
- **Nu pornește peste o activitate**: dacă o transmisie e urmărită, o alertă e activă sau o calibrare rulează deja, așteaptă și pornește în prima clipă liniștită.
- **Orice calibrare repornește ceasul** (Back lung, cea de la pornire, una automată), iar schimbarea intervalului îl repornește și ea.

*Se salvează între porniri. Înlocuiește vechiul rând „Reține modul”: modul radarului se păstrează acum mereu.*

### 3. Prag *(Auto / Manual)*
Alege **cum se stabilește linia de la care un semnal contează**:
- **Auto** (implicit) — pragul = zgomotul de fond al benzii **+ o marjă** dată de rândul *Sensibilitate*. Se adaptează singur la locul unde ești.
- **Manual** — pragul e o valoare fixă, din rândul *Prag manual*.

Din rândurile *Sensibilitate* (4) și *Prag manual* (13) contează doar cel care corespunde alegerii de aici.

### 4. Sensibilitate *(+20 dB … +3 dB)*
Contează la pragul **Auto**. Are **18 trepte** și arată **cu câți dB peste zgomotul de fond** trebuie să urce semnalul ca să conteze:
- **+20 dB** = cel mai puțin sensibil (aproape nimic nu declanșează alerta).
- **+3 dB** = cel mai sensibil (reacționează la ridicări mici, dar și la mai multe alarme false).
- **Implicit: +6 dB.**

Gândește-te la volumul unui microfon de ascultat: mai sus prinde mai mult, dar aduce și mai multă zarvă. Din radar o reglezi cu **Sus/Jos**.

### 5. Alerte mute *(Da / Nu)*
- **Da** = alerte doar cu **LED**, fără vibrație și fără sirenă.
- **Nu** (implicit) = LED + vibrație (+ sirenă, vezi mai jos).

E același lucru cu **OK scurt** din radar. La calibrare, „mute” lasă doar vibrația sonarului.
*Se salvează.*

### 6. Mod discret *(Da / Nu)*
Modul „invizibil”: **nimic nu se vede și nu se aude** — fără LED, fără vibrație, fără sunet, iar **lumina ecranului se stinge**. Se comută și din radar cu **Dreapta lung**.
*Se salvează (ecranul pornește stins dacă ai ieșit cu Discret pornit).*

### 7. Volum sirenă *(Oprit / Mic / Mediu / Mare)*
Cât de tare cântă **sirena de pe buzzer**: 0 / 45% / 70% / 100% din volumul maxim. **Implicit: Mediu.**
- Când schimbi nivelul, auzi imediat o **probă** (fără sunet în Mute, în Discret sau pe „Oprit”).
- **Când sună sirena?** Doar pentru **TETRA**, când semnalul din fereastra de confirmare ajunge la **−65 dBm sau mai tare** (emițătorul e practic lângă tine). Niciodată pentru PMR. După ce se termină, buzzer-ul stă **mut 30 de secunde**. Semnalele mai slabe dau doar LED + vibrație.

*Se salvează.*

### 8. Custom *(Da / Nu)*
Dacă sirena cântă **melodia ta** (un fișier `.csv` de pe card) în loc de sirena clasică. **Implicit: Nu.**
- Pe **Da**, sirena alertei și proba de volum cântă melodia aleasă la rândul de dedesubt, **dacă fișierul e valid**. Dacă nu e valid sau nu există, cântă sirena clasică, iar rândul *Fișier CSV* spune de ce.
- Când îl pui pe Da cu un fișier valid, auzi o dată melodia (fără sunet în Mute, Discret sau la volum „Oprit”).
- Mute, Mod discret, Volum sirenă, difuzorul ocupat de alt program și Modul sigur se aplică melodiei exact ca sirenei.

*Se salvează* (`sound_type=custom` sau `builtin`).

### 9. Fișier CSV *(Stânga / Dreapta prin fișiere)*
Un **browser cu ascultare**: alegi melodia după ce o auzi.
- **Stânga / Dreapta** arată fișierul anterior / următor, **în ordinea numelor**, fără să sară de la capăt la început, și **îl cântă imediat** (chiar dacă *Custom* e pe Nu):
  - fișier **valid** → auzi melodia, **o dată**;
  - fișier **invalid** → auzi **bipul de eroare**: două tonuri joase, scurte („nu-nu”).
  - O nouă apăsare **oprește** ce cânta și trece la următorul (nu se adună melodii la coadă).
- Fișierul arătat **nu este încă ales**: pastila e ridicată, iar sub rând scrie „*nume* - OK = o alegi”.
- **OK** îl alege: devine melodia sirenei, *Custom* trece pe Da, alegerea se salvează și se aude un bip scurt de confirmare. OK pe fișierul deja ales îl cântă din nou. OK pe un fișier invalid dă bipul de eroare și nu schimbă nimic.
- Dacă pleci de pe rând fără OK, rămâne melodia aleasă înainte (ca la rândul *Limba*).
- În pastilă scrie poziția, de exemplu `2/5` (peste 99 de fișiere: `99+`); dacă folderul e gol, scrie `--`. **Sub rând** apare **numele întreg** al fișierului, pe una-trei linii; dacă nu e valid: „*nume* - invalid, sirena standard”; dacă nu există niciun fișier: „Niciun CSV valid in sounds/”.
- Ascultarea respectă aceleași reguli ca proba sirenei: în Mute, Discret sau la volum „Oprit” o melodie validă nu se aude (nota îți spune totuși că e validă). Bipul de eroare tace doar în Discret.
- Folderul este `/ext/apps_data/law_enforcement_sniffer/sounds/`. Îl face aplicația la pornire și, **doar dacă nu conține niciun `.csv`**, scrie exemplul `custom_melody.csv` (niciodată peste un fișier existent).

**Cum scrii o melodie** (text simplu, se poate edita și în Notepad):
```csv
# repeat_count=2
# pause_between_cycles_ms=200
freq_hz,freq_end_hz,duration_ms,volume_pct
1200,1200,120,70
1500,1900,180,85
0,0,100,0
```
- Fiecare rând este un pas: **frecvența de start**, **frecvența de final**, **durata** și **volumul**. Start = final înseamnă **ton fix**; diferite înseamnă **alunecare** (glide) pe durata pasului. `0,0` este **pauză**.
- Frecvență **100–5000 Hz**; durată **10–5000 ms**, din **10 în 10**; volum **0–100%** din nivelul *Volum sirenă*; cel mult **64 de pași**; tot sunetul, cu repetări și pauze, **cel mult 10 secunde**; fișierul cel mult **2048 de octeți**.
- `repeat_count` (1–10) = de câte ori cântă alerta melodia; `pause_between_cycles_ms` (0–5000) = pauza dintre repetări. Proba cântă melodia **o singură dată**. Ambele sunt opționale și se scriu **înaintea** antetului.
- Antetul trebuie să fie **exact** `freq_hz,freq_end_hz,duration_ms,volume_pct`. Doar cifre (fără semn, virgulă zecimală, spații sau ghilimele), doar caractere ASCII. Liniile goale și comentariile cu `#` sunt permise.
- Numele fișierului: 5–31 de caractere, litere, cifre, `_ - .`, terminat în `.csv`.
- Un fișier care încalcă o regulă **nu se cântă deloc**: cântă sirena clasică, iar jurnalul aplicației are o linie cu motivul și numărul liniei.

*Se salvează* (`custom_file=nume.csv`).

### 10. Calibrare rapidă *(buton)*
Măsoară **zgomotul de fond** al benzilor, **pe sărite**: din 4 în 4 canale la downlink (50 de canale) și din 10 în 10 la uplink (20 de canale). Durează puțin și se face oricum la pornire, când există o listă salvată.
După OK ajungi pe radar, unde vezi progresul; un **sonar** (bip + vibrație) bate tot mai des pe măsură ce înaintează (de la 900 ms la 160 ms între pulsuri). Mute = doar vibrația, Discret = nimic.
Dacă o calibrare rulează deja sau e în așteptare, butonul nu face nimic.

### 11. Calibrare completă *(buton)*
La fel, dar **temeinic**: toate **200 de canale downlink**, **200 uplink** și cele **16 PMR**, plus **descoperirea stațiilor**. Dacă confirmă o purtătoare în downlink, adaugă uplink-ul ei (downlink − 10 MHz) în lista salvată. Lista veche **se păstrează și doar se completează**.
Aceeași acțiune o ai din radar: **Back lung** sau **Sus lung**. Dacă aplicația pornește **fără o listă utilizabilă**, face singură calibrarea completă.

### 12. Jurnal CSV *(Da / Nu)*
Scrie un **jurnal al sesiunii** pe cardul SD: un fișier `.csv` pe sesiune, în `apps_data/law_enforcement_sniffer/reports/`, completat pe măsură ce apar evenimentele (îl deschizi în Excel).
- **Da** (implicit) — se scrie.
- **Nu** — nu se scrie nimic, iar memoria lui se eliberează.
- Dacă scrierea eșuează (card lipsă sau plin), lângă întrerupător apare **„SD!”**.

Textele din jurnal urmează limba aleasă. *Se salvează.*

### 13. GPS *(Da / Nu)*
Adaugă **poziția** în jurnalul CSV, printr-un modul GPS pe portul serial al conectorului (pin 13 TX, pin 14 RX, 9600 bps).
- **Fără placă de dezvoltare** rândul e **blocat**: rămâne pe Nu, ignoră butoanele și arată nota *„Necesită placă de dezvoltare externă cu modul GPS.”*
- Dacă îl pornești și în **3 secunde** nu vine nicio propoziție GPS, **se oprește singur**.
- Lângă întrerupător vezi starea: **Ocupat**, **...** (caută), **numărul de sateliți** (are poziție) sau **--** (n-a auzit nimic încă).

*Implicit: Nu. Se salvează.*

### 14. Prag manual *(−90 … −60 dBm)*
Contează la pragul **Manual**. Are **31 de valori**, din dBm în dBm.
- **−90** = prag jos → sensibil (prinde și semnale slabe).
- **−60** = prag sus → doar emițători foarte apropiați.
- **Implicit: −80 dBm.**

### 15. Șterge lista uplink *(buton)*
Golește lista de uplink-uri salvate (fișierul `uplink.cfg`). **Setările rămân**, pentru că stau în alt fișier (`settings.cfg`). Lista se poate reface printr-o calibrare completă.
Dacă o calibrare e în curs, butonul nu face nimic.

### 16. Limba *(14 limbi)*
Alege limba ecranelor, a secțiunii „De Ciocanul lui Călin” și a jurnalului CSV. Limbile apar **cu numele lor**: Romana, English, Dansk, Deutsch, Espanol, Suomi, Francais, Magyar, Italiano, Nederlands, Norsk, Polski, Portugues, Svenska.
- **Stânga/Dreapta** doar **arată** o limbă (nu o aplică; fără învârtire).
- **OK** o **aplică**, doar dacă e alta decât cea curentă.
- Dacă ieși din Setări fără OK, alegerea neaplicată se uită.
- Prima pornire e în **engleză**. La alegerea **Romanei** auzi un **bip scurt** (surpriza autorului).
- Dacă pachetul de limbă nu poate fi citit de pe card, rămâi cu textele în engleză.

*Se salvează.*

### 17. Jurnal depanare *(Da / Nu)*
Scrie un **jurnal tehnic** (`trace.txt`) pe card, util doar când se caută o defecțiune. Costă memorie și scrieri pe card, de aceea e **Nu** implicit. *Se salvează.*

### 18. Mod sigur *(îl poți doar opri)*
Dacă aplicația se **blochează**, la pornirea următoare **își oprește singură funcția suspectă** și pune acest rând pe **Da**.
- Nu-l poți pune tu pe Da.
- Îl oprești cu **OK** sau **Stânga**.
- E o măsură de siguranță: aplicația preferă să facă mai puțin, decât să se blocheze din nou.

### 19. Fond DL · 20. Fond UL · 21. Fond PMR *(doar citire)*
Zgomotul de fond **măsurat** pentru downlink, uplink și PMR, în dBm. Insigna are și un indicator cu **până la 4 bare**: zgomot mai mare, mai multe bare. Valorile se actualizează după calibrări și stau la baza pragului **Auto**. Nu le poți modifica.

### 22. Antenă *(doar citire)*
Spune **ce radio măsoară**: **Internă** (cipul din Flipper) sau **Externă** (CC1101 de pe placa de dezvoltare). Se hotărăște o singură dată, când pornește radioul. Dacă nicio placă externă nu răspunde, aplicația rămâne pe cea internă și își eliberează pinii.

### 23. Resetează setările *(buton)*
Pune **toate alegerile înapoi pe valorile implicite**, într-o singură apăsare de **OK**:
- **Mod** = Hibrid, **Scan auto** = Oprit, **Prag** = Auto, **Sensibilitate** = +6 dB, **Prag manual** = −80 dBm;
- **Alerte mute** = Nu, **Mod discret** = Nu, **Volum sirenă** = Mediu, **Custom** = Nu (sirena clasică; la *Fișier CSV* revine primul fișier din folder);
- **Jurnal CSV** = Da, **GPS** = Nu, **Jurnal depanare** = Nu;
- **Limba** = engleză.

Aplicația **șterge fișierul `settings.cfg`** (și copia lui temporară, dacă există); lipsa fișierului înseamnă exact aceste valori. **`uplink.cfg` nu se atinge** — pentru el există butonul *Șterge lista uplink*. Un `custom.cfg` rămas de la o versiune veche nu se mai citește și nu se șterge.
Lista rămâne cu cele 24 de rânduri. **Fișierele `.csv` din `sounds/` rămân pe card, neatinse.** **Cursorul rămâne pe „Resetează setările”**. Butonul arată scurt **„Resetat”** (circa 2,5 secunde) și se aude un **bip scurt de confirmare**, cu excepția cazului în care alertele erau mute sau modul discret era pornit.
Nu cere confirmare: apăsarea pe OK resetează.

### 24. De Ciocanul lui Călin *(secțiune care se deschide — ultimul rând)*
Nu schimbă nicio setare; e „cartea de vizită” a aplicației, **ultimul rând din listă**.
- **Deschidere/închidere:** **OK lung**, sau **OK de trei ori în 0,7 secunde**, doar cât rândul e selectat. Back o închide și el. Când se deschide, rândul urcă în capul ecranului și textul apare dedesubt.
- **Înăuntru:** versiunea și data build-ului, mărimea fișierului `.fap`, memoria (liberă, totală, minimul atins), firmware-ul și API-ul lui, ce radio măsoară și autorul. Derulezi cu Sus/Jos; după ultima linie, Jos te duce înapoi la primul rând (Mod). Avertismentul („funcționează cel mai bine cu o placă de dezvoltare și o antenă externă”) nu mai e aici: stă **fix, deasupra primului rând**.
- **Detalii:** textul ia memorie **doar cât stă deschis**. La deschidere aparatul vibrează scurt (o mică surpriză), dar nu în modul Discret.

---

## 5. Ce se păstrează între porniri

**Tot se salvează** (`settings.cfg`), la fiecare schimbare, și revine la următoarea pornire: modul, pragul și valorile lui (sensibilitate, prag manual), Mute, Discret, volumul sirenei, Custom și fișierul melodiei, Scan auto, jurnalul CSV, GPS, jurnalul de depanare și limba. Fișierul are 14 chei, se scrie cu fișier temporar + redenumire, iar un fișier vechi (cu `remember_mode`, `saved_mode`, cheile benzii Custom) se citește fără erori.

**Reset**: *Resetează setările* șterge `settings.cfg` și pune totul pe implicit.

Lista uplink stă separat, în `uplink.cfg`, de aceea *Șterge lista uplink* nu atinge setările, iar *Resetează setările* nu atinge lista uplink. Totul e în `/ext/apps_data/law_enforcement_sniffer/` (datele versiunii 1.x din `vine_politia` se mută automat, o singură dată).

---

## 6. Rețete rapide

| Vrei... | Setează |
|---|---|
| Să prinzi și semnale slabe | Prag = Auto, Sensibilitate = **+3 … +6 dB** |
| Mai puține alarme false | Sensibilitate = **+10 … +20 dB** |
| Un prag fix, controlat de tine | Prag = Manual, Prag manual = **−80** (ajustat după ureche) |
| Să nu deranjezi pe nimeni | Alerte mute = Da (doar LED) sau Mod discret = Da (nimic) |
| Sirenă mai tare | Volum sirenă = Mare |
| Jurnal cu poziție | Jurnal CSV = Da, GPS = Da (necesită placa de dezvoltare) |
| Să-ți amintească tot ce ai ales ieri | nimic de făcut: **toate** setările se păstrează |
| Calibrare completă periodică, fără să apeși | Scan auto = 30 / 60 / 90 m |
| Să iei totul de la capăt | **Resetează setările** (rândul 21) |

---

## 7. Limite sincere

- Aplicația măsoară **doar energie radio (RSSI)**. Nu decodează TETRA și **nu știe cine transmite sau ce se spune**.
- Banda de uplink 380–385 MHz e **sub** domeniul garantat al cipului CC1101 (387 MHz). Pe Flipper-ul autorului s-a recepționat 381 MHz, dar **alte exemplare nu sunt garantate**.
- Filtrul de 58 kHz vede și canalele vecine ale unei purtătoare foarte puternice.
- Sirena, vibrația și bip-ul pentru Romana nu au fost încă confirmate pe aparat; verifică-le înainte să te bazezi pe ele.

Detalii: `KNOWN_ISSUES.md`.
