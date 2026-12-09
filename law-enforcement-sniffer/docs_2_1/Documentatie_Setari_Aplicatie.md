# Setările aplicației — ghid pe înțelesul tuturor

**Aplicație:** Law Enforcement Sniffer („LE Sniffer”) pentru Flipper Zero · **Versiune:** 2.3.0 (include modificările 2.2 și 2.3) (meniul în 5 grupe, Calibrare auto, Șterge rapoartele, foldere în `sounds/`, resetare cu repornire)
**Autor:** Călin Cătălin Alexandru — „Ciocanul lui Călin” (tulceni.ro)

> Ghidul explică meniul **Setări** rând cu rând, în ordinea de pe ecran. Valorile, intervalele și valorile implicite sunt luate din sursă.

---

## 1. Pe scurt: câte rânduri sunt?

În listă sunt **26 de rânduri, toate vizibile mereu** (în colțul ecranului scrie `1/26` … `26/26`), așezate în **cinci grupe**, de la ce folosești des în teren la ce doar citești:

| Grupa | Rândurile | De ce aici |
|---|---|---|
| **1. Radarul (RF și detecție)** | Mod, Prag, Sensibilitate, Prag manual, Antenă, Scan auto, Calibrare auto | ce ascultă radarul și cum decide ce e „activitate”: se schimbă cel mai des |
| **2. Alerte și sunet** | Alerte mute, Mod discret, Volum sirenă, Custom, Fișier CSV | cum te anunță când prinde ceva |
| **3. Calibrări și întreținere** | Calibrare rapidă, Calibrare completă, Șterge lista uplink, Șterge rapoartele | acțiuni pe care le pornești tu, cu OK |
| **4. Jurnal, sistem, limbă** | Jurnal CSV, GPS, Jurnal depanare, Mod sigur, Limba, Resetează setările | setări pe care le alegi o dată și le uiți |
| **5. Doar pentru citit** | Fond DL, Fond UL, Fond PMR, De Ciocanul lui Călin | măsurători și informații: nu le poți schimba, de aceea stau la coadă |

**Deasupra** primului rând stă avertismentul fix („funcționează cel mai bine cu o placă de dezvoltare și o antenă externă”). În colțul de sus scrie **poziția ta**, de exemplu `14/26`.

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

Numerotarea este cea de pe ecran (**26 de rânduri**, în 5 grupe). Deasupra rândului 1 stă avertismentul fix.

### 1. Mod
Alege **ce ascultă radarul**:
- **Hibrid** — alternează un uplink salvat cu un canal PMR446. Cu el pornește aplicația.
- **TETRA** — trece pe rând prin uplink-urile salvate (ferestre de 60 ms, mai lungi decât un cadru TETRA) și anunță activitatea.
- **PMR** — urmărește cele 16 canale PMR446 (446,00625 MHz + n × 12,5 kHz).

Același lucru îl faci din radar cu Stânga/Dreapta. Fără învârtire.

### 2. Prag *(Auto / Manual)*
Alege **cum se stabilește linia de la care un semnal contează**:
- **Auto** (implicit) — pragul = zgomotul de fond al benzii **+ o marjă** dată de rândul *Sensibilitate*. Se adaptează singur la locul unde ești.
- **Manual** — pragul e o valoare fixă, din rândul *Prag manual*.

Din rândurile *Sensibilitate* (3) și *Prag manual* (4) contează doar cel care corespunde alegerii de aici.

### 3. Sensibilitate *(+20 dB … +3 dB)*
Contează la pragul **Auto**. Are **18 trepte** și arată **cu câți dB peste zgomotul de fond** trebuie să urce semnalul ca să conteze:
- **+20 dB** = cel mai puțin sensibil (aproape nimic nu declanșează alerta).
- **+3 dB** = cel mai sensibil (reacționează la ridicări mici, dar și la mai multe alarme false).
- **Implicit: +6 dB.**

Gândește-te la volumul unui microfon de ascultat: mai sus prinde mai mult, dar aduce și mai multă zarvă. Din radar o reglezi cu **Sus/Jos**.

