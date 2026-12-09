# Nota de livrare 2.1 — Law Enforcement Sniffer (LE Sniffer)

Versiunea aplicatiei ramane **2.0.0** (fara crestere de versiune), Momentum API 87.1. Documentele proiectului descriu aceste modificari ca „2.1”.

## Ce s-a schimbat
1. **O transmisie = o alerta** (`core/vp_txtrack.*`, `workers/vp_radio_tx.*`): o apasare de PTT da O alerta (banner, LED, vibratie, sirena, un eveniment pe radar, o linie „Alert” in jurnalul CSV), nu zeci pe canalele vecine. O purtatoare tinuta ramane o alerta (reanuntarile detectorului doar scriu „Still active” in jurnal). Transmisia se incheie cand ancora e linistita si nicio fereastra din banda n-a depasit pragul 1,5 s; o noua apasare trebuie sa vina dupa o pauza de peste ~2,7 s (altfel e coada aceleiasi transmisii).
2. **Centrare exacta pe canal**: la o transmisie noua se re-masoara canalul confirmat si vecinii (±1 canal TETRA, ±2 canale PMR); vecinul castiga doar daca e cu cel putin 1 dB peste si peste prag, niciodata o purtatoare oprita de watchdog sau in afara benzii. Bara LAST si bannerul numesc canalul real.
3. **Banda de date DATE (384–385 MHz) scoasa**: canalele ei sunt uplink-uri TETRA obisnuite.
4. **Radar cu trei pastile**: TDL, TUL, PMR.
5. **Scoase la cererea lui Cătălin (2026-12-02)**: banda **Custom** (interval/lista, import CSV, editorul de frecventa, pastila CU, `custom.cfg`) si sunetul **Custom (WAV)** (fisier WAV, durata, rand „Ton sirena”), cu tot codul mort. Moduri: Hibrid, Tetra, PMR. Sirena e doar cea clasica, cu volum. Setari: 22 de randuri.
6. **Compatibilitate**: un `settings.cfg` vechi cu cheile scoase (`siren_tone`, `sound_mode`, `wav_duration`, `wav_path`, `custom*`) se incarca fara eroare (cheile sunt ignorate), `saved_mode=custom` se citeste ca hibrid; `custom.cfg` de pe card nu se mai citeste si NU se sterge.
7. **Defect gasit de simulare si reparat**: la iesire / schimbarea modului / resetare, o transmisie activa ramanea fara linia „Activity ended” si totalurile jurnalului nu se potriveau; acum `vp_radio_tx_finish()` o inchide.

8. **Scan auto** (rand nou, locul vechiului „Retine modul”, randul 2 din 22): Oprit (implicit) / 30 / 60 / 90 m; repeta singura calibrarea completa de la Back scurt (din 2.3). Nu porneste peste o transmisie urmarita, o alerta sau o calibrare; orice calibrare reporneste ceasul.
9. **Toate setarile sunt persistente**: modul, pragul, sensibilitatea, pragul manual, Mute, Discret, volumul sirenei, Scan auto (plus cele de dinainte) se scriu in `settings.cfg` la fiecare schimbare si revin la pornire. „Retine modul” a disparut (modul se pastreaza mereu); un `settings.cfg` de 2.0 cu `remember_mode=off` si `saved_mode=pmr` porneste acum in PMR.

## Ce a fost verificat si ce NU
- Verificat pe gazda: teste logice, contracte sursa, arhitectura, simulatorul (ASan / TSan / fara proba externa / PA4 / PC3), controale de mutatie, build release + debug `-Werror`, imaginea in RAM sub 74.000 B. Valorile exacte sunt in `dist/verification/` si in README sectiunea 7.
- **[HARDWARE REQUIRED]**: deduplicarea si centrarea au fost verificate doar impotriva modelului de manjeta (skirt) al simulatorului (`sim_rf_skirt_db_per_khz`) si al unei rafale TDMA de un slot din patru. Latimea reala a filtrului, timpii reali si comportamentul unui aparat real NU au fost masurati pe un Flipper. Daca un aparat e anuntat de doua ori, se ajusteaza `TX_HANG_MS`, `TX_POST_GUARD_MS`, `TX_GUARD_HZ`, `TX_RECENTER_DB`, `TX_CENTER_DB` din `core/vp_config.h`.
- Sirena, vibratia si bip-ul nu au fost confirmate pe aparat.
- **[HARDWARE REQUIRED]**: Scan auto e testata in simulator cu ceasul mutat inainte (30 / 60 / 90 m nu au fost asteptate real); amanarea cat timp o transmisie sau o alerta e activa e acoperita de un contract de sursa, nu de o rulare.

## Limite
- Intrarile din KNOWLEDGE_BASE ale versiunilor 1.x / 2.0 despre banda Custom, WAV, banda de date si editorul de frecventa raman ca inregistrare a versiunii lor (blocurile lor de verificare sunt marcate `# [manual]`); comportamentul curent e in Q88 si Q89.
