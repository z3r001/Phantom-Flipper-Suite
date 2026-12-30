MORSE (cod Morse international ITU, ton 800 Hz)

coduri_generale/            SOS, CQ, K, R, QTH, AR, SK, V, RAT, HOT
injuraturi_romana/          10 fraze, un fisier pe fraza (scrise cu tz/sh: POLITZIA, SHI)
injuraturi_engleza/         10 fraze, un fisier pe fraza
injuraturi_bucati_max20_randuri/
                            aceleasi fraze taiate in bucati de maxim 20 de randuri,
                            pentru cazul in care aplicatia respinge fisierele lungi.
Pe fraza, bucatile se ruleaza in ordinea de mai jos:

  MUIE POLITZIA: morse_muie.csv -> morse_po.csv -> morse_lit.csv -> morse_zia.csv
  MUIE GARDA: morse_muie.csv -> morse_gar.csv -> morse_da.csv
  MUIE POLITZIA GARDA: morse_muie.csv -> morse_po.csv -> morse_lit.csv -> morse_zia.csv -> morse_gar.csv -> morse_da.csv
  PULA POLITZIEI: morse_pu.csv -> morse_la_p.csv -> morse_olit.csv -> morse_ziei.csv
  POLITZIA SUGE: morse_po.csv -> morse_lit.csv -> morse_zia.csv -> morse_suge.csv
  JOS CU POLITZIA: morse_jos.csv -> morse_cu.csv -> morse_po.csv -> morse_lit.csv -> morse_zia.csv
  MUIE JANDARMII: morse_muie.csv -> morse_jan.csv -> morse_darm.csv -> morse_ii.csv
  MUIE LA POLITZIE: morse_muie.csv -> morse_la_p.csv -> morse_olit.csv -> morse_zie.csv
  POLITZIA E PROASTA: morse_po.csv -> morse_lit.csv -> morse_zia_e.csv -> morse_pro.csv -> morse_asta.csv
  PULA GARDA: morse_pu.csv -> morse_la_g.csv -> morse_arda.csv
  FUCK THE POLICE: morse_fu.csv -> morse_ck_t.csv -> morse_he_p.csv -> morse_oli.csv -> morse_ce.csv
  FUCK 12: morse_fu.csv -> morse_ck.csv -> morse_12.csv
  COPS SUCK: morse_co.csv -> morse_ps_s.csv -> morse_uck.csv
  ACAB: morse_aca.csv -> morse_b.csv
  SCREW THE COPS: morse_scr.csv -> morse_ew_the.csv -> morse_co.csv -> morse_ps.csv
  DOWN WITH THE POLICE: morse_dow.csv -> morse_n_wit.csv -> morse_h_the.csv -> morse_po.csv -> morse_lic.csv -> morse_e.csv
  COPS ARE IDIOTS: morse_co.csv -> morse_ps_a.csv -> morse_re_id.csv -> morse_iots.csv
  BITE ME COPS: morse_bite_m.csv -> morse_e_co.csv -> morse_ps.csv
  PIGS SUCK: morse_pig.csv -> morse_s_su.csv -> morse_ck.csv
  KISS MY ASS COPS: morse_kis.csv -> morse_s_my.csv -> morse_ass.csv -> morse_co.csv -> morse_ps.csv

Nota: fisierele de fraza intreaga au mai mult de 20 de randuri (pana la ~100).
Unitatea Morse = 50 ms (aprox. 24 cuvinte/minut): linie = 3 unitati, spatiu intre litere = 3, intre cuvinte = 7.