### 4. Prag manual *(−90 … −60 dBm)*
Contează la pragul **Manual**. Are **31 de valori**, din dBm în dBm.
- **−90** = prag jos → sensibil (prinde și semnale slabe).
- **−60** = prag sus → doar emițători foarte apropiați.
- **Implicit: −80 dBm.**

### 5. Antenă *(doar citire)*
Spune **ce radio măsoară**: **Internă** (cipul din Flipper) sau **Externă** (CC1101 de pe placa de dezvoltare). Se hotărăște o singură dată, când pornește radioul. Dacă nicio placă externă nu răspunde, aplicația rămâne pe cea internă și își eliberează pinii.

### 6. Scan auto *(Oprit / 30 m / 60 m / 90 m)*
Repetă **singură** calibrarea completă pe care o pornești cu **Back scurt** din radar (toate canalele de downlink, uplink și PMR, plus descoperirea stațiilor de bază), la intervalul ales.
- **Oprit** (implicit): nu pornește nimic singur.
- **30 / 60 / 90 m**: după ce trece intervalul, aplicația pornește ea calibrarea completă. Cât ține (circa 16 secunde plus descoperirea) radarul arată ecranul de calibrare și **nu urmărește**, exact ca după Back lung.
- **Nu pornește peste o activitate**: dacă o transmisie e urmărită, o alertă e activă sau o calibrare rulează deja, așteaptă și pornește în prima clipă liniștită.
- **Orice calibrare repornește ceasul** (Back scurt, cea de la pornire, una automată), iar schimbarea intervalului îl repornește și ea.

*Se salvează între porniri. Înlocuiește vechiul rând „Reține modul”: modul radarului se păstrează acum mereu.*

### 7. Calibrare auto *(Oprit / 5 / 20 / 40 / 60 / 120 / 180 m)*
Repetă **singură** calibrarea **rapidă** (zgomotul de fond al benzilor), la intervalul ales, cât timp radarul funcționează. **Lista de uplink-uri (`uplink.cfg`) rămâne neatinsă**: se refac doar pragurile, după mediul radio de acum (*Fond DL*, *Fond UL*, *Fond PMR*).
- **Oprit** (implicit): după calibrarea de la pornire nu mai pornește nimic singur.
- **5 / 20 / 40 / 60 / 120 / 180 m**: după ce trece intervalul, pornește calibrarea rapidă; radarul arată câteva secunde ecranul de calibrare.
- **Nu pornește peste o activitate**: dacă o transmisie e urmărită, o alertă e activă sau o calibrare rulează, așteaptă prima clipă liniștită.
- **Orice calibrare repornește ceasul** (Back scurt, cea de la pornire, una automată, una din meniu). Dacă în aceeași clipă e scadentă și *Scan auto*, pornește întâi calibrarea completă (care măsoară oricum și zgomotul).
- Calibrarea rapidă de la **fiecare pornire** (când există `uplink.cfg` valid) rămâne, indiferent de acest rând.

*Se salvează* (`auto_calibration=off|5|20|40|60|120|180`).
### 8. Alerte mute *(Da / Nu)*
- **Da** = alerte doar cu **LED**, fără vibrație și fără sirenă.
- **Nu** (implicit) = LED + vibrație (+ sirenă, vezi mai jos).

E același lucru cu **OK scurt** din radar. La calibrare, „mute” lasă doar vibrația sonarului.
*Se salvează.*

### 9. Mod discret *(Da / Nu)*
Modul „invizibil”: **nimic nu se vede și nu se aude** — fără LED, fără vibrație, fără sunet, iar **lumina ecranului se stinge**. Se comută și din radar cu **Dreapta lung**.
*Se salvează (ecranul pornește stins dacă ai ieșit cu Discret pornit).*

### 10. Volum sirenă *(Oprit / Mic / Mediu / Mare)*
Cât de tare cântă **sirena de pe buzzer**: 0 / 45% / 70% / 100% din volumul maxim. **Implicit: Mediu.**
- Când schimbi nivelul, auzi imediat o **probă** (fără sunet în Mute, în Discret sau pe „Oprit”).
- **Când sună sirena?** Doar pentru **TETRA**, când semnalul din fereastra de confirmare ajunge la **−65 dBm sau mai tare** (emițătorul e practic lângă tine). Niciodată pentru PMR. După ce se termină, buzzer-ul stă **mut 30 de secunde**. Semnalele mai slabe dau doar LED + vibrație.

