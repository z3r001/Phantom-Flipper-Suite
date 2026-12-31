# TETRA Sniffer: ghidul butoanelor și al setărilor

**Versiunea 2.6.1**, pentru Flipper Zero cu firmware Momentum · **Călin Cătălin Alexandru**, „Ciocanul lui Călin” · [tulceni.ro](https://tulceni.ro)

Pe ecranele în română aplicația se numește **Vine Poliția PRO**. Până la 2.5 fișierul ei era `law_enforcement_sniffer.fap`: șterge-l după ce pui
`tetra_sniffer.fap`. Setările, melodiile și rapoartele se mută singure la prima pornire. Ghidul ia butoanele, sunetele și cele 28 de rânduri din Setări pe rând,
în ordinea de pe ecran, cu valorile reale din program.

---

## 1. Butoanele pe radar

| Buton | Apăsare scurtă | Ținut apăsat |
|---|---|---|
| **Sus** | modul anterior | lista de butoane |
| **Jos** | modul următor | Mod discret pornit / oprit |
| **Stânga / Dreapta** | detecția mai veche / mai nouă | mai puțin / mai sensibil, treaptă cu treaptă |
| **OK** | mut pornit / oprit; de trei ori repede: Mod discret | deschide Setările |
| **Back** | calibrare completă | ieși din aplicație |

- Modurile sunt trei: Hibrid, TETRA, PMR. Se opresc la capete: Sus pe Hibrid și Jos pe PMR nu fac nimic.
- La pragul Manual, Stânga / Dreapta ținute mută pragul însuși, câte 1 dBm.
- Cât rulează o calibrare răspund doar OK scurt și, ținute, Sus, Jos și Back.
- „De trei ori repede” înseamnă cel mult 0,4 secunde între două apăsări. Primele două comută mutul, a treia îl pune la loc și comută
  Modul discret.

### Prima pornire

Nu trebuie să înveți tabelul: la prima pornire aplicația îl arată singură, pe două pagini scurte. Prima spune ce fac butoanele apăsate scurt,
a doua ce fac ținute. Orice buton trece mai departe și nu face altceva. Între timp, în spate, radioul se calibrează.

Lista vine de la sine o singură dată. Apare o dată și după actualizarea la 2.5, pentru că butoanele s-au schimbat. Ca s-o revezi, ține
apăsat Sus.

### Lista de detecții

Stânga și Dreapta te plimbă prin ultimele 16 transmisii ale sesiunii: canalul, cât de tare s-a auzit, la ce oră și cât a durat. Dacă încă se
vorbește, scrie „In emisie”. Te întorci la radar cu OK, cu Back, cu Dreapta de pe cea mai nouă sau dacă nu apeși nimic opt secunde. O alertă
nouă închide lista singură.

## 2. Ce auzi și când

| Sunet | Când |
|---|---|
| Sirena, trei „fluierături” care urcă (1,2 secunde), sau melodia ta | o stație TETRA foarte aproape: −65 dBm sau mai tare |
| Bip dublu de walkie-talkie (1000 Hz, apoi 1500 Hz) | o stație PMR446 foarte aproape: −65 dBm sau mai tare |
| Un bip scurt (2000 Hz) | s-au deschis Setările |
| Un bip scurt, mai jos (1500 Hz) | s-au închis Setările |
| Bip dublu scurt (1800 Hz) | ai ieșit din aplicație |
| Bipuri care se îndesesc, cu vibrație | rulează o calibrare; ritmul spune cât mai e |
| Două bipuri joase | fișierul arătat la *Fișier sunet* nu e o melodie validă |

Sunetul vine și mai târziu, dacă o transmisie care a început departe se apropie. După o sirenă, banda TETRA tace 30 de secunde; după un bip de walkie-talkie, banda PMR tace 30 de secunde. Fiecare își numără pauza ei,
așa că un walkie-talkie nu mai ține sirena pe loc. Semnalele mai slabe se anunță doar cu LED și vibrație.

Sirena, bipul de walkie-talkie, cele două bipuri ale Setărilor și cel de ieșire țin cont de **Alerte mute**, de **Mod discret** și de
**Volum sirenă**; cu alertele pe mut, calibrarea rămâne doar cu vibrația. Difuzorul tace și când Flipperul e în **Stealth Mode**-ul lui
propriu (meniul de blocare). Bipurile Setărilor nu se pun peste o alertă: dacă sună sirena, se aude doar ea.

## 3. Cum te miști prin Setări

Intri ținând apăsat **OK** pe radar și ieși cu **Back**.

| Buton | Ce face |
|---|---|
| **Sus / Jos** | rândul de deasupra / de dedesubt; scurt, sare de la un capăt la celălalt; ținut, derulează și se oprește la capete |
| **Stânga / Dreapta** | valoarea anterioară / următoare, fără să se învârtă |
| **OK** | comută un întrerupător, pornește o acțiune |
| **OK ținut** | pe ultimul rând: deschide sau închide „De Ciocanul lui Călin” |
| **Back** | închide secțiunea deschisă, urcă un folder la *Fișier sunet*, altfel te întoarce la radar |

În colțul din dreapta sus scrie poziția ta, de exemplu `14/28`. Sus de tot, deasupra primului rând, stă avertismentul: aplicația merge cel
mai bine cu o placă de dezvoltare și o antenă externe.

## 4. Mic dicționar

- **dBm**: cât de tare e un semnal radio. Numerele sunt negative: −60 e mai tare decât −90, deci emițătorul e mai aproape.
- **Zgomot de fond**: cât „fâșâie” banda când nu emite nimeni.
- **Prag**: linia peste care un semnal contează.
- **Uplink**: canalul pe care stația portabilă vorbește cu releul. **Downlink**: canalul releului. La TETRA, uplink = downlink − 10 MHz.
- **TETRA**: radioul digital al serviciilor. **PMR446**: walkie-talkie-urile fără licență, 16 canale.

Aplicația măsoară doar cât de tare e semnalul. Nu descifrează, nu ascultă, nu înregistrează voci și nu emite.

## 5. Rând cu rând

### Primul rând

**1. Citește rapoarte**. Citești rapoartele chiar pe Flipper, fără calculator. **OK** deschide direct cel mai nou raport, pe tot ecranul, **Stânga / Dreapta** trec la cel mai
nou / mai vechi, **Sus / Jos** derulează, **Back** închide. La fiecare raport simți o vibrație scurtă; la capăt de listă, nimic.
Sus scrie data și al câtelea e, sub ea numele fișierului, apoi câte detecții au fost, apoi fiecare, cu cea mai nouă prima:

```text
25.12.2026 14:07 (1/12)
2026-12-25_14-07-09
Detectii: 2
14:32 TETRA 381.2125
12 s, semnal puternic
14:20 PMR CH 3
2 min 5 s, semnal slab
```

Ora e cea la care a început. Vezi ultimele 24, restul sunt numărate la sfârșit. „Puternic” înseamnă −65 dBm sau mai tare, „mediu” cel puțin −85. E puterea
semnalului, nu o distanță.

### Radarul

**2. Raport NFC** (Da / Nu, implicit Da). Cât timp e deschis un raport, Flipperul e și un tag NFC, iar în bara de sus scrie „Atinge cu telefonul”.
Lipești telefonul de Flipper și raportul se deschide pe el, într-o pagină care te întreabă dacă îl salvezi. *Da, salvează* pune în telefon chiar fișierul
`.csv` de pe card. Raportul stă în link, după `#`, iar partea aia browserul n-o trimite nicăieri: site-ul nu-l primește.

Prima dată pagina are nevoie de internet, apoi se deschide și fără. Dacă nu ai deloc semnal, apasă **OK** pe raportul deschis: în bară apare `TXT` și telefonul
primește textul simplu; pe iPhone îți trebuie pentru asta o aplicație de NFC. După ce telefonul a citit tot, Flipperul vibrează scurt și apare o bifă.
Un raport foarte lung ajunge fără rândurile cele mai vechi, iar pagina spune câte lipsesc. Cât citește telefonul, o secundă sau două, radarul stă.

**3. Mod** (Hibrid / TETRA / PMR). Ce ascultă radarul. *Hibrid* trece pe rând de la uplinkurile salvate la canalele PMR; *TETRA* stă doar pe
uplinkurile salvate; *PMR* doar pe cele 16 canale PMR446. Aplicația pornește în modul în care ai lăsat-o.

**4. Prag** (Auto / Manual). *Auto* așază pragul deasupra zgomotului de fond din locul în care ești. *Manual* folosește o valoare fixă.

**5. Sensibilitate** (+20 dB … +3 dB, implicit +6 dB). La pragul Auto: cu cât trebuie să iasă semnalul din zgomot. +3 dB prinde și
semnale slabe, dar și mai multe alarme false; +20 dB anunță aproape numai ce e lângă tine. O stație TETRA e recunoscută și sub pragul de pe
ecran, după felul în care emite: rafale scurte, mereu în același loc. Pe radar: Stânga / Dreapta ținute.

**6. Prag manual** (−90 … −60 dBm, implicit −80). La pragul Manual. −90 prinde mai mult, −60 doar emițătoare foarte apropiate.

**7. Antenă** (doar de citit). Ce radio măsoară: *Internă*, cel din Flipper, sau *Externă*, un modul CC1101 pus pe pini. Aplicația îl găsește
singură la pornire. Dacă modulul se desprinde, trece pe radioul intern și face o calibrare rapidă.

**8. Scan auto** (Oprit / 30 / 60 / 90 minute, implicit Oprit). Repetă singură calibrarea completă. Durează vreo 7 secunde, timp în care
radarul nu urmărește nimic. Nu pornește peste o transmisie sau peste o alertă: așteaptă prima clipă de liniște.

**9. Calibrare auto** (Oprit / 5 / 20 / 40 / 60 / 120 / 180 minute, implicit Oprit). Repetă singură calibrarea rapidă, cam două secunde. Bună
când te muți dintr-un loc în altul: pragurile se așază după zgomotul de acolo. Lista de uplinkuri rămâne neatinsă.

### Alertele și sunetul

**10. Alerte mute** (Da / Nu). *Da* lasă doar LED-ul. Pe radar: OK scurt.

**11. Mod discret** (Da / Nu). Fără LED, fără vibrație, fără sunet, cu lumina ecranului stinsă. Radarul urmărește mai departe și scrie
raportul. Pe radar: Jos ținut sau OK de trei ori repede.

**12. Volum sirenă** (Oprit / Mic / Mediu / Mare, implicit Mediu). Cât de tare se aud sirena, bipul de walkie-talkie și bipurile de la Setări și de la
ieșire. Când îl schimbi, auzi pe loc o probă.
La *Oprit* rămân LED-ul și vibrația.

**13. Custom** (Da / Nu, implicit Nu). Sirena cântă melodia aleasă la rândul următor.

**14. Fișier sunet**. Răsfoiești melodiile din `sounds/` și le asculți înainte să alegi:

- **Stânga / Dreapta** arată fișierul anterior / următor și îl cântă imediat. O apăsare nouă oprește ce cânta.
- **OK** pe un folder îl deschide; pe `..` urcă un nivel; pe un fișier valid îl face sirena ta și pune *Custom* pe Da.
- **Back** urcă un folder. Din `sounds/` te duce la radar.
- Dacă pleci de pe rând fără OK, rămâne melodia de dinainte.
- Dacă sună o sirenă cât asculți o melodie, melodia se oprește și sirena se aude imediat.

### Acțiunile

**15. Calibrare rapidă**. Măsoară zgomotul de fond al celor trei benzi, pe sărite (56 de canale), în vreo două secunde. Se face oricum la pornire.

**16. Calibrare completă**. Măsoară toate canalele (200 downlink, 200 uplink, 16 PMR) și caută relee TETRA. Uplinkul fiecărui releu confirmat
intră în lista pe care o urmărește radarul. Lista veche se păstrează. Pe radar: Back scurt.

**17. Șterge lista uplink**. Golește lista de uplinkuri. Setările rămân. Până la 2.4, un releu aflat aproape intra în listă de trei ori, cu tot
cu vecinii lui; șterge lista o dată și fă o calibrare completă, iar turul radarului se scurtează.

**18. Șterge rapoartele**. Șterge toate fișierele `.csv` și `.tmp` din `reports/`, fără să mai întrebe. Pe buton apare câteva secunde câte au
fost. Alte fișiere puse de tine acolo rămân.

### Raportul, sistemul, limba

**19. Jurnal CSV** (Da / Nu, implicit Da). Lasă pe card un raport pentru fiecare sesiune cu cel puțin o alertă. Prima linie spune cum se
explică raportul: în limba ta, pe înțelesul oricui; a doua are numele coloanelor. Dacă lângă întrerupător scrie `SD!`, cardul a
refuzat ultima scriere.

**20. GPS** (Da / Nu, implicit Nu). Pune poziția pe fiecare linie din raport. Are nevoie de o placă externă cu modul GPS pe pinii 13 și 14; fără
ea rândul e blocat. Lângă întrerupător vezi `--` (nu se aude nimic), `...` (caută sateliți) sau câți sateliți are. Dacă în 3 secunde nu vine
nimic, se oprește singur.

**21. Jurnal depanare** (Da / Nu, implicit Nu). Un jurnal tehnic pe card, pentru când se caută o defecțiune.

**22. Mod sigur**. Se pornește singur după o blocare: partea care rula atunci rămâne oprită. OK sau Stânga îl curăță. Nu poate fi pornit de
mână.

**23. Limba** (14 limbi). Stânga / Dreapta arată o limbă, OK o aplică. Prima pornire e în engleză, cu tot cu lista de butoane.

**24. Resetează setările**. Un OK: aplicația se închide, șterge `settings.cfg` și pornește din nou cu valorile din fabrică. Lista de
uplinkuri, rapoartele și melodiile rămân.

### De citit

**25–27. Fond DL, Fond UL, Fond PMR**. Zgomotul de fond măsurat la ultima calibrare, în dBm.

**28. De Ciocanul lui Călin**. OK ținut, sau OK de trei ori repede, deschide pagina: versiunea, mărimea fișierului, memoria, firmware-ul,
radioul și autorul.

## 6. Scrie-ți melodia

Un fișier text cu extensia `.csv`, pus în `/ext/apps_data/tetra_sniffer/sounds/` sau în foldere de acolo, până la trei niveluri:

```csv
# repeat_count=2
# pause_between_cycles_ms=200
freq_hz,freq_end_hz,duration_ms,volume_pct
1200,1200,120,70
1500,1900,180,85
0,0,100,0
```

Fiecare rând e un pas: frecvența de început, frecvența de sfârșit, durata, volumul. Aceeași frecvență de două ori e un ton; două diferite, o
alunecare; `0,0` e pauză. Primele două linii sunt opționale: de câte ori cântă alerta melodia și pauza dintre repetări.

- frecvența: 100 … 5000 Hz; un pas: 10 … 5000 ms, rotunjit la 10 ms; volumul: 0 … 100 % din *Volum sirenă*
- cel mult 96 de pași, 10 secunde cu tot cu repetări, 2048 de octeți
- numele: 5 … 31 de caractere, litere fără diacritice, cifre, `_ - .` și spații în interior

Merg și fișierele `.fmf` ale Music Player-ului din Flipper. O piesă mai lungă de 10 secunde sau de 96 de note se taie acolo.

Gata făcute: `melodii_politie/` (14 melodii) și `Police_Sound_Pack_Complet/` (422). Copiază folderul în `sounds/`.

## 7. Ce rămâne pe card

Totul e în `/ext/apps_data/tetra_sniffer/`: `settings.cfg` (alegerile tale), `uplink.cfg` (lista de uplinkuri), `reports/`
(rapoartele), `sounds/` (melodiile).

`settings.cfg` se poate edita și de mână, cu aplicația închisă, de pe telefon sau calculator. Fiecare cheie are deasupra valorile valide:

```
# auto_calibration: off | 5 | 20 | 40 | 60 | 120 | 180 (minutes between two automatic quick calibrations)
auto_calibration=20
```

Cheia `keys_page` spune dacă la pornirea următoare apare lista de butoane: pune-o pe `on` și o mai vezi o dată.

O linie greșită e sărită, restul se aplică. Dacă fișierul nu mai seamănă deloc cu unul de setări, aplicația îl păstrează ca
`settings.cfg.bad` și pornește cu valorile din fabrică.

## 8. Rețete rapide

| Vrei | Faci |
|---|---|
| să prinzi și semnale slabe | Prag Auto, Sensibilitate +3 … +6 dB |
| mai puține alarme false | Sensibilitate +10 … +20 dB |
| liniște totală | OK de trei ori repede pe radar |
| doar LED | OK scurt pe radar |
| praguri bune când te muți cu mașina | Calibrare auto la 5 sau 20 de minute |
| relee noi, fără să apeși nimic | Scan auto la 30, 60 sau 90 de minute |
| să vezi ce s-a auzit mai devreme | Stânga pe radar |
| să-ți amintești butoanele | ține apăsat Sus |
| să citești un raport fără calculator | Setări, primul rând, OK |
| raport cu poziție | Jurnal CSV pe Da, GPS pe Da |

## 9. Limite, spuse drept

- 380–385 MHz e sub domeniul în care producătorul garantează cipul radio (de la 387 MHz). Pe Flipperul autorului se recepționează; pe altul,
  poate nu.
- Filtrul radioului aude două canale deodată. Aplicația întreabă imediat după alertă care din ele e, dar la un semnal foarte slab poate greși
  cu un canal.
- Radioul își schimbă frecvența mult mai des decât înainte, deci bateria ține puțin mai puțin. Cât anume nu s-a măsurat.
- Sunetele, butoanele și scanarea au fost verificate pe un simulator și prin calcul, nu măsurate pe aparat.

Mai multe în `KNOWN_ISSUES.md`.
