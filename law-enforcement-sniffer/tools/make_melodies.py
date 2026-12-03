#!/usr/bin/env python3
"""Generates the police-themed melody set (sirens, Morse, original jingles) as .csv for the Custom File row. No copyrighted tune."""
from pathlib import Path
import sys
OUT = Path(sys.argv[1]); OUT.mkdir(parents=True, exist_ok=True)
H = "freq_hz,freq_end_hz,duration_ms,volume_pct"

def r10(x): return max(10, int(round(x / 10.0)) * 10)

def write(name, title, steps, repeat=1, pause=0):
    lines = [f"# {title}", "# Law Enforcement Sniffer - custom melody (copy into /ext/apps_data/law_enforcement_sniffer/sounds/)"]
    if repeat != 1: lines.append(f"# repeat_count={repeat}")
    if pause: lines.append(f"# pause_between_cycles_ms={pause}")
    lines.append(H)
    for f0, f1, d, v in steps: lines.append(f"{int(f0)},{int(f1)},{r10(d)},{int(v)}")
    (OUT / name).write_text("\n".join(lines) + "\n", encoding="ascii")

P = lambda d: (0, 0, d, 0)
# 1. German Martinshorn style: two tones a fourth apart, slow
write("martinshorn_de.csv", "Two-tone a fourth apart (German 'tatue-tata' style)",
      [(466, 466, 640, 90), (622, 622, 640, 95)] * 3, repeat=2, pause=0)
# 2. French pin-pon: two close tones, even
write("pin_pon_fr.csv", "Two close tones, la - si (French 'pin-pon' style)",
      [(435, 435, 500, 90), (488, 488, 500, 95)] * 4)
# 3. British hi-lo nee-naw
write("nee_naw_uk.csv", "Hi-lo two-tone (British 'nee-naw' style)",
      [(960, 960, 550, 95), (770, 770, 550, 90)] * 4)
# 4. US wail: slow rise and fall
write("wail_us.csv", "Wail: slow rise and fall", [(650, 1500, 1300, 90), (1500, 650, 1300, 95)] * 3)
# 5. Yelp: fast rising glides
write("yelp_fast.csv", "Yelp: fast rising and falling glides", [(700, 1600, 160, 95), (1600, 700, 160, 95)] * 15)
# 6. Phaser: very fast sweeps with tiny gaps
write("phaser_hyper.csv", "Phaser: very fast sweeps", ([(900, 2600, 40, 100), P(10)] * 30), repeat=2, pause=300)
# 7. Wail into yelp into phaser: the patrol car escalating
write("escalada_patrula.csv", "Escalation: wail, then yelp, then phaser (original arrangement)",
      [(650, 1500, 900, 85), (1500, 650, 900, 90)] + [(700, 1600, 150, 95), (1600, 700, 150, 95)] * 8 + [(900, 2600, 40, 100), P(10)] * 20)
# 8. Hi-lo plus yelp bursts (European patrol style)
write("hilo_yelp_eu.csv", "Hi-lo with yelp bursts (European patrol style)",
      [(950, 950, 400, 95), (650, 650, 400, 90)] * 2 + [(700, 1700, 120, 100), (1700, 700, 120, 100)] * 6 + [(950, 950, 400, 95), (650, 650, 400, 90)])
# 9. Air horn: low blasts
write("air_horn.csv", "Air horn: three low blasts", [(220, 220, 450, 100), P(120), (220, 220, 450, 100), P(120), (220, 196, 900, 100)])
# 10. Morse: POLITIE at 800 Hz (dot 70 ms, dash 210 ms, element gap 70 ms, letter gap 210 ms)
MORSE = {"P": ".--.", "O": "---", "L": ".-..", "I": "..", "T": "-", "E": "."}
st = []
for i, ch in enumerate("POLITIE"):
    for j, s in enumerate(MORSE[ch]):
        st.append((800, 800, 70 if s == "." else 210, 85))
        if j < len(MORSE[ch]) - 1: st.append(P(70))
    if i < 6: st.append(P(210))
write("morse_politie.csv", "Morse code: POLITIE (800 Hz)", st)
# 11. Original jingle: 'Patrula' - a rising call and an answer (original)
C5, D5, E5, G5, A5, C6 = 523, 587, 659, 784, 880, 1047
write("jingle_patrula.csv", "Original jingle 'Patrula' (written for this app)",
      [(G5, G5, 120, 90), P(30), (G5, G5, 120, 90), P(30), (C6, C6, 300, 100), P(80), (A5, A5, 150, 85), (G5, G5, 150, 85), (E5, E5, 150, 85), (G5, G5, 400, 95), P(150),
       (E5, E5, 120, 85), (D5, D5, 120, 85), (C5, C5, 120, 85), (D5, D5, 120, 85), (E5, G5, 200, 95), (C6, C6, 500, 100)])
# 12. Radio chirp: dispatch beeps and a quick sweep (original)
write("radio_dispatch.csv", "Radio dispatch: chirps and a short sweep (original)",
      [(1400, 1400, 60, 80), P(40), (1400, 1400, 60, 80), P(40), (1800, 1800, 120, 90), P(200), (1000, 2200, 150, 95), P(100), (2200, 2200, 60, 85), P(40), (2200, 2200, 60, 85)], repeat=2, pause=400)
# 13. Original 'Alerta' motif: descending minor arpeggio with siren tail
write("alerta_minor.csv", "Original motif 'Alerta': minor arpeggio and a siren tail",
      [(880, 880, 140, 95), (698, 698, 140, 90), (587, 587, 140, 90), (440, 440, 280, 95), P(80), (440, 1320, 500, 100), (1320, 440, 500, 95)], repeat=2, pause=200)