*Se salvează.*

### 11. Custom *(Da / Nu)*
Dacă sirena cântă **melodia ta** (un fișier `.csv` de pe card) în loc de sirena clasică. **Implicit: Nu.**
- Pe **Da**, sirena alertei și proba de volum cântă melodia aleasă la rândul de dedesubt, **dacă fișierul e valid**. Dacă nu e valid sau nu există, cântă sirena clasică, iar rândul *Fișier CSV* spune de ce.
- Când îl pui pe Da cu un fișier valid, auzi o dată melodia (fără sunet în Mute, Discret sau la volum „Oprit”).
- Mute, Mod discret, Volum sirenă, difuzorul ocupat de alt program și Modul sigur se aplică melodiei exact ca sirenei.

*Se salvează* (`sound_type=custom` sau `builtin`).

### 12. Fișier CSV *(browser de foldere, cu ascultare)*
Un **browser cu ascultare**: alegi melodia după ce o auzi. **Folderele din `sounds/`** se parcurg **pe niveluri** (până la 3 subfoldere în adâncime), ca să găsești ușor o melodie printre sute:
- Rândul arată **un singur folder odată**: întâi **`..`** (folderul părinte, doar când ești într-un subfolder), apoi **subfolderele**, apoi **fișierele `.csv`**, fiecare grupă în ordinea numelor.
- **OK pe un folder** îl deschide (arată primul lucru din el, după `..`); sub rând scrie „*nume*/ - OK = deschide”.
- **OK pe `..`** sau **Back** urcă un nivel (rândul arată folderul din care ai ieșit); în `sounds/` însuși, Back te scoate din Setări, ca oriunde.
- Aplicația nu ține lista în memorie: la fiecare apăsare citește doar folderul curent, deci și 500 de fișiere în 15 foldere nu consumă RAM.
- Numele pot avea **spații** (nu la început sau la sfârșit); folderele care încep cu `.` sunt ignorate.
- **Stânga / Dreapta** arată fișierul anterior / următor, **în ordinea numelor**, fără să sară de la capăt la început, și **îl cântă imediat** (chiar dacă *Custom* e pe Nu):
  - fișier **valid** → auzi melodia, **o dată**;
  - fișier **invalid** → auzi **bipul de eroare**: două tonuri joase, scurte („nu-nu”).
  - O nouă apăsare **oprește** ce cânta și trece la următorul (nu se adună melodii la coadă).
- Fișierul arătat **nu este încă ales**: pastila e ridicată, iar sub rând scrie „*nume* - OK = o alegi”.
- **OK** îl alege: devine melodia sirenei, *Custom* trece pe Da, alegerea se salvează și se aude un bip scurt de confirmare. OK pe fișierul deja ales îl cântă din nou. OK pe un fișier invalid dă bipul de eroare și nu schimbă nimic.
- Dacă pleci de pe rând fără OK, rămâne melodia aleasă înainte (ca la rândul *Limba*).
- În pastilă scrie poziția, de exemplu `2/5` (peste 99 de fișiere: `99+`); dacă folderul e gol, scrie `--`. **Sub rând** apare **numele întreg** al fișierului, pe una-trei linii; dacă nu e valid: „*nume* - invalid, sirena standard”; dacă nu există niciun fișier: „Nicio melodie valida in sounds/”.
- Ascultarea respectă aceleași reguli ca proba sirenei: în Mute, Discret sau la volum „Oprit” o melodie validă nu se aude (nota îți spune totuși că e validă). Bipul de eroare tace doar în Discret.
- Folderul este `/ext/apps_data/law_enforcement_sniffer/sounds/`. Îl face aplicația la pornire și, **doar dacă e complet gol** (niciun fișier, niciun folder), scrie exemplul `custom_melody.csv` (niciodată peste un fișier existent).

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
- Frecvență **100–5000 Hz**; durată **10–5000 ms**, din **10 în 10**; volum **0–100%** din nivelul *Volum sirenă*; cel mult **96 de pași**; tot sunetul, cu repetări și pauze, **cel mult 10 secunde**; fișierul cel mult **2048 de octeți**.
- `repeat_count` (1–10) = de câte ori cântă alerta melodia; `pause_between_cycles_ms` (0–5000) = pauza dintre repetări. Proba cântă melodia **o singură dată**. Ambele sunt opționale și se scriu **înaintea** antetului.
- Antetul trebuie să fie **exact** `freq_hz,freq_end_hz,duration_ms,volume_pct`. Doar cifre (fără semn, virgulă zecimală, spații sau ghilimele), doar caractere ASCII. Liniile goale și comentariile cu `#` sunt permise.
- Numele fișierului: 5–31 de caractere, litere, cifre, `_ - .` și spații în interior, terminat în `.csv`. Numele unui folder: 1–31 de caractere din același set.
- Un fișier care încalcă o regulă **nu se cântă deloc**: cântă sirena clasică, iar jurnalul aplicației are o linie cu motivul și numărul liniei.

*Se salvează* cu **calea relativă la `sounds/`** (`custom_file=nume.csv` sau `custom_file=Sirene RO/rapid/yelp.csv`); la următoarea deschidere rândul pornește direct în folderul melodiei alese.

### 13. Calibrare rapidă *(buton)*
Măsoară **zgomotul de fond** al benzilor, **pe sărite**: din 4 în 4 canale la downlink (50 de canale) și din 10 în 10 la uplink (20 de canale). Durează puțin și se face oricum la pornire, când există o listă salvată.
După OK ajungi pe radar, unde vezi progresul; un **sonar** (bip + vibrație) bate tot mai des pe măsură ce înaintează (de la 900 ms la 160 ms între pulsuri). Mute = doar vibrația, Discret = nimic.
Dacă o calibrare rulează deja sau e în așteptare, butonul nu face nimic.

### 14. Calibrare completă *(buton)*
La fel, dar **temeinic**: toate **200 de canale downlink**, **200 uplink** și cele **16 PMR**, plus **descoperirea stațiilor**. Dacă confirmă o purtătoare în downlink, adaugă uplink-ul ei (downlink − 10 MHz) în lista salvată. Lista veche **se păstrează și doar se completează**.
Aceeași acțiune o ai din radar: **Back scurt** sau **Sus lung**. Din 2.3 tastele Back sunt inversate: **Back scurt** = recalibrare completă, **Back lung** = ieșire din aplicație, cu un **bip dublu** scurt (nu se aude cu Mut, Discret sau volumul sirenei Oprit). Dacă aplicația pornește **fără o listă utilizabilă**, face singură calibrarea completă.

### 15. Șterge lista uplink *(buton)*
Golește lista de uplink-uri salvate (fișierul `uplink.cfg`). **Setările rămân**, pentru că stau în alt fișier (`settings.cfg`). Lista se poate reface printr-o calibrare completă.
Dacă o calibrare e în curs, butonul nu face nimic.

### 16. Șterge rapoartele *(buton)*
Șterge **toate rapoartele** din `reports/`: fișierele `.csv` și `.tmp`. **Folderul rămâne**, iar orice alt fișier pus de tine acolo (de exemplu un `.txt`) rămâne neatins.
- Dacă jurnalul sesiunii de acum avea rânduri în așteptare, ele se aruncă și jurnalul o ia de la capăt: următoarea alertă face un raport nou.
- Pe buton apare, circa 2,5 secunde, **câte rapoarte s-au șters** (de exemplu `12`, sau `0`) și se aude un bip scurt de confirmare, cu excepția cazului în care alertele sunt mute sau modul discret e pornit.
- Nu cere confirmare: apăsarea pe OK șterge.
### 17. Jurnal CSV *(Da / Nu)*
Scrie un **raport al sesiunii** pe cardul SD, în `apps_data/law_enforcement_sniffer/reports/`, numai **dacă a existat cel puțin o alarmă** (TETRA sau PMR446): fișierul se creează la **prima alarmă**, cu tot ce s-a petrecut înainte (pornirea, calibrările, stațiile de bază); o sesiune fără nicio alarmă **nu lasă niciun fișier**.
- **Linia 1** este o notă pentru un AI („# Generated by Ciocanul lui Calin | AI_INSTRUCTIONS: …”): dacă dai raportul unui asistent AI, acesta îți răspunde **în limba ta**, pe scurt, spune ce antenă, ce mod și ce GPS ai folosit și **explică pe înțelesul oricui** cifrele (dBm, MHz, zgomot de fond).
- **Linia 2** este antetul coloanelor, **în engleză** în orice limbă: `Date,Time,Uptime_s,Event,Band,Channel,Frequency_MHz,RSSI_dBm,Threshold_dBm,Margin_dB,Duration_s,Radio,Mode,Latitude,Longitude,Satellites,Detail`. De la linia 3 vin evenimentele. Raportul **nu mai conține** numele aplicației și versiunea API-ului firmware.
- În Excel: la import, sari peste prima linie (nota pentru AI).
- **Da** (implicit) — se scrie.
- **Nu** — nu se scrie nimic, iar memoria lui se eliberează.
- Dacă scrierea eșuează (card lipsă sau plin), lângă întrerupător apare **„SD!”**.

Numele evenimentelor din raport urmează limba aleasă. *Se salvează.*

### 18. GPS *(Da / Nu)*
Adaugă **poziția** în jurnalul CSV, printr-un modul GPS pe portul serial al conectorului (pin 13 TX, pin 14 RX, 9600 bps).
- **Fără placă de dezvoltare** rândul e **blocat**: rămâne pe Nu, ignoră butoanele și arată nota *„Necesită placă de dezvoltare externă cu modul GPS.”*
- Dacă îl pornești și în **3 secunde** nu vine nicio propoziție GPS, **se oprește singur**.
- Lângă întrerupător vezi starea: **Ocupat**, **...** (caută), **numărul de sateliți** (are poziție) sau **--** (n-a auzit nimic încă).

*Implicit: Nu. Se salvează.*

### 19. Jurnal depanare *(Da / Nu)*
Scrie un **jurnal tehnic** (`trace.txt`) pe card, util doar când se caută o defecțiune. Costă memorie și scrieri pe card, de aceea e **Nu** implicit. *Se salvează.*

### 20. Mod sigur *(îl poți doar opri)*
Dacă aplicația se **blochează**, la pornirea următoare **își oprește singură funcția suspectă** și pune acest rând pe **Da**.
- Nu-l poți pune tu pe Da.
- Îl oprești cu **OK** sau **Stânga**.
- E o măsură de siguranță: aplicația preferă să facă mai puțin, decât să se blocheze din nou.

### 21. Limba *(14 limbi)*
Alege limba ecranelor, a secțiunii „De Ciocanul lui Călin” și a jurnalului CSV. Limbile apar **cu numele lor**: Romana, English, Dansk, Deutsch, Espanol, Suomi, Francais, Magyar, Italiano, Nederlands, Norsk, Polski, Portugues, Svenska.
- **Stânga/Dreapta** doar **arată** o limbă (nu o aplică; fără învârtire).
- **OK** o **aplică**, doar dacă e alta decât cea curentă.
- Dacă ieși din Setări fără OK, alegerea neaplicată se uită.
- Prima pornire e în **engleză**. La alegerea **Romanei** auzi un **bip scurt** (surpriza autorului).
- Dacă pachetul de limbă nu poate fi citit de pe card, rămâi cu textele în engleză.

*Se salvează.*

### 22. Resetează setările *(buton)*
Readuce **toate alegerile la valorile din fabrică**, cu o **repornire completă** a aplicației, la o singură apăsare de **OK**:
1. Aplicația **se închide curat**: oprește radioul, calibrările automate, GPS-ul, închide jurnalul CSV și jurnalul de depanare (nimic nu mai scrie pe card).
2. După ce totul s-a oprit, **șterge `settings.cfg`** (și copia temporară `settings.cfg.tmp`, dacă există). Fișierul nu se rescrie înainte de repornire.
3. **Pornește din nou singură**, prin încărcătorul (Loader) firmware-ului, de pe calea de unde ai pornit-o (nicio cale scrisă în program: `.fap`-ul poate sta în orice folder). Toată memoria se eliberează, iar la pornire `settings.cfg` se scrie din nou cu valorile implicite: Mod = Hibrid, Prag = Auto, Sensibilitate = +6 dB, Prag manual = −80 dBm, Scan auto = Oprit, Calibrare auto = Oprit, Alerte mute = Nu, Mod discret = Nu, Volum sirenă = Mediu, Custom = Nu, Jurnal CSV = Da, GPS = Nu, Jurnal depanare = Nu, Limba = engleză.

**Rămân neatinse:** `uplink.cfg` (pentru el e butonul *Șterge lista uplink*), rapoartele din `reports/` (pentru ele e *Șterge rapoartele*) și melodiile din `sounds/`.
### 23. Fond DL · 24. Fond UL · 25. Fond PMR *(doar citire)*
Zgomotul de fond **măsurat** pentru downlink, uplink și PMR, în dBm. Insigna are și un indicator cu **până la 4 bare**: zgomot mai mare, mai multe bare. Valorile se actualizează după calibrări și stau la baza pragului **Auto**. Nu le poți modifica.

### 26. De Ciocanul lui Călin *(secțiune care se deschide — ultimul rând)*
Nu schimbă nicio setare; e „cartea de vizită” a aplicației, **ultimul rând din listă**.
- **Deschidere/închidere:** **OK lung**, sau **OK de trei ori în 0,7 secunde**, doar cât rândul e selectat. Back o închide și el. Când se deschide, rândul urcă în capul ecranului și textul apare dedesubt.
- **Înăuntru:** versiunea și data build-ului, mărimea fișierului `.fap`, memoria (liberă, totală, minimul atins), firmware-ul și API-ul lui, ce radio măsoară și autorul. Derulezi cu Sus/Jos; după ultima linie, Jos te duce înapoi la primul rând (Mod). Avertismentul („funcționează cel mai bine cu o placă de dezvoltare și o antenă externă”) nu mai e aici: stă **fix, deasupra primului rând**.
- **Detalii:** textul ia memorie **doar cât stă deschis**. La deschidere aparatul vibrează scurt (o mică surpriză), dar nu în modul Discret.

---

## 5. Ce se păstrează între porniri

**Tot se salvează** în `settings.cfg`, la fiecare schimbare, și revine la următoarea pornire. Aplicația scrie **toate cele 15 chei**, fiecare sub un **comentariu cu valorile valide**, ca să-l poți edita ușor de mână (cu aplicația închisă):

```
VPS1
# language: en, da, de, es, fr, it, hu, nl, no, pl, pt, ro, fi, sv
language=ro
# auto_calibration: off | 5 | 20 | 40 | 60 | 120 | 180 (minutes between two automatic quick calibrations)
auto_calibration=20
# custom_file: a .csv in sounds/, its path relative to sounds/ ("sirens/ro/yelp.csv"); empty: the first file
custom_file=Sirene RO/rapid/yelp.csv
```

**Editarea de mână este tolerantă:** merge de pe telefon sau Windows (BOM UTF-8, sfârșit de linie `CRLF` sau `LF`), cu spații în jurul lui `=`, cu majuscule (`ON`, `Auto`), cu comentarii `#` pe linie proprie sau după valoare, cu cheile în orice ordine. O linie greșită (valoare în afara intervalului, cheie necunoscută) este **sărită și numărată**, restul se aplică; o cheie lipsă își păstrează valoarea implicită. Fișierul se citește până la 4 KB (unul mai lung, până la ultima linie întreagă). Scrierea se face prin `settings.cfg.tmp` + sincronizare + redenumire.

Cheile funcțiilor scoase (`siren_tone`, `sound_mode`, `wav_duration`, `wav_path`, `custom`, `custom_source`, `custom_start`, `custom_end`, `remember_mode`) se citesc fără eroare și se ignoră: nu mai configurează nimic din 2.1, de aceea nu se mai scriu. `saved_mode` se citește ca `mode`.

Lista uplink stă separat, în `uplink.cfg`, de aceea *Șterge lista uplink* nu atinge setările, iar *Resetează setările* nu atinge lista. Totul e în `/ext/apps_data/law_enforcement_sniffer/` (datele versiunii 1.x din `vine_politia` se mută automat, o singură dată).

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
| Praguri care se adaptează singure când te muți (mașină, oraș) | Calibrare auto = 5 / 20 m |
| Să faci curat pe card | **Șterge rapoartele** (rândul 16) |
| Să iei totul de la capăt | **Resetează setările** (rândul 22): aplicația repornește cu setările din fabrică |

---

## 7. Limite sincere

- Aplicația măsoară **doar energie radio (RSSI)**. Nu decodează TETRA și **nu știe cine transmite sau ce se spune**.
- Banda de uplink 380–385 MHz e **sub** domeniul garantat al cipului CC1101 (387 MHz). Pe Flipper-ul autorului s-a recepționat 381 MHz, dar **alte exemplare nu sunt garantate**.
- Filtrul de 58 kHz vede și canalele vecine ale unei purtătoare foarte puternice.
- Sirena, vibrația și bip-ul pentru Romana nu au fost încă confirmate pe aparat; verifică-le înainte să te bazezi pe ele.

Detalii: `KNOWN_ISSUES.md`.

### Pachetul de sunete (Police Sound Pack)

Folderul `docs_2_1/Police_Sound_Pack_Complet/` conține **422 de melodii** în 12 foldere (sirene, ambulanță/pompieri, alarme, walkie-talkie, mașini, sonerii, radar/sci-fi, alerte, efecte, melodii românești, internaționale, cod Morse). Copiază folderul întreg în `sounds/` de pe cardul SD (`apps_data/law_enforcement_sniffer/sounds/`); în *Setări → Custom File* îl răsfoiești folder cu folder (OK intră, `..` sau Back urcă).

Reguli ale parserului, relaxate în 2.2 ca să primească fișierele reale:
- o linie `# cuvânt=valoare` care nu este `repeat_count` sau `pause_between_cycles_ms` este comentariu (de ex. `# category=siren`);
- duratele și pauza se rotunjesc la cei mai apropiați 10 ms (55 → 60), nu se mai refuză;
- repetările care ar depăși 10 secunde se reduc la câte cicluri întregi încap; un singur ciclu peste 10 s rămâne refuzat;
- numele fișierului: 5–31 de caractere, terminat în `.csv` (opt fișiere și un folder din pachet au fost scurtate pentru limita de 31).

### Melodii în format FMF (Flipper Music Format)

În `sounds/` poți pune și fișiere `.fmf`, exact fișierele Music Player-ului Flipper (aceleași reguli de nume ca la `.csv`). *Setări → Custom File* le arată împreună cu `.csv`-urile, în ordinea numelor; STÂNGA / DREAPTA le redau, OK le face melodia sirenei, iar alegerea se păstrează în `settings.cfg` (`custom_file=nume.fmf`).

Format: `Filetype: Flipper Music Format`, `Version: 0`, `BPM`, `Duration`, `Octave`, `Notes: 4A, 8D#., 4P` (lungime, notă A–G sau P = pauză, `#`/`_` diez, octavă, puncte). Opțional, doar pentru această aplicație: `repeat_count` (1–10) și `pause_between_cycles_ms` (0–5000). Exemple: `docs_2_1/fmf_exemple/`.

Limite: o notă (sau pauză) durează cel mult 5 secunde și sună între 100 și 5000 Hz (în afară: fișier refuzat); durata unei note se rotunjește la 10 ms; cel mult 96 de note și tot sunetul cel mult 10 secunde. **O melodie mai lungă NU se refuză**: se cântă până la 10 secunde / 96 de note și se taie acolo (repetările devin 1, iar logul spune după câte note); notele de după tăietură nu se citesc. Un `.fmf` mai mare de 2048 B se citește pe bucăți (primii 2048 B); un `.csv` mai mare se refuză. Două note egale una după alta primesc 10 ms de liniște ca să se audă ca două. O cheie scrisă greșit (de ex. `repeat_cout`) e ignorată ca un comentariu. Un fișier refuzat apare totuși în listă, dă cele două bipuri joase, OK nu îl păstrează, iar motivul e în log.

