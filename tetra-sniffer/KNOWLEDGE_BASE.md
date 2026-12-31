# TETRA Sniffer: knowledge base (v2.6.1)

What went wrong while the app was written and used, why, and what the code does about it today. Every entry has the same five parts:
**Problem**, **Symptoms & Logs**, **Root Cause**, **Code Solution**, **Verification & Debugging Loop**. The commands of the last part run from the
folder that holds `tetra_sniffer/` and `tests/` and answer with `PASS` or `FAIL`; `tests/run_kb_checks.py` runs them all. Those that need the
firmware look for a Momentum checkout in `MOM` and say `SKIP` without one.

What is said about the firmware was read in Momentum's sources at API 87.1 (commit `d3f89df`). Nothing here was measured on a radio bench. Where a number comes
from the simulator or from a calculation, the entry says so.

The numbers are the order in which the entries were written. A missing one belonged to something that is no longer in the app.

---

## Radio and detection

### Q11. Nothing was ever detected: one filter shared by every channel
**Problem**
The scan never finds a carrier although a strong site is nearby.

**Symptoms & Logs**
No crash and no log line. The list stays empty next to a TETRA site.

**Root Cause**
The first versions fed the strongest sample of every channel into one running average and compared that average with the threshold. A channel is
visited once per tour, so its carrier moved the average by a few per cent for one window and was forgotten before the next visit. In a
calculation with 200 channels, a carrier at −30 dBm never lifted it above −92 dBm.

**Code Solution**
The decision belongs to one place and one moment. A calibration takes the peak of a window and how many samples were over the threshold
(`vp_radio_measure()`), the scan the levels themselves (`vp_radio_watch()`, Q108); every look has its own small state.
```c
bool vp_window_above(int32_t peak_dbm, uint32_t hits, int32_t high_dbm) {
    return (hits >= MIN_HITS) && (peak_dbm > high_dbm); // two samples: one spike of noise is not a signal
}
```
Three verdicts in a row confirm a handset or a walkie-talkie, two windows a downlink. A look lets go 3 dB below its threshold, so a level
that hovers around it does not flicker.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'DetectState d; memset(&d, 0, sizeof d); CHECK(!vp_window_above(-60, 1U, -80) && vp_window_above(-60, 2U, -80) && !vp_window_above(-80, 9U, -80)); CHECK(vp_detect_update(&d, true, false, 3U, 10U, 5000U) == DetectNone); CHECK(vp_detect_update(&d, true, false, 3U, 20U, 5000U) == DetectNone); CHECK(vp_detect_update(&d, true, false, 3U, 30U, 5000U) == DetectAlert && d.active); CHECK(vp_detect_update(&d, false, false, 3U, 40U, 5000U) == DetectNone && d.active); CHECK(vp_detect_update(&d, false, true, 3U, 50U, 5000U) == DetectRelease && !d.active);' && echo "PASS: two samples per window, three verdicts, 3 dB of hysteresis"
```

---

### Q12. Half of the uplink bursts were missed
**Problem**
Short transmissions of a TETRA handset are missed or reported late.

**Symptoms & Logs**
Alerts come only on long transmissions, although the handset is close.

**Root Cause**
A handset sends in one time slot out of four: 12.83 ms out of every 56.67 ms, so 43.84 ms of silence follow each burst. A window of 16 ms falls into
the silence more often than not. For a random start and a level that needs 2 ms to follow, the share of windows with fewer than the two samples an
alert needs is 61 % at 16 ms, 37 % at 30 ms, 10 % at 45 ms and zero from 50 ms on.

**Code Solution**
Until 2.4.0 the answer was a long window: 60 ms, then 52, on one channel at a time. A calibration still measures like that. The scan needs the time for
more than one channel, so it listens for a whole frame to two frequencies in turns, 5 levels here, 5 levels there, four times each:
```c
#define TURNS        4U
#define TURN_SAMPLES 5U
#define TURN_TICKS   (RSSI_SETTLE_TICKS + TURN_SAMPLES - 1U)               // 7 ms: the settling, five levels
#define TURN_GAP_MS  ((2U * TURN_TICKS) - (TURN_SAMPLES - 1U))             // 10 ms without a level on this frequency
_Static_assert((TURN_GAP_MS + (MIN_HITS - 1U)) * 1000U < TETRA_BURST_US, "...");
```
A gap of 10 ms cannot hide a burst of 12.8: wherever it falls, two of its levels are heard, on both frequencies. The same holds for the gap from the last
turn of a frame to the first turn of the next one. What these few levels are worth is in Q108 and Q109.

The place of a level is its time. `furi_delay_ms(n)` may last a tick more or less, so the levels are counted by the clock, and the ticks another thread
took are filled with the level that follows them.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(TURN_GAP_MS == 10U && TURNS * 2U * TURN_TICKS == 56U && (TURN_GAP_MS + 1U) * 1000U < TETRA_BURST_US && TURNS_GAP_US + 1000U < TETRA_BURST_US); CHECK(MONITOR_WINDOW_MS == 52U);' && echo "PASS: no burst fits between two turns"
grep -q "turns_fewest_hits(place, 400U, 0U) == MIN_HITS" tests/test_tdma.inc && echo "PASS: every phase of the frame is tried by the logic tests"
grep -q "const uint32_t place = furi_get_tick() - started;" tetra_sniffer/platform/vp_radio.c && echo "PASS the place of a level is its time" || echo "FAIL the clock of the levels"
```

---

### Q17. A fixed threshold is wrong everywhere: the noise floor
**Problem**
A threshold that works at home alerts all the time in town, or never in the hills.

**Symptoms & Logs**
Different results in every place and in every band, with the same Flipper.

**Root Cause**
The dBm of a CC1101 are relative: they depend on the antenna, the gain and the band. The background at 380, 390 and 446 MHz is not the same, and
it changes with the place.

**Code Solution**
Every band has its floor: the median of the peaks of many of its channels. Carriers sit on a few channels, so they do not move a median.
```c
// Auto: floor + (20 - sensitivity) dB, 3 to 20 dB above the background. Manual: -90 ... -60 dBm, whatever the floor.
int32_t vp_threshold_high_dbm(ThresholdMode mode, int32_t noise_floor_dbm, uint8_t sensitivity, int32_t manual_dbm);
```
The quick calibration of the start and the full one are in Q45. Where more than half of the measured channels carry a signal the median
rises with them; Manual is the way out there.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'int8_t v[9] = {-104, -103, -30, -104, -102, -40, -103, -105, -104}; CHECK(vp_median_dbm(v, 9U) == -103); CHECK(vp_threshold_high_dbm(ThresholdAuto, -103, SENSITIVITY_DEFAULT, -80) == -97); CHECK(vp_threshold_high_dbm(ThresholdManual, -103, 0U, -80) == -80);' && echo "PASS: two carriers do not move the floor; +6 dB at the default sensitivity"
```

---

### Q18. Which waits a hop really needs
**Problem**
Fixed sleeps between two channels cost time on every hop.

**Symptoms & Logs**
Nothing fails, the tour is slow: 2 ms after `idle()` and 1 ms after `rx()`, "to be safe".

**Root Cause**
The firmware polls the chip until it reports IDLE or RX, and waits for the calibration of the synthesizer. When `rx()` returns, the frequency is
settled. What is left is the time the level needs in a 58 kHz filter: 1.3 ms by TI's DN505, and 0.27 more for every step of the gain. Until then the
register still holds the level of the frequency before.

**Code Solution**
A tune begins with a fresh tick and takes about a millisecond, so the third tick after it began finds a settled level. That keeps the turns of a frame
in step. A tune that began late in its tick, because the screen was being drawn just then, would have only a little more than one millisecond left. So the
time is measured as well, from the moment the receiver runs.
```c
const uint32_t began = furi_get_tick();
vp_radio_hal_idle(app);
if(vp_radio_hal_set_frequency(app, freq) == 0U) { furi_delay_tick(1U); return false; } // no lock: Q79, Q104
vp_radio_hal_flush_rx(app);
vp_radio_hal_rx(app);
const FuriHalCortexTimer valid = furi_hal_cortex_timer_get(valid_us); // 1600 in the scan, 1850 in a calibration, which compares neighbours
const uint32_t tuned = furi_get_tick() - began;
if(tuned < RSSI_SETTLE_TICKS) furi_delay_tick(RSSI_SETTLE_TICKS - tuned);
while(!furi_hal_cortex_timer_is_expired(valid)) furi_delay_tick(1U);
```
Until 2.4.0 this was `furi_delay_ms(1)`, which lasts one to two ticks: too short for a strong signal, whose first level was then the one of the frequency
before. That did not matter while a window held 52 levels. Of five it does.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('tetra_sniffer/platform/vp_radio.c', encoding='utf-8').read()
c = c[c.index('static bool radio_listen('):]
order = [c.index(s) for s in ('vp_radio_hal_is_frequency_valid(', 'vp_radio_hal_idle(', 'vp_radio_hal_set_frequency(', 'vp_radio_hal_flush_rx(', 'vp_radio_hal_rx(', 'RSSI_SETTLE_TICKS - tuned', 'vp_radio_hal_get_level(')]
print('PASS' if order == sorted(order) else 'FAIL', 'guard, idle, tune, flush, receive, settle, sample')
EOF
```
The fake chip of the simulator ends the run when one of these calls comes in the wrong state, and its level follows a tune as late as TI says. Scenario
`late_tunes`: every tune begins somewhere in its tick, and no level may belong to the frequency before. Without the measured time 225 of a calibration did.

---

### Q21. Why the filter is 58 kHz, and what the skirts of a carrier are
**Problem**
With the firmware's preset one strong carrier shows on a dozen neighbouring channels.

**Symptoms & Logs**
A site next to the Flipper fills the list with channels that nobody uses.

**Root Cause**
The preset opens a filter of 270.8 kHz, eleven TETRA channels wide. By the datasheet, `BW = 26 MHz / (8 × (4 + CHANBW_M) × 2^CHANBW_E)`: the
narrowest setting is 58.0 kHz. It still passes a 25 kHz channel with the error of the crystal, and lets in 6.7 dB less noise.

**Code Solution**
`MDMCFG4` = `0xF5` in the preset of both chips (Q87). A carrier next door is still heard a few dB weaker 25 kHz away, and an extremely strong one
further out. The app treats that as one transmission and asks for its channel (Q88, Q103). The width has a good side too: tuned to the middle between two
neighbours, the filter holds both of them whole (Q102).

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re
src = open('tetra_sniffer/core/vp_cc1101.c', encoding='utf-8').read()
body = re.sub(r'//[^\n]*', '', src[src.index('rssi_preset[VP_CC1101_PRESET_BYTES] = {'):])
v = [int(x, 16) for x in re.findall(r'0x([0-9A-Fa-f]{2})', body[:body.index('};')])]
m = dict(zip(v[0:46:2], v[1:46:2]))[0x10]
bw = 26e6 / (8 * (4 + ((m >> 4) & 3)) * 2 ** (m >> 6)) / 1000
print('PASS' if m == 0xF5 and round(bw) == 58 else 'FAIL', 'MDMCFG4 = 0x%02X: a filter of %.1f kHz' % (m, bw))
EOF
```

---

### Q26. A frequency the firmware does not accept ends in a crash
**Problem**
Tuning outside the bands of the CC1101 crashes the Flipper.

**Symptoms & Logs**
`SubGhz: Incorrect frequency during set.` on the crash screen.

**Root Cause**
`furi_hal_subghz_set_frequency_and_path()` calls `furi_crash()` outside 281–361, 378–481 and 749–962 MHz. Frequencies come from the fixed grids and
from a file the owner may edit.

**Code Solution**
One function tunes the radio, and it is the one that asks first. The list of the file is held to the 25 kHz grid when it is read (Q9).
```c
if(!vp_radio_hal_is_frequency_valid(app, freq)) return false; // platform/vp_radio.c
```

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(vp_cc1101_frequency_valid(UPLINK_MIN) && vp_cc1101_frequency_valid(DOWNLINK_END) && vp_cc1101_frequency_valid(PMR_START)); CHECK(!vp_cc1101_frequency_valid(377999999UL) && !vp_cc1101_frequency_valid(481000001UL) && !vp_cc1101_frequency_valid(0UL)); CHECK(!vp_uplink_is_valid(381012501UL) && !vp_uplink_is_valid(385012500UL));' && echo "PASS: the three bands of the app are accepted, one hertz outside is not"
[ "$(grep -rl 'vp_radio_hal_set_frequency(app' tetra_sniffer --include=*.c | wc -l)" = 1 ] && echo "PASS one place tunes the radio" || echo "FAIL more than one place tunes the radio"
```

---

### Q30. Does the CC1101 receive 380–385 MHz at all?
**Problem**
The uplinks lie 2 to 7 MHz below the band for which TI specifies the chip, and the firmware lets them through without a word.

**Symptoms & Logs**
Nothing fails. On a chip that does not lock there, TETRA mode stays silent next to a handset. The log has the only sign: `no PLL lock at 381012500 Hz` at the
first such tune, and `Radio released, N tunes without a PLL lock` at the end. Up to 2.4.0 the app also wrote a warning at every start, on every Flipper;
it told nobody anything about his own chip and is gone.

**Root Cause**
| Source | Range | Meaning |
|---|---|---|
| Datasheet SWRS061 | 300–348, 387–464, 779–928 MHz | what TI guarantees |
| `furi_hal_subghz_is_frequency_valid()` | 281–361, 378–481, 749–962 MHz | "extended range, the PLL may not lock" |

The board also sends everything between 378 and 481 MHz through its 433 MHz path. How much is lost at 380 MHz is not documented.

**Code Solution**
No code can widen the range, so the app is honest instead: it checks the lock after every tune (Q79) and measures nothing where there is
none. No correction is added to the levels, because nobody has measured one. The author's Flipper receives at 381 MHz; that says nothing
about another unit.

**Verification & Debugging Loop**
```bash
grep -rq "tunes without a PLL lock" tetra_sniffer/platform && echo "PASS the log counts them" || echo "FAIL the count"
grep -q "KI-01" KNOWN_ISSUES.md && echo "PASS the limit is in KNOWN_ISSUES.md" || echo "FAIL the limit"
```
To test a unit, compare the levels of two licensed transmitters at the same distance, one at 380–385 and one at 391–394 MHz. A flat "Noise UL" around
−110 dBm that nothing moves is the sign of a chip that does not receive there.

---

### Q40. PMR446: four channels at a time, 6 ms each time
**Problem**
A tour of the sixteen PMR channels with 16 ms windows takes 304 ms, and a digital handset (27.5 ms bursts) is hard to confirm.

**Symptoms & Logs**
In a model with random starts, a digital handset is confirmed after 1.4 s on average with 16 ms windows, and one press of 3 s in ten is missed.

**Root Cause**
Three windows in a row must be above the threshold. Three of 16 ms do not fit into one burst of 27.5 ms, three of 6 ms do. And sixteen stops are many:
the channels are 12.5 kHz apart, the filter is 58 kHz wide.

**Code Solution**
`PMR_WINDOW_MS` = 6 since 1.x, and since 2.5.0 four channels share one look (`PMR_LOOK_CHANNELS`): tuned to their middle, the outer two lie 18.75 kHz to
the side, and the filter reaches 29. The noise is the one of a single channel, so nothing is lost. A tour takes 4 × 9 = 36 ms instead of 144.
Opening the filter further, to hear all sixteen at once, would cost 5 to 7 dB of sensitivity and let one broadband disturber look like a handset.

Which of the four it was is asked after the alert (Q103).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(PMR_WINDOW_MS >= 2U * MIN_HITS * SAMPLE_DELAY_MS && 3U * (PMR_WINDOW_MS + RSSI_SETTLE_TICKS) <= 27U); CHECK(PMR_LOOKS == 4U); for(uint32_t i = 0; i < PMR_LOOKS; i++) { const VpLook l = vp_look_pmr(i); for(uint32_t k = 0; k < l.count; k++) { const uint32_t f = vp_look_channel(&l, k).freq; const uint32_t off = (f > l.freq) ? f - l.freq : l.freq - f; CHECK(off <= 18750U); } }' && echo "PASS: three windows fit into one digital burst, four looks hold all sixteen channels"
```

---

### Q45. The calibration of three bands and the sonar: a progress you can follow without looking
**Problem**
The calibration must cover the TETRA downlink, the TETRA uplink and PMR446, and the three noise floors must change together or not at all.
While it runs, the Flipper is often in a pocket: its progress should be heard and felt.

**Symptoms & Logs**
* The log of a full run: `Noise floor DL -105 / UL -103 / PMR -101 dBm` (example values) once, after the last measurement. A run cut short by
  leaving the app leaves the three floors as they were.
* The screen shows `CALIBRATING`, the progress bar and the frequency under measurement; the bar never moves backwards and reads 100 only
  after the last measurement.
* The pulse interval falls from 900 ms at 0 % to 160 ms at 100 %. Muted, the pulses keep only the vibration; in Stealth there are none.

**Root Cause**
1. *One plan, one percent.* `vp_calibration_plan()` gives each phase a weight in units (one unit = one channel measurement): quick = 20
   downlink + 20 uplink (every 10th channel) + 16 PMR = 56; full = 200 downlink + 20 discovery (`CAL_DISCOVERY_UNITS`) + 200 uplink + 16 PMR
   = 436. The quick run took every 4th downlink channel until 2.3.0, although nothing but the row "Noise DL" reads that floor: 30 windows
   of every start bought nothing.
2. *The floors change together.* `vp_calibration_run()` measures into a local `floors` array and copies it to `noise_floor_dbm` only when the run
   completed. The uplink and PMR passes only estimate a floor: a peak in them is never counted as traffic. The discovery of a full run
   measures again every downlink channel above the threshold of the fresh floor and adds the confirmed ones to the saved list.
3. *The sonar must not slow the sampling.* `calibration_sonar_poll()` runs between two measurements and queues a notification
   (`SONAR_PULSE_MS` = 50 ms); it never sleeps in the worker and never uses `notification_message_block()` (a source contract forbids it).
4. *Time.* The radar is blind meanwhile. A full run took 16 s until 2.3.0, and 12.5 s of them were 200 whole windows on the uplinks, although that
   pass only feeds a median. The peak of noise depends on how many samples lie behind it, not on which channel they come from: now each uplink
   gets a quarter of a window (13 ms) and four neighbours count as one (`CAL_FULL_UL_GROUP`, `vp_peaks_group()`). Every channel is still measured, the
   floor is the same within 1 dB (`tests/test_tdma.inc`), and the run takes 7.0 s in the simulator, a quick one about 1.6 s.

**Code Solution**
```c
// core/vp_feedback.c
uint32_t vp_sonar_interval_ms(uint8_t progress) {
    if(progress > 100U) progress = 100U;
    const uint32_t range = SONAR_START_INTERVAL_MS - SONAR_END_INTERVAL_MS;
    return SONAR_START_INTERVAL_MS - ((range * progress) / 100U);
}
// workers/vp_calibration.c: the floors are replaced together, only when the whole run was completed
if(completed) memcpy(app->noise_floor_dbm, floors, sizeof(floors));
```

**Verification & Debugging Loop**
The program walks through a whole full run, measurement by measurement.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q45-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_feedback.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    CalibrationPlan quick, full;
    vp_calibration_plan(&quick, false); vp_calibration_plan(&full, true);
    CHECK(quick.units[CalPhaseDownlink] == 20U && quick.units[CalPhaseDiscovery] == 0U && quick.units[CalPhaseUplink] == 20U && quick.units[CalPhasePmr] == 16U && quick.total == 56U);
    CHECK(full.units[CalPhaseDownlink] == 200U && full.units[CalPhaseDiscovery] == CAL_DISCOVERY_UNITS && full.units[CalPhaseUplink] == 200U && full.units[CalPhasePmr] == 16U && full.total == 436U);
    const CalPhase order[] = {CalPhaseDownlink, CalPhaseDiscovery, CalPhaseUplink, CalPhasePmr};
    uint8_t previous = 0; int early = 0;
    for(size_t p = 0; p < 4; p++) for(uint32_t done = 0; done <= full.units[order[p]]; done++) {
        const uint8_t pct = vp_calibration_progress(&full, order[p], done, full.units[order[p]]);
        CHECK(pct >= previous && pct <= 100U);
        if(pct == 100U && !(p == 3 && done == full.units[order[p]])) early++;
        previous = pct;
    }
    CHECK(previous == 100U && early == 0);
    CHECK(vp_sonar_interval_ms(0) == SONAR_START_INTERVAL_MS && vp_sonar_interval_ms(100) == SONAR_END_INTERVAL_MS && vp_sonar_interval_ms(200) == SONAR_END_INTERVAL_MS);
    for(unsigned pct = 1; pct <= 100; pct++) CHECK(vp_sonar_interval_ms((uint8_t)pct) <= vp_sonar_interval_ms((uint8_t)(pct - 1U)) && vp_sonar_interval_ms((uint8_t)pct) > SONAR_PULSE_MS);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: the plans, a progress that never goes back, the rhythm of the sonar\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I tetra_sniffer "$d/p.c" tetra_sniffer/core/*.c -o "$d/p" && "$d/p"
```
Host simulation: `full_calibration`, `quit_in_calibration`, `sonar_startup`, `sonar_policy`. If the bar jumps back, a phase was published with a
`done` smaller than the one before; if the pulses delay the sampling, a sleep or a blocking notification crept into
`workers/vp_calibration.c`.

---

### Q48. Two radios behind one interface
**Problem**
An external CC1101 on the header is better placed than the chip inside, but the firmware's calls only drive the inner one. A module that is missing
or pulled out reads zeros, not an error.

**Symptoms & Logs**
```text
External CC1101 answered on CS=PA4 (pin 4): VERSION 14
Radio: external CC1101
...
External CC1101: the reset did not take effect (IOCFG0 reads 12, expected 3F)
Radio: internal CC1101 (no external module answered)
```

**Root Cause**
Raw zero decodes to −74 dBm, a believable level that would raise alerts. And boards differ: chip select on pin 4 (the usual one) or on pin 7, where
some modules also switch their amplifier.

**Code Solution**
* `platform/vp_radio_hal.c` has one function per step of a measurement and one decision inside: which chip. Addresses, headers and the preset are pure
  data in `core/vp_cc1101.c`.
* The probe starts with a read of VERSION and writes nothing to a bus that did not answer. Pin 7 is driven only once a module answered there.
* The reset is proven: IOCFG0 must read `0x3F` afterwards. The preset is written and read back.
* A level counts only when the status byte of the same read says RX. Everything else is the lowest level there is, which alerts nobody.
* A module lost for good is replaced by the inner chip (Q66).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(vp_cc1101_version_valid(0x14U) && vp_cc1101_version_valid(0x04U) && !vp_cc1101_version_valid(0x00U) && !vp_cc1101_version_valid(0xFFU)); CHECK(vp_level_dbm(0) == -74); CHECK(vp_cc1101_status_state(0x00U) != VpCc1101StateRx);' && echo "PASS: an empty bus is no chip, and its status is not RX"
grep -q "vp_cc1101_status_state(status) != VpCc1101StateRx" tetra_sniffer/platform/vp_radio_hal.c && echo "PASS a level needs the RX state" || echo "FAIL the RX state"
```
When a module is not found, read the log from the top: the line about 5 V (Q65), then `answered on` (without it nothing answered: power, wires, the
chip-select pin), then the reset, then `register .. reads ..` (long wires).

---

### Q49. CC1101 over SPI: seven mistakes that compile, run and return a number
**Problem**
A second driver for the same chip is an invitation to repeat the classic mistakes.

**Symptoms & Logs**
A VERSION of `00` or `FF` is an empty bus, not a new revision. A level that is always −74.0 dBm is a dead one.

**Root Cause**
1. Registers 0x30–0x3D are commands when written and status when read **with** the burst bit. Without it, "read RSSI" is the command "receive".
2. The level is two's complement in half decibels, minus 74. The app keeps the steps of the chip and turns them into dBm for the owner only.
3. The first byte of every answer is the status: ready, state. Checking it costs nothing.
4. After a reset the chip needs time until SO falls. Power-down is taken in IDLE only.
5. The frequency word is `hz × 2^16 / 26 MHz`. With a 27 MHz crystal in mind the chip listens 4 % beside the channel.
6. A preset is written pair by pair and must be read back: a loose wire changes bytes without an error.
7. A wait that looks at the chip, then at the clock, and gives up is wrong by one look. Another thread may have had the processor all the while and the chip
   may have been ready for long. When the time is up the chip is asked once more. Up to 2.4.0 a module could be taken for absent that way, for the whole session.

**Code Solution**
The arithmetic is in `core/vp_cc1101.c`, tested on the host; `platform/vp_cc1101_spi.c` only moves bytes, one function per complete access.
`tests/check_cc1101_constants.py` compares every address, command, band and register with the firmware's own headers. Scenario `ext_processor_taken` takes
the processor away for 12 ms while the module wakes up or calibrates.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'uint8_t r[3]; CHECK(vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI) == 0xF4U && vp_cc1101_header_read(0x34U) == 0xB4U); CHECK(vp_level_dbm((int8_t)0x64) == -24 && vp_level_dbm((int8_t)0xA0U) == -122); CHECK(vp_cc1101_frequency_regs(390012500UL, r) == 390012298UL && r[0] == 0x0FU && r[1] == 0x00U && r[2] == 0x1FU);' && echo "PASS: headers, levels, frequency word"
MOM="${MOM:-/root/Momentum-Firmware}"; [ -d "$MOM/lib/drivers" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
MOMENTUM_DIR="$MOM" python3 -I tests/check_cc1101_constants.py | tail -n 1
```

---

### Q61. Alerts that never stop on a group of neighbouring channels
**Problem**
Seventeen neighbouring uplinks, 381.2375 to 381.6375 MHz, alerted again and again while nobody was transmitting.

**Symptoms & Logs**
In the owner's reports the levels made one hump, −88 dBm in the middle, and every channel held its level within 2 to 4 dB for the whole session. The
threshold of the band was −97 dBm.

**Root Cause**
One threshold for a whole band. A channel with something steady on it (a spur, a device nearby) is above it for ever, and three windows in a row
confirm a steady source as readily as a handset. What tells them apart is change.

**Code Solution**
Every look learns its resting level and is judged against the higher of the two: the threshold of the band, or 6 dB above its own rest.
```c
int32_t vp_channel_threshold_dbm(const DetectState* state, ThresholdMode mode, int32_t band_high_dbm, int32_t margin_db); // Auto only
```
The first window counts as rest unless it is more than 12 dB over the threshold; a level held for 20 s is adopted; nothing above −75 dBm ever is. A
strong carrier that never goes away is the business of the watchdog: one alert, then silence after 12 s, until it has been gone for 3 s.

The 6 dB were fixed until 2.4.0, and that made Sensitivity 15, 16 and 17 useless: they ask for 5, 4 and 3 dB over the noise, and the resting level of
every channel is the noise. Now the margin follows the sensitivity down to 4 dB (`vp_baseline_margin_db()`); the rest of the way goes the judge of a
whole frame, which needs no resting level at all (Q108).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'DetectState d; memset(&d, 0, sizeof d); for(uint32_t t = 0U; t < 60U; t++) { CHECK(vp_channel_threshold_dbm(&d, ThresholdAuto, -97, 6) >= -97); vp_baseline_update(&d, (t & 1U) ? -88 : -89, -97, 6, t * 1000U, BASELINE_ADOPT_MS); } const int32_t own = vp_channel_threshold_dbm(&d, ThresholdAuto, -97, 6); CHECK(own >= -84 && own <= -81); CHECK(vp_channel_threshold_dbm(&d, ThresholdManual, -80, 6) == -80); CHECK(vp_baseline_margin_db(SENSITIVITY_DEFAULT) == 6 && vp_baseline_margin_db(15U) == 5 && vp_baseline_margin_db(17U) == 4);' && echo "PASS: the hump at -88 dBm is rest, a handset 15 dB over it still counts"
```

---

### Q63. A start without a list finds the stations by itself
**Problem**
On a new card there is nothing to watch, and nobody told the owner to press a key.

**Symptoms & Logs**
`v2.6.1 start: 0 uplinks loaded, mode HYBRID, no usable uplink list: full calibration (discovery)`, then a progress bar for about 7 s (behind the list of the keys, Q110) and
`Discovery added N uplinks, config saved`. With a list: `quick calibration`.

**Root Cause**
Every start asked for the quick calibration, which measures the background only. Looking for stations belongs to the full one.

**Code Solution**
```c
// app/vp_app.c: a missing file, an empty one and an unreadable one all mean "no list"
app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;
```
A discovery that finds nothing writes nothing, so the next start looks again.

**Verification & Debugging Loop**
```bash
grep -q "have_list ? CalibrateQuick : CalibrateFull" tetra_sniffer/app/vp_app.c && echo "PASS no list, full calibration" || echo "FAIL the start-up request"
```
Scenarios `fresh_start` and `existing_list`; the controls `start-no-auto-discovery` and `start-discovery-with-list` put each wrong choice back.

---

### Q65. The external module had no power, and GDO2 no level
**Problem**
A board that takes its supply from pin 1 of the header never answered.

**Symptoms & Logs**
The probe ran on both wirings and ended with `Radio: internal CC1101`. Now the log starts with `Ext module: 5 V switched on for the probe`.

**Root Cause**
Pin 1 carries 5 V only while somebody asks for it. The firmware's own Sub-GHz app switches it on before it looks for a module. Its driver also
holds GDO2 high while receiving, because some boards switch their antenna path with it.

**Code Solution**
```c
// core/vp_cc1101.c: ours only when nobody asked the power service for it and the rail itself is off
bool vp_power_switch_is_ours(bool requested, bool rail_on) { return !requested && !rail_on; }
```
What the app switched on it switches off: when nothing answers, when the module is lost, at the exit. A 5 V somebody else switched on is left alone.
The GPS shares it (`platform/vp_power.c`): the last user turns off the light.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(vp_power_switch_is_ours(false, false) && !vp_power_switch_is_ours(true, false) && !vp_power_switch_is_ours(false, true) && !vp_power_switch_is_ours(true, true));' && echo "PASS: whose 5 V it is"
grep -q "VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV" tetra_sniffer/platform/vp_radio_hal.c && echo "PASS GDO2 is high while receiving" || echo "FAIL GDO2"
```

---

### Q66. A module lost on the road, and why "idle" is no sign of life
**Problem**
The module shakes loose and the app measures nothing for the rest of the drive.

**Symptoms & Logs**
`External CC1101 lost: N accesses in a row failed, none worked for 5000 ms or more; the internal CC1101 measures from now on`, then a quick
calibration.

**Root Cause**
A chip without power holds its line at zero, and a status byte of zero means "ready, idle". Code that waits for IDLE is satisfied by a dead module, and
would reset its counter of failures at every channel.

**Code Solution**
Only an answer that a living chip alone can give counts: the state RX. Five failures in a row **and** five seconds without a sign of life change the
radio, once per run; a contact that flickers keeps its module.
```c
bool vp_cc1101_link_lost(uint32_t failed_in_row, uint32_t min_failures, uint32_t now_tick, uint32_t last_ok_tick, uint32_t lost_ticks);
```

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(!vp_cc1101_link_lost(4U, 5U, 9000U, 0U, 5000U) && !vp_cc1101_link_lost(50U, 5U, 4999U, 0U, 5000U) && vp_cc1101_link_lost(5U, 5U, 5000U, 0U, 5000U)); CHECK(vp_cc1101_link_lost(5U, 5U, 10U, 0xFFFFFFFFU - 5000U, 5000U));' && echo "PASS: five failures and five seconds, also across the wrap of the clock"
```
Scenarios `ext_lost_fails_over` (gone for good), `ext_dies_mid_run` and `ext_bus_flapping` (must keep the module).

---

### Q76. Which oscillator core belongs to which band
**Problem**
The synthesizer has two cores. The firmware leaves the choice to the calibration; TI forces the high one near the top of every band.

**Symptoms & Logs**
None on the screen: a wrong core is a calibration that does not lock, or a level a few dB off.

**Root Cause**
TI's rule for 387–464 MHz: from 430.5 MHz the high core (TEST0 = 0x09, FSCAL2 = 0x2A), below it the reset values (0x0B, 0x0A). The other bands switch at
322.88 and 861 MHz. The firmware's wider bands follow the TI band they extend.

**Code Solution**
`vp_cc1101_vco_high()` holds the rule. The two registers are written only when the choice changes, that is, twice per step from TETRA to PMR. TI's core is
tried first, the other one when it does not lock (Q79).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(!vp_cc1101_vco_high(381012500UL) && !vp_cc1101_vco_high(394987500UL) && vp_cc1101_vco_high(PMR_START)); CHECK(!vp_cc1101_vco_high(430499999UL) && vp_cc1101_vco_high(430500000UL));' && echo "PASS: TETRA on the low core, PMR446 on the high one"
```

---

### Q79. A channel the synthesizer did not lock on is not measured
**Problem**
Below 387 MHz the synthesizer may not lock, and then it receives whatever frequency it drifts to.

**Symptoms & Logs**
`CC1101: no PLL lock at 381012500 Hz with either VCO core (1 so far)`, at the 1st, 2nd, 4th, 8th … time; at the end `N tunes without a PLL lock`.

**Root Cause**
The firmware calibrates in `furi_hal_subghz_set_frequency()` and never reads the result. After a calibration FSCAL1 = 0x3F means "no lock" (SWRS061,
errata SWRZ020).

**Code Solution**
`vp_radio_hal_set_frequency()` reads FSCAL1 after every tune, tries the other core once and returns 0 when neither locks. The look keeps its state: where
nothing was measured, no alert is raised and no transmission ends. A look that missed one of its four turns counts as not heard at all, because a burst
could hide in the hole. The chip no longer calibrates a second time on its own
(MCSM0 = 0x08), so the calibration that is checked is the one it receives with.

**Verification & Debugging Loop**
```bash
grep -q "if(heard->count == 0U) return;" tetra_sniffer/workers/vp_radio_worker.c && grep -q "VP_CC1101_FSCAL1_NO_LOCK" tetra_sniffer/platform/vp_cc1101_spi.c && echo "PASS no lock, no verdict" || echo "FAIL the lock check"
```
Scenarios `ext_pll_no_lock`, `ext_pll_retry`, `ext_pll_lost_mid_activity`, `vco_fallback_internal`.

---

### Q87. The register set, and three rules that did not survive the documents
**Problem**
The owner brought exact register values for 380–385 MHz and three timing rules. Each had to stand up to the documents it came from.

**Symptoms & Logs**
The rules: 450 µs of settling after RX, a dwell of 16 to 18 ms, a cache of calibrations refreshed every 15 s.

**Root Cause**
The registers are SmartRF's narrow-band set and agree with the datasheet. The rules do not: DN505 puts a valid level at 1.3 to 2.1 ms in this filter;
a dwell of 18 ms sees one TETRA burst in three (Q12); and the firmware calibrates at every tune, so a cache saves nothing.

**Code Solution**
The registers went into the preset of both chips, 23 pairs, each explained in `core/vp_cc1101.c`: `MDMCFG4` 0xF5, `AGCCTRL2/1/0` 0x03 / 0x40 / 0x91,
`TEST2/1` 0x81 / 0x35, `FIFOTHR` 0x47, `FSCAL3` 0xE9, `MCSM0` 0x08. The scan listens for a whole frame (Q12), waits as long as DN505 says (Q18), and has no cache.

**Verification & Debugging Loop**
```bash
MOM="${MOM:-/root/Momentum-Firmware}"; [ -d "$MOM/lib/drivers" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
MOMENTUM_DIR="$MOM" python3 -I tests/check_cc1101_constants.py | tail -n 1
```

---

### Q88. One press of the talk button is one alert, on the right channel
**Problem**
One press next to the Flipper gave twenty alerts in three seconds, on neighbouring channels, and the banner often named the wrong one.

**Symptoms & Logs**
```text
ALERT TETRA UL 381387500 Hz, peak -60 dBm      <- the handset
ALERT TETRA UL 381362500 Hz, peak -63 dBm      <- the skirt of the filter
ALERT TETRA UL 381412500 Hz, peak -63 dBm
```

**Root Cause**
The detector confirms places on the dial. A strong handset is heard beside its own channel too, and each of those places falls silent between two
bursts and confirms again. Nothing above the detector knew that all of this was one transmission.

**Code Solution**
`core/vp_txtrack.c` follows one transmission per band.
* Its first confirmation is the alert. Which channel it is comes right after (Q103).
* Whatever else confirms in the band while it lasts is no news: "Still active" in the report when the same look confirms again, nothing otherwise. A look
  that hears it 3 dB louder moves the name there.
* It is over when the look that confirmed it is quiet and nothing was heard in the band for 1.5 s. The end is told 1.2 s later, because people take a
  breath: what comes meanwhile within 50 kHz goes on with the same transmission, what comes further away is another handset and a new alert.

Until 2.4.0 the end was told at once and the 1.2 s only held back the alert. A pause of two seconds then gave one "Alert" and two "Activity ended"
lines, and the times in the report did not add up.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpTxTrack t; vp_tx_reset(&t); VpTxSession e; const VpTxSpans s = {TX_HANG_MS, TX_POST_GUARD_MS}; ChannelPick p = {.freq = 381387500UL, .kind = KindUplink}, q = {.freq = 381362500UL, .kind = KindUplink}; const VpTxWindow w = {.above = true, .confirmed = true, .repeat = false, .peak_dbm = -60, .high_dbm = -90}, side = {.above = true, .confirmed = true, .repeat = false, .peak_dbm = -63, .high_dbm = -90}, quiet = {.above = false, .peak_dbm = -104, .high_dbm = -90}; CHECK(vp_tx_window(&t, &p, &w, 100U, &s, &e) == VpTxNew); CHECK(vp_tx_window(&t, &q, &side, 160U, &s, &e) == VpTxNone); CHECK(vp_tx_window(&t, &p, &quiet, 300U, &s, &e) == VpTxNone); CHECK(!vp_tx_expire(&t, VpTxLaneTetra, 160U + TX_HANG_MS + 100U, &s, &e)); CHECK(vp_tx_window(&t, &p, &w, 2200U, &s, &e) == VpTxNone); CHECK(vp_tx_window(&t, &p, &quiet, 2300U, &s, &e) == VpTxNone && vp_tx_expire(&t, VpTxLaneTetra, 2200U + TX_HANG_MS + TX_POST_GUARD_MS, &s, &e) && e.start_tick == 100U && e.last_seen_tick == 2200U);' && echo "PASS: the skirt is no second alert, a breath of two seconds no second transmission"
```
Tuned in the simulator's model of a handset, not with a real one. If yours is announced twice, the spans are `TX_HANG_MS`, `TX_POST_GUARD_MS`, `TX_GUARD_HZ` and
`TX_RECENTER_DB` in `core/vp_config.h`. Scenarios `ptt_one_alert`, `pmr_splatter_centre`, `two_handsets`.

---

### Q102. A short press was missed although its channel was on the list
**Problem**
A handset keyed for half a second next to the Flipper raised no alert almost half of the time.

**Symptoms & Logs**
Nothing in the log: nobody listened to the channel while it was used. A list of 34 uplinks has 31 side by side, as base stations use blocks of channels, and
a tour took 1.9 s.

**Root Cause**
One channel at a time, a whole frame for each. Most of that time was spent on the silence of the other three slots, and half of the filter's width on
nothing: it is 58 kHz wide, a channel fills 24.3.

**Code Solution**
Two channels that stand side by side share one LOOK (`core/vp_look.h`): the radio is tuned to the middle between them and hears both whole, with the noise of
one. And two looks share one frame, in turns (Q12). So a hand of two looks covers up to four channels in 57 ms:
```c
// core/vp_look.c: every other look first, then the ones between them
(void)vp_look_uplink(list, (twice < looks) ? twice : ((twice - looks) | 1U), &out->look[i]);
```
The order matters because a strong handset is heard in the look beside its own too. Visited one after the other, both would listen at the same moment and
then not for a whole tour. Half a tour apart, they are two chances.

| By calculation: 34 uplinks, 31 of them side by side | 2.4.0 | 2.5.0 |
|---|---:|---:|
| one tour | 1.87 s | 0.56 s |
| a strong handset talks for 0.3 s: caught | 31 % | 63 % |
| ... 0.5 s | 61 % | 96 % |
| ... 1 s | 94 % | 100 % |
| from the press to the alert, on average | 0.54 s | 0.30 s |

The model takes the level of the noise from TI's DN505 and the functions of the app as they are. Nobody has counted presses with a stopwatch.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'FrequencyList l; vp_frequency_list_clear(&l); for(uint32_t i = 0; i < 31U; i++) CHECK(vp_frequency_list_add(&l, UPLINK_MIN + (40U + i) * DOWNLINK_STEP)); for(uint32_t i = 0; i < 3U; i++) CHECK(vp_frequency_list_add(&l, UPLINK_MIN + (100U + 7U * i) * DOWNLINK_STEP)); CHECK(vp_look_uplink(&l, 999U, NULL) == 19U); Scheduler s; memset(&s, 0, sizeof s); uint32_t heard[CHANNEL_COUNT] = {0}; uint32_t before = 0U; for(uint32_t n = 0; n < 19U; n++) { VpHand h; CHECK(vp_scheduler_next(&s, ModeMonitorUl, &l, &h) && h.count == 2U); for(uint32_t k = 0; k < 2U; k++) { for(uint32_t c = 0; c < h.look[k].count; c++) heard[h.look[k].first + c]++; if(before != 0U) CHECK(h.look[k].freq > before + 2U * DOWNLINK_STEP || h.look[k].freq + DOWNLINK_STEP < before); before = h.look[k].freq; } } for(uint32_t i = 0; i < l.count; i++) CHECK(heard[l.uplink[i]] == 2U);' && echo "PASS: 34 channels are 19 looks, two tours in 19 frames, never two neighbours in a row"
```

---

### Q103. The alert first, the channel afterwards
**Problem**
Between the moment a transmission was confirmed and its light and sound the app looked for the right channel, and that took longer the more surely it was
done.

**Symptoms & Logs**
In the simulator, a one-channel list: 463 ms from the carrier to the alert in 2.3.0, 266 ms in 2.4.0. With a card that takes a second per write: more
than 4 s in 2.3.0.

**Root Cause**
The strongest of the neighbours was taken for the channel. But inside the filter they all sound alike: a carrier 25 kHz off the middle is as loud as one in
the middle, so the answer was a matter of luck, and each neighbour cost a window. And the "Alert" line went to the session log before the lights, and
a full buffer means a write.

**Code Solution**
The owner is told at once, with the frequency the radio was tuned to. Then the radio finds out which channel it was, the way a pair of scales does
(`tx_locate()` in `workers/vp_radio_tx.c`): it listens on both sides of the channel it suspects, just far enough for the signal to sit on the edge of the filter.
On the right channel both sides are equally loud, or equally silent. One channel off, one side hears it whole and the other not at all, and that
is the direction to go.
```c
#define TX_SIDE_UL_HZ    37500UL // a TETRA channel is 24.3 kHz wide: a third of it is left inside
#define TX_SIDE_PMR_HZ   31250UL // a PMR carrier is narrow: just outside
```
A key that is released together with the alert leaves only the end of its last burst, and just the side that listens first can hear that: it looks like a
handset one channel lower. When nobody is heard down there and that channel is not on the list, the radio goes back and asks once more. In a list
of single channels that takes the wrong names of such presses from 13 in a hundred to almost none. Side by side in a long list they stay a
matter of luck: the look that hears a handset first is often not its own, and there is no time left to walk (calculated).

The banner follows within about 0.2 s. The "Alert" line of the report names one channel and one level for good, so it waits a second (`TX_NAMED_MS`), in
which the scan comes round once more and may have heard it better.

Measured in the simulator: 155 to 230 ms from the carrier to the alert with one channel in the list. A melody the owner is listening to in the settings
does not delay the siren: it is cut, and the siren follows about 0.12 s after the lights.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('tetra_sniffer/workers/vp_radio_tx.c', encoding='utf-8').read()
f = c[c.index('void vp_radio_tx_window('):]
print('PASS' if f.index('tx_alert(app, &pick') < f.index('vp_radio_log_ended(') < f.index('tx_locate(app, look)') else 'FAIL', 'the owner, then the report, then the channel')
EOF
python3 -I tests/probe_pure.py 'const VpLook l = {.freq = 381025000UL, .kind = KindUplink, .first = 40U, .count = 2U}; VpSearch s = vp_search_begin(&l); CHECK(s.channel == 40U && vp_search_step(&s, -200, -140, true, CHANNEL_COUNT) && s.channel == 41U && !vp_search_step(&s, -176, -180, true, CHANNEL_COUNT) && s.channel == 41U); s = vp_search_begin(&l); CHECK(vp_search_step(&s, -100, -200, true, CHANNEL_COUNT) && s.channel == 39U && vp_search_step(&s, -198, -199, false, CHANNEL_COUNT) && !vp_search_step(&s, -198, -199, true, CHANNEL_COUNT) && s.channel == 40U);' && echo "PASS: the search follows the louder side, stops when the scales are even, and asks once more after a step into silence"
```
Scenarios `alert_latency`, `alert_before_card`, `siren_cuts_audition`, `the_right_channel`; they print the times.

---

### Q104. A module without a lock kept the processor for itself, and Back long did nothing
**Problem**
With an external module whose synthesizer locks nowhere in the band, the app could not be left.

**Symptoms & Logs**
```text
CC1101: no PLL lock at 381012500 Hz with either VCO core
```
over and over; holding Back or OK had no effect. In the simulator: 285,957 tunes in 1.5 s.

**Root Cause**
A tune that does not lock is given up without a measurement, and the measurement is where the radio thread sleeps. The thread went round without
ever waiting. It runs at a higher priority than the firmware's timer service, and it is that service which turns a held key into a long press.

**Code Solution**
```c
// platform/vp_radio.c
if(vp_radio_hal_set_frequency(app, freq) == 0U) {
    furi_delay_tick(1U); // nothing was measured and nothing slept
    return false;
}
```
1,335 tunes in the same 1.5 s, and the keys work.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('tetra_sniffer/platform/vp_radio.c', encoding='utf-8').read()
i = c.index('if(vp_radio_hal_set_frequency(app, freq) == 0U) {')
print('PASS' if 'furi_delay_tick(1U);' in c[i:c.index('return false;', i)] else 'FAIL', 'a tune without a lock sleeps for a tick')
EOF
```
Scenario `no_lock_leaves_time`; it prints the number of tunes.

---

### Q107. Another mode in the middle of a transmission
**Problem**
The owner changes from Hybrid to TETRA while a handset is talking, and the report says that it stopped. And a handset that talks when he comes back to
a band is passed over in silence.

**Symptoms & Logs**
```text
...,2.0,Alert,TETRA UL,41,381.012500,-60,...
...,2.0,Mode change,...
...,2.0,Activity ended,TETRA UL,41,381.012500,-60,,,0.0,...      <- the handset went on for three seconds
```

**Root Cause**
A mode change closed every transmission, also in a band that the new mode scans too. And the detectors of the channels left behind stayed "active": on
the way back their first confirmation looked like the repetition of an old one, and only a first confirmation begins a transmission.

**Code Solution**
```c
// workers/vp_radio_tx.c, vp_radio_tx_mode(): only a band the new mode does not scan is closed, and its looks start afresh
if(!vp_tx_lane_scanned(VpTxLaneTetra, mode)) {
    tx_finish_lane(app, VpTxLaneTetra);
    vp_detect_unlatch(app->uplink_detect, UPLINK_LOOKS_MAX); // the resting levels are kept
}
```

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(vp_tx_lane_scanned(VpTxLaneTetra, ModeHybrid) && vp_tx_lane_scanned(VpTxLanePmr, ModeHybrid) && !vp_tx_lane_scanned(VpTxLanePmr, ModeMonitorUl) && !vp_tx_lane_scanned(VpTxLaneTetra, ModePmr));' && echo "PASS: Hybrid scans both bands, the others one"
```
Scenario `mode_change_keeps_activity`.

---

### Q108. A handset too weak for the threshold: the frame is judged as a whole
**Problem**
A handset a street further on stays under the threshold, although on a graph of the levels its bursts are plain to see.

**Symptoms & Logs**
Nothing. At the default sensitivity the threshold lies 6 dB over the median of the peaks, that is 9 dB over the noise itself.

**Root Cause**
A single level says little. In a 58 kHz filter the noise jumps by 1.6 dB from one reading to the next and by 5 now and then, so a threshold for single
levels has to stay far above it. But a handset is never a single level: twelve in a row, and silence before and after.

**Code Solution**
`vp_burst_in_frame()` in `core/vp_burst.c` takes the 57 levels of a frame as a ring, finds the ten in a row with the largest sum and compares their mean with the
mean of the rest. Noise alone keeps the two within 1.5 dB of each other. So the frame is measured against itself: no floor is needed and no resting level,
and a hum that never stops has no silence to stand out from.
```c
VpBurst vp_burst_in_frame(const int8_t* level, int32_t high_dbm, int32_t margin, uint32_t* at); // Clear, Faint or None; where the run begins
```
*Clear* means seven of the ten are over the threshold. *Faint* means the run stands out by the margin the owner chose (20 dB minus the sensitivity, never
less than 3). Three frames in a row have to agree, and a burst has to come back in the same place: a handset keeps its slot (`vp_burst_same_slot()`).

By calculation, one second of speech is caught at the default sensitivity from 6 dB over the noise on (2.4.0: from 10 to 12), at Sensitivity 17 from 2 to
4 dB on. In 60 hours of plain noise there was no false alarm. In Manual the owner's number counts and nothing below it.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'int8_t l[FRAME_SAMPLES]; uint32_t at = 0; for(uint32_t i = 0; i < FRAME_SAMPLES; i++) l[i] = (int8_t)(((i >= 20U) && (i < 32U)) ? -52 : -66 - (int)(i & 1U)); const int32_t m = vp_burst_margin(false, SENSITIVITY_DEFAULT); CHECK(m == 12 && vp_level_dbm(-52) == -100); CHECK(vp_burst_in_frame(l, -90, m, &at) == VpBurstFaint && at >= 20U && at <= 22U); CHECK(vp_burst_in_frame(l, -90, 0, &at) == VpBurstNone); memset(l, -52, sizeof l); CHECK(vp_burst_in_frame(l, -90, m, &at) == VpBurstNone && at == BURST_STEADY); CHECK(vp_burst_same_slot(1000U, 1057U) && vp_burst_same_slot(1000U, 1170U) && !vp_burst_same_slot(1000U, 1028U));' && echo "PASS: 7 dB of contrast make a handset 10 dB under the threshold, a steady hum makes none"
```
Scenario `faint_handset`.

---

### Q109. The clicks of a motor passed for a handset
**Problem**
Next to a dimmer, a motor or a relay the radar alerted on one channel after another. After a while it went silent altogether.

**Symptoms & Logs**
Alerts with a duration of 0.0 s on channels all over the list, then `WATCHDOG muted (continuous carrier)`.

**Root Cause**
A click lasts a few milliseconds and is heard everywhere at once. Two loud levels were enough for a window (`MIN_HITS`), and with 25 clicks a second every
window held some. The watchdog, which looks for carriers that never go away, saw one on each channel and muted them.

**Code Solution**
Three rules, each for its own reason:
* *Loudness buys nothing.* In the judge of a frame a level counts at most a quarter more than the margin, so eight of the ten have to agree. A click of 4 ms
  cannot make up a burst of 12.8, however loud it is.
* *A first sight decides nothing.* Twenty levels in turns are enough to suspect something, never to announce it. Whatever is there calls for a whole
  frame; that one, and the two after it, decide (`worker_visit()`).
* *The watchdog hears only of what was confirmed.* A suspicion that does not hold is no carrier.

By calculation with clicks 18 dB over the noise: at 25 a second 2.4.0 has a false alarm in every single minute, 2.5.0 none in six hours. If the clicks last up to 8 ms
and come 40 times a second, Sensitivity 17 still falls for them in 3 minutes out of 120.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'int8_t l[FRAME_SAMPLES]; uint32_t at = 0; for(uint32_t i = 0; i < FRAME_SAMPLES; i++) l[i] = (int8_t)(((i >= 20U) && (i < 24U)) ? 20 : -66 - (int)(i & 1U)); CHECK(vp_level_dbm(20) == -64); CHECK(vp_burst_in_frame(l, -90, vp_burst_margin(false, SENSITIVITY_MAX), &at) == VpBurstNone);' && echo "PASS: 4 ms at -64 dBm are a click, at the highest sensitivity too"
python3 -I tests/check_source_contracts.py | grep -c "first sight"
```
Scenario `clicks_are_no_handset`.

---

### Q112. One base station on three channels
**Problem**
A list made next to a base station held its two neighbours as well, and every tour visited them.

**Symptoms & Logs**
Three uplinks 25 kHz apart in `uplink.cfg` for one station; three "Base station" lines with nearly the same level.

**Root Cause**
The filter hears a carrier 25 kHz to either side of its middle, a little weaker. The discovery took every channel over the threshold for a station.

**Code Solution**
Only a channel that neither neighbour outshines is a station of its own:
```c
bool vp_peak_is_own(const int8_t* peaks, uint32_t count, uint32_t index); // core/vp_detect.c
```
Two stations side by side are both kept when they are equally loud; when one is louder, the uplink of the other lies inside the filter of its look anyway (Q102).
A list from an earlier version keeps its extra channels until "Clear Uplink List" and a full calibration.

A list that grows changes which channels share a look, so the state of every look starts afresh and a transmission that is being followed ends properly
(`vp_radio_tx_new_looks()`).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'const int8_t p[7] = {-101, -72, -70, -73, -100, -88, -88}; CHECK(!vp_peak_is_own(p, 7U, 1U) && vp_peak_is_own(p, 7U, 2U) && !vp_peak_is_own(p, 7U, 3U) && vp_peak_is_own(p, 7U, 5U) && vp_peak_is_own(p, 7U, 6U));' && echo "PASS: one station, one channel; two of the same level are two"
```
Scenarios `neighbour_smear`, `list_grows_live`.

---

## Keys, alerts and sound

### Q5. Short and long presses, and the key map of the radar
**Problem**
A long press also triggers the short-press action, and a held key keeps firing: the key map is unreliable.

**Symptoms & Logs**
A long press on OK opened the settings **and** flipped the mute; a direction key held by mistake started a calibration.

**Root Cause**
`applications/services/input/input.c` emits `InputTypeShort` for a press released before `INPUT_LONG_PRESS_COUNTS` and `InputTypeLong`
for a longer one, never both for one press; after a long press `InputTypeRepeat` events follow while the key stays down, and
`InputTypePress` and `InputTypeRelease` come with every press. Reacting to `InputTypeRelease`, which always follows, is what causes the
double action.

**Code Solution**
The map is data. `platform/vp_input.c` translates the five input types into `VpPress` values and `vp_radar_key()` in `core/vp_keys.c` is
the only table:

| Key | Short | Long |
|---|---|---|
| Up | previous mode | the list of the keys (Q110) |
| Down | next mode | Stealth |
| Left / Right | older / newer detection (Q111) | less / more sensitive, a step for every repeat |
| OK | mute (three in a row: Stealth, Q97) | settings |
| Back | full calibration | leave the app (Q98) |

```c
// core/vp_keys.c: one row per key; Press and Release carry no action, Repeat only the sensitivity
static const struct { uint8_t brief, held; } radar_keys[VpKeyBack] = {
    [VpKeyUp] = {RadarActionModePrev, RadarActionShowKeys},
    [VpKeyDown] = {RadarActionModeNext, RadarActionStealthToggle},
    [VpKeyRight] = {RadarActionHitNewer, RadarActionLevelUp},
    ...
```
The pad has been turned twice at the owner's wish. Until 2.3.0 Left / Right walked the modes. In 2.4.0 they took the sensitivity from Up / Down, in 2.5.0
they got the detections, and the sensitivity went to the held keys, where it can run. While a calibration runs (`busy`) only the mute, Stealth, the list of the
keys and leaving still work: the radar cannot change the mode or the level in the middle of a measurement run, and a short Back is swallowed.

A page that covers the radar comes first: on the list of the keys any short press turns the page and does nothing else, on a detection OK and Back
close it.

**Verification & Debugging Loop**
The program compiles the shipped `core/vp_keys.c` and checks the whole table: the map above, no action on Press and Release, no key whose
short and long press do the same thing, nothing that would start or change a measurement while busy, and no side effect on the list of the keys.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q5-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_keys.h"
int main(void) {
    int bad = 0, n = 0;
    static const struct { VpKey key; RadarAction on_short, on_long; } map[] = {
        {VpKeyUp, RadarActionModePrev, RadarActionShowKeys}, {VpKeyDown, RadarActionModeNext, RadarActionStealthToggle},
        {VpKeyLeft, RadarActionHitOlder, RadarActionLevelDown}, {VpKeyRight, RadarActionHitNewer, RadarActionLevelUp},
        {VpKeyOk, RadarActionMuteToggle, RadarActionOpenSettings}, {VpKeyBack, RadarActionCalibrateFull, RadarActionNone},
    };
    for(size_t i = 0; i < sizeof map / sizeof map[0]; i++) {
        if(vp_radar_key(map[i].key, VpPressShort, false, VpPageNone).action != map[i].on_short || vp_radar_key(map[i].key, VpPressLong, false, VpPageNone).action != map[i].on_long) { bad++; printf("FAIL: the map of key %d\n", (int)map[i].key); }
        if(vp_radar_key(map[i].key, VpPressShort, false, VpPageKeys).action != RadarActionTurnPage) { bad++; printf("FAIL: key %d does more than turn the page\n", (int)map[i].key); }
        n += 3;
    }
    for(int k = 0; k < VpKeyCount; k++) {
        for(int busy = 0; busy < 2; busy++) {
            const RadarKeyResult press = vp_radar_key((VpKey)k, VpPressPress, busy, VpPageNone), release = vp_radar_key((VpKey)k, VpPressRelease, busy, VpPageNone), repeat = vp_radar_key((VpKey)k, VpPressRepeat, busy, VpPageNone);
            const RadarKeyResult s = vp_radar_key((VpKey)k, VpPressShort, busy, VpPageNone), l = vp_radar_key((VpKey)k, VpPressLong, busy, VpPageNone);
            const bool level = (repeat.action == RadarActionLevelUp) || (repeat.action == RadarActionLevelDown);
            n += 4;
            if(press.action != RadarActionNone || release.action != RadarActionNone || (repeat.action != RadarActionNone && !(level && !busy))) { bad++; printf("FAIL: key %d acts on Press / Release / Repeat\n", k); }
            if(s.action != RadarActionNone && s.action == l.action) { bad++; printf("FAIL: key %d does the same on a short and on a long press\n", k); }
            if(busy && (s.action == RadarActionModePrev || s.action == RadarActionModeNext || s.action == RadarActionCalibrateFull || l.action == RadarActionLevelUp || l.action == RadarActionLevelDown || l.action == RadarActionOpenSettings)) { bad++; printf("FAIL: key %d changes something while busy\n", k); }
        }
    }
    if(bad) return 1;
    printf("PASS %d combinations: the map, only Short and Long act, busy keeps measurement runs undisturbed\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -I tetra_sniffer "$d/p.c" tetra_sniffer/core/vp_keys.c -o "$d/p" && "$d/p"
grep -q 'case InputTypeRepeat:' tetra_sniffer/platform/vp_input.c && grep -q 'case InputTypeRelease:' tetra_sniffer/platform/vp_input.c && echo "PASS the translation layer names all five input types" || echo "FAIL input types"
```
Host simulation: `radar_keys` (every direction key, short and held, idle and during a calibration), `pmr_hybrid`, `full_calibration`,
`back_keys`, `keys_page`. If a key does two things, look for a handler that reads `InputTypeRelease`.

---

### Q110. Nobody knew what the keys do
**Problem**
A user on GitHub had installed the app and asked for a "howto" in it: what are the keys for? The manual was two clicks away, on another screen.

**Symptoms & Logs**
None. Whoever does not know that OK can be held never finds the settings.

**Root Cause**
A radar with six keys, short, held and three times in a row, shows none of that.

**Code Solution**
The first start shows it: a page for the short presses, one for the long ones, five lines each, drawn while the calibration runs behind them
(`radar_draw_keys()` in `ui/vp_radar_draw.c`). Any key turns the page and does nothing else, because whoever reads it does not know the keys yet.
```c
// app/vp_app.c: once, and the file says so before anything else is written
app->keys_page = prefs->keys_page ? KeysFirstShort : KeysHidden;
app->prefs.keys_page = false;
app->prefs_save_request = prefs->keys_page;
```
* "Once" is a line of `settings.cfg`, `keys_page=off`. A file without that line comes from a version with other keys, so an update shows the list too.
* It costs no memory when it is shown: the lines are a table of icons and text numbers, drawn from the model of the radar.
* An alert closes any other page. This one stays until a key is pressed, because it does not come back by itself; light, vibration and siren work meanwhile.
  Opened again with Up held, it makes room for an alert like the others.
* An OK that turns a page does not count towards the three that switch Stealth (Q97).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "VPS1\nmode=tetra\nsiren=high\n"; CHECK(vp_prefs_parse(f, strlen(f), &p).accepted == 2U && p.keys_page && p.mode == ModeMonitorUl); const char* g = "VPS1\nkeys_page=off\n"; CHECK(vp_prefs_parse(g, strlen(g), &p).accepted == 1U && !p.keys_page); CHECK(vp_keys_turn(KeysFirstShort) == KeysFirstLong && vp_keys_turn(KeysFirstLong) == KeysHidden && !vp_keys_yield(KeysFirstShort) && vp_keys_yield(KeysShort));' && echo "PASS: a file of 2.4 shows the list, keys_page=off does not; two pages, and an alert waits"
```
Scenarios `keys_page`, `pages_every_language`, `lang_first_start_en`.

---

### Q111. What came before the last hit
**Problem**
The radar shows one hit, the last one. Two handsets in a minute, and the first one was gone from the screen.

**Symptoms & Logs**
None; it stood in the report on the card, which nobody opens on the street.

**Root Cause**
The counters and the LAST bar were made for one glance.

**Code Solution**
`core/vp_history.c` keeps the last 16 transmissions in a ring of 260 bytes: channel, peak, time of day, duration. Left walks to the older ones, Right to the
newer ones and back to the radar. One that is still on the air follows its channel and its peak, and gets its duration when it ends. Base stations
are not in it: a calibration finds them, they are no event.

The page goes away by itself after 8 s, with OK or Back, and at an alert.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpHistory h; memset(&h, 0, sizeof h); VpDateTime w; memset(&w, 0, sizeof w); for(uint32_t i = 0; i < 20U; i++) { vp_history_add(&h, VpHitTetraUl, 380012500U + i * 25000U, -70, &w); vp_history_end(&h, VpHitTetraUl, 1000U + i); } CHECK(vp_history_count(&h) == HISTORY_MAX && vp_history_at(&h, 1U)->lasted_ms == 1019U && vp_history_at(&h, HISTORY_MAX)->lasted_ms == 1004U && vp_history_at(&h, HISTORY_MAX + 1U) == NULL); CHECK(vp_history_step(0U, 5U, true) == 1U && vp_history_step(5U, 5U, true) == 5U && vp_history_step(1U, 5U, false) == 0U);' && echo "PASS: the last sixteen, the oldest is the end, Right leads back to the radar"
```
Scenario `hits_list`.

---

### Q35. When the siren may sound, and for how long it stays quiet
**Problem**
The siren is for a police handset right next to you. It must not cry for every distant one, nor for half an hour at a parked car.

**Symptoms & Logs**
```text
ALERT TETRA UL 381012500 Hz, peak -91 dBm          <- light and vibration
ALERT TETRA UL 381012500 Hz, peak -64 dBm, SIREN
```

**Root Cause**
Three things have to agree: how strong, how recent, and what the owner allowed. The level that counts is the peak of what was heard; the live number
on the screen changes with every sample.

**Code Solution**
```c
sound = (style == AlertStyleFull) && (siren_level != SirenOff) &&   // not muted, not Stealth, a volume
        vp_siren_due(vp_signal_is_extreme(peak_dbm), pause->sounded, now, pause->sound_tick, furi_ms_to_ticks(SIREN_COOLDOWN_MS));
```
* −65 dBm or stronger counts as "right here". How many metres that is depends on the antenna, the handset and the street.
* The pause is 31.3 s from the start of a siren: 1.2 s of sound, 0.1 s of slack, 30 s of silence. It is computed, because
  `notification_message()` returns before anything is played. Meanwhile an alert still gives light and vibration, at most one per 1.5 s.
* Every band has its own pause (Q101). The clock may wrap: times are subtracted, never compared.
* Until 2.4.0 only the first moment of a transmission was asked. A car that came round the corner talking, or a handset first heard in the look beside its
  own, got no siren. Now a transmission that grows by 3 dB is asked again (`VpTxLouder`, `VpTxMoved`). The light and the vibration are not repeated for a
  walkie-talkie: it gets the beep it did not have.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(!vp_signal_is_extreme(-66) && vp_signal_is_extreme(-65)); const uint32_t c = SIREN_COOLDOWN_MS; CHECK(c == 31300U && vp_siren_due(true, false, 0U, 0U, c) && !vp_siren_due(true, true, c - 1U, 0U, c) && vp_siren_due(true, true, c, 0U, c) && !vp_siren_due(false, true, 2U * c, 0U, c)); CHECK(vp_siren_due(true, true, 10U, 0xFFFFFFFFU - (c - 11U), c)); CHECK(vp_alert_style(false, false) == AlertStyleFull && vp_alert_style(true, false) == AlertStyleSilent && vp_alert_style(true, true) == AlertStyleNone);' && echo "PASS: the level, the pause, mute and Stealth"
```
Scenarios `siren_extreme`, `siren_when_close`.

---

### Q62. Three modes in the order HYBRID, MONITOR_UL ("TETRA"), PMR, without a wrap
**Problem**
The modes went round in a circle, so one press too many jumped from the last to the first, and a fourth mode did what the full calibration
does.

**Symptoms & Logs**
From PMR, one more press showed the first mode again. A start began in another mode depending on whether a list was saved.

**Root Cause**
`vp_mode_next()` was `(mode + 1) % ModeCount`: the modulo is the wrap. The fourth mode swept the downlink and saved uplinks, the same sweep with
the same confirmation as the full calibration (`workers/vp_calibration.c`).

**Code Solution**
```c
// core/vp_channels.c: no modulo, the ends stop
AppMode vp_mode_next(AppMode mode) {
    const uint32_t m = (uint32_t)mode;
    if(m >= (uint32_t)ModeCount) return MODE_AT_START;
    return (m + 1U < (uint32_t)ModeCount) ? (AppMode)(m + 1U) : mode; // the last mode stays
}
```
The order of the enum is the order of the screen and of the settings row "Mode". The first start begins in HYBRID, later ones in the mode the app
was left in (Q90). "Clear uplink list" keeps the mode: MONITOR_UL then has nothing to measure until a full calibration, or until the next
start, which has no list and discovers by itself (Q63).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'CHECK(vp_mode_next(ModeHybrid) == ModeMonitorUl && vp_mode_next(ModeMonitorUl) == ModePmr && vp_mode_next(ModePmr) == ModePmr); CHECK(vp_mode_prev(ModePmr) == ModeMonitorUl && vp_mode_prev(ModeHybrid) == ModeHybrid); CHECK(ModeCount == 3 && MODE_AT_START == ModeHybrid);' && echo "PASS: HYBRID, MONITOR_UL, PMR, and both ends stop"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=mode-right-wraps python3 -I tests/run_mutation_controls.py fast | tail -n 1
```
On the radar: Up on Hybrid and Down on PMR must do nothing (scenario `pmr_hybrid`).

---

### Q84. A siren without a thread of its own
**Problem**
A thread that plays a sound a few times an hour holds 2 KB of stack all day.

**Symptoms & Logs**
None; the cost shows in the free heap.

**Root Cause**
The tick of the screens comes every 100 ms, a siren needs a new frequency every 10. What does run that often is the firmware's timer service, with three
rules read in its sources: it has 1 KB of stack and every timer of the system in its queue, so nothing may wait or log there; `furi_timer_stop()` only
queues a request, `furi_timer_flush()` waits for it; and the speaker belongs to the thread that took it.

**Code Solution**
The whole life of a sound happens in the timer: take the speaker without waiting, play, fade out for 50 ms, give it back, set `done`. The next tick of the
main thread stops the timer and frees the place. A frame is a pure function of the time since the start (`core/vp_siren.c`, `core/vp_melody.c`), so a late
frame never shifts the tone. A speaker held by another program costs the sound, never the light and the vibration.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'SirenFrame f; CHECK(vp_siren_frame(150U, SirenHigh, &f) && f.sound && f.freq_hz > SIREN_FREQ_LOW_HZ && f.freq_hz < SIREN_FREQ_HIGH_HZ); CHECK(!vp_siren_frame(SIREN_YELPS * SIREN_YELP_MS, SirenHigh, &f)); CHECK(vp_siren_frame(150U, SirenOff, &f) && !f.sound);' && echo "PASS: a whoop is a function of time"
grep -q "furi_hal_speaker_acquire(0U)" tetra_sniffer/platform/vp_sound.c && echo "PASS the timer never waits for the speaker" || echo "FAIL the speaker"
```
If the exit has to wait longer than a second for a sound, the log says `SOUND: last sound over N ms`.

---

### Q91. Your own siren: a table on the card
**Problem**
The owner wants his own sound, written by hand on a phone, and whatever is in that file must never upset the timer that plays it.

**Symptoms & Logs**
`Melody song.csv: 29 steps, 5420 ms`, or the reason and the line: `Melody song.csv: duration out of range (line 7)`. In the settings a bad file gives
two low beeps and is not kept.

**Root Cause**
A file is somebody else's text: byte order marks, Windows line ends, a decimal point, a tone of 50 kHz, a step of an hour. The timer that plays it may not
wait, log or read the card (Q84).

**Code Solution**
* `core/vp_melody.c` reads the text into a fixed table of at most 96 steps, or refuses it with a reason. Durations are rounded to 10 ms, a repeat count that
  would pass 10 s is lowered, a comment with an unknown name stays a comment.
* `core/vp_melody_fmf.c` turns the notes of the Flipper's Music Player into the same table, in integers only. A song is cut where it stops fitting.
* A frame is found in the table by halves, not by walking through it.
* A playing melody is never changed: a new one waits until the old one has ended.
* On the row, Left / Right show a file and play it at once; OK keeps it; leaving forgets it.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpMelody m; const char* f = "# repeat_count=2\r\n" MELODY_HEADER "\r\n1500,1900,180,85\r\n0,0,100,0\r\n"; const VpMelodyParse r = vp_melody_parse(f, strlen(f), &m); SirenFrame fr; CHECK(r.error == MelodyOk && m.steps == 2U && m.total_ms == 560U && vp_melody_frame(&m, 0U, SirenHigh, false, &fr) && fr.freq_hz == 1500U && fr.volume_permille == 850U); const char* g = MELODY_HEADER "\n1500,1900,5005,85\n"; CHECK(vp_melody_parse(g, strlen(g), &m).error == MelodyErrDuration && m.steps == 0U);' && echo "PASS: CRLF and a directive read, a step over 5 s refused, nothing kept"
python3 -I tests/check_melody_files.py | tail -n 1
```

---

### Q97. Three quick OK for Stealth, and the beep of a walkie-talkie
**Problem**
Stealth should be one gesture away, on a key that already means "mute" (short) and "settings" (held).

**Symptoms & Logs**
`Stealth ON` after three presses. For a strong PMR446 handset: `ALERT PMR 446056250 Hz, peak -58 dBm, ROGER`.

**Root Cause**
A press cannot know that two more will follow. Waiting to find out would make the mute late every time.

**Code Solution**
The first two presses do what they always do: the mute goes on and off again. The third, within 400 ms, puts the mute back to what it was before the first
and changes Stealth instead (`vp_ok_taps_step()` in `core/vp_keys.c`). A held OK or any other key ends the count. The two tones of the walkie-talkie
(1000 Hz for 55 ms, 1500 Hz for 85 ms) follow the rules of the siren (Q35).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'SirenFrame f; CHECK(vp_roger_beep_frame(0U, SirenMid, &f) && f.sound && f.freq_hz == ROGER_LOW_HZ); CHECK(vp_roger_beep_frame(ROGER_LOW_MS, SirenMid, &f) && !f.sound); CHECK(vp_roger_beep_frame(ROGER_LOW_MS + ROGER_GAP_MS, SirenMid, &f) && f.sound && f.freq_hz == ROGER_HIGH_HZ); CHECK(!vp_roger_beep_frame(ROGER_MS, SirenMid, &f)); CHECK(OK_TRIPLE_WINDOW_MS == 400U);' && echo "PASS: 55 - 25 - 85 ms, two tones"
```
Scenarios `ok_triple_stealth`, `ok_triple_long`, `roger_pmr`, `roger_hybrid`, `roger_custom`.

---

### Q98. Back: short looks for stations, held leaves, and says goodbye
**Problem**
The most used action of the radar is a new calibration, and leaving by accident is a nuisance.

**Symptoms & Logs**
Short Back: `Calibration (full) started`. Held Back: two beeps of 1800 Hz and the app is gone, also in the middle of a calibration.

**Root Cause**
The firmware's dispatcher leaves a screen on every Back that nobody took, short or held. So the short one must be taken and the held one must not.

**Code Solution**
`vp_radar_key()` answers both questions: what to do, and whether the key is used up. The goodbye plays on the main thread after the timer of the sounds is
gone (`vp_sound_exit_beep()`), with mute and Stealth read before the threads stop. It costs the exit about 120 ms.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'RadarKeyResult r = vp_radar_key(VpKeyBack, VpPressShort, false, VpPageNone); CHECK(r.action == RadarActionCalibrateFull && r.consumed); r = vp_radar_key(VpKeyBack, VpPressLong, false, VpPageNone); CHECK(r.action == RadarActionNone && !r.consumed); r = vp_radar_key(VpKeyBack, VpPressShort, true, VpPageNone); CHECK(r.action == RadarActionNone && r.consumed); r = vp_radar_key(VpKeyBack, VpPressLong, true, VpPageHit); CHECK(!r.consumed); r = vp_radar_key(VpKeyBack, VpPressShort, false, VpPageHit); CHECK(r.action == RadarActionTurnPage && r.consumed);' && echo "PASS: short is taken, held is left to the dispatcher, also while busy"
python3 -I - <<'EOF'
c = open('tetra_sniffer/app/vp_app.c', encoding='utf-8').read(); c = c[c.index('void vp_app_free('):]
print('PASS' if c.index('vp_sound_deinit(app)') < c.index('vp_sound_exit_beep(') < c.index('view_dispatcher_remove_view(') else 'FAIL', 'the goodbye comes after the last sound and before the screens go')
EOF
```

---

### Q100. The settings open and close with a beep: when it is silent, and why it never sits on a siren
**Problem**
Opening and leaving the settings should be heard: one short beep in, a lower one out. The speaker already belongs to the siren, the roger beep,
the melodies and the error beep.

**Symptoms & Logs**
`sound_start` runs for a moment and the speaker plays 2000 Hz for 40 ms when OK is held on the radar, 1500 Hz when Back leaves the settings. No beep
with Mute Alerts, Stealth, Siren Volume Off, the Flipper's own Stealth Mode, Safe Mode after a crash of the sound, or while an alert sounds.

**Root Cause**
Every sound goes through `vp_sound_request()`, which keeps what cannot play now for later. A beep that waited for a siren would sound a second
after the key, for no reason anybody remembers; a beep that cut the siren would be worse. The sound also writes `lastrun.txt` at its start and
end, so that a crash while the speaker plays can be told apart: four writes to the card for each visit of the settings.

**Code Solution**
```c
// platform/vp_sound.c, vp_sound_request(): the answer to a key gives way to the alerts of the radio, and is not kept for later
if(sound_is_settings_beep(kind) && (radio_sounds || ((sound->pending & from_radio) != 0U))) { ...; return; }
// sound_is_recorded(): no lastrun.txt for a beep
return (kind != VpSoundConfirm) && !sound_is_settings_beep(kind);
// ui/vp_view_settings.c, the exit callback: asked for before the card is read, so the beep is not late
```
The tone is a pure function of time (`vp_settings_beep_frame()` in `core/vp_siren.c`), like every other sound. 70 % of the Siren Volume comes out
at about a third of its loudness, because the speaker HAL cubes the volume.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'SirenFrame f; CHECK(vp_settings_beep_frame(0U, true, SirenMid, &f) && f.sound && f.freq_hz == 2000U); CHECK(vp_settings_beep_frame(0U, false, SirenMid, &f) && f.freq_hz == 1500U && f.volume_permille == 490U); CHECK(!vp_settings_beep_frame(SETTINGS_BEEP_MS, true, SirenMid, &f) && !f.sound); CHECK(vp_settings_beep_frame(0U, true, SirenOff, &f) && !f.sound);' && echo "PASS: 2000 Hz in, 1500 Hz out, 40 ms, silent at volume Off"
python3 -I tests/check_source_contracts.py | grep -c "the settings open and close with their own beep"
```
Host simulation: `settings_beep`, `settings_beep_quiet`, `settings_beep_alert`, `flipper_stealth`.

---

### Q101. A walkie-talkie silenced the police siren for half a minute
**Problem**
In Hybrid, a PMR446 handset close by raised its alert, and a TETRA handset that came on the air right after it got neither light nor siren.

**Symptoms & Logs**
```text
ALERT PMR 446056250 Hz, peak -58 dBm, ROGER
ALERT TETRA UL 381012500 Hz, peak -55 dBm         <- no ", SIREN": 31 s of pause left by the roger beep
```

**Root Cause**
One set of pauses for two bands: `last_notify_tick` (1.5 s between two LED / vibration alerts) and `last_siren_tick` (31.3 s between two loud ones)
were shared. The pause exists so that ONE transmitter does not sound for ever; it was never meant to rank a walkie-talkie before a siren.

**Code Solution**
```c
// platform/vp_state.h: every band has its own pauses
typedef struct { uint32_t notify_tick; uint32_t sound_tick; bool sounded; } VpAlertPause;
VpAlertPause alert_pause[VpTxLaneCount];
```

**Verification & Debugging Loop**
```bash
grep -q "VpAlertPause alert_pause\[VpTxLaneCount\];" tetra_sniffer/platform/vp_state.h && echo "PASS one set of pauses per band" || echo "FAIL the pauses"
```
Scenario `bands_apart`.

---

## Screens, texts and settings

### Q44. Romanian on a font without Romanian letters
**Problem**
The fonts of the Flipper hold ASCII only. "Călin Cătălin" would be drawn as "Clin Ctlin".

**Symptoms & Logs**
Gaps in names and words; in the worst case a line cut in the middle of a letter of two bytes.

**Root Cause**
The text and the picture of the text have different needs.

**Code Solution**
The texts are kept in UTF-8 with their real spelling and go to the reports like that. Only what is drawn passes through `vp_ascii_fold()`: ă, â → a, î → i,
ș, ş → s, ț, ţ → t, typographic quotes and dashes to plain ones, anything unknown → `?`. Lines are broken on the folded text by its width in pixels
(`vp_wrap_text()`, with the measure of the canvas). Broken UTF-8 costs a question mark, never a crash.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'char f[64]; vp_ascii_fold("Călin Cătălin: Științe, „ține”", f, sizeof f); CHECK(!strcmp(f, "Calin Catalin: Stiinte, \"tine\"")); CHECK(vp_ascii_fold("a\xC0\x80" "b", f, sizeof f) == 4U && !strcmp(f, "a??b")); char tiny[6]; CHECK(vp_ascii_fold("Călin Cătălin", tiny, sizeof tiny) == 5U && !strcmp(tiny, "Calin"));' && echo "PASS: real spelling in, ASCII out, a full buffer is not overrun"
```
A `?` on the screen is a letter missing from `fold_codepoint()`.

---

### Q77. The texts of the screens in one block
**Problem**
The program lives in RAM, so every byte of it is heap the app does not have.

**Symptoms & Logs**
`verify_fap.py`: `FAIL: the image the loader copies into RAM is 74355 B, at most 74000 B`.

**Root Cause**
A table of `const char*` costs four bytes per text and per language, on top of the texts.

**Code Solution**
`core/vp_lang.c` lists every text once, in both built-in languages, in a macro that is expanded three times: into a struct with one array per text, into its
values, and into a table of 16-bit offsets. The other twelve languages are files the firmware unpacks to the card; one at a time is read into the heap.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(!strcmp(vp_str(VpLanguageEn, VpStrRowMode), "Mode") && !strcmp(vp_str(VpLanguageRo, VpStrRowMode), "Mod")); for(int i = 0; i < (int)VpStrCount; i++) CHECK(vp_str(VpLanguageEn, (VpStr)i)[0] != 0 && vp_str(VpLanguageRo, (VpStr)i)[0] != 0);' && echo "PASS: every text is there in both languages"
grep -q "static const uint16_t offsets" tetra_sniffer/core/vp_lang.c && echo "PASS two bytes per text" || echo "FAIL the offsets"
```

---

### Q78. A note above the first row of a list
**Problem**
The advice about a board and an antenna has to stand above the first setting, in fourteen languages, without pushing the setting out of sight.

**Symptoms & Logs**
With the note inside the last row nobody saw it.

**Root Cause**
The list is measured in pixels: rows of 17, lines of text of 9, a window of 51. A text above the rows needs a place of its own in that arithmetic.

**Code Solution**
`core/vp_settings_nav.c` counts the note as a head of so many lines. Standing on the first row, the window shows as much of the head as leaves the row whole;
one step down scrolls it away. The simulator checks that the note fits three lines in every language (`settings_head`).

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests, the geometry of the list among them" || echo "FAIL the logic tests"
```

---

### Q90. Every choice survives a restart, and calibrations that start by themselves
**Problem**
After a restart the radar was back at the defaults, and a long walk used the noise floors of the first minute.

**Symptoms & Logs**
Mode, threshold and volume forgotten. Now `settings.cfg` follows every change, and the log says `Auto full scan` or `Auto quick calibration`.

**Root Cause**
The same value is changed by a row of the settings, by a key of the radar and by the app itself. A "save" at each of those places would miss one sooner or
later.

**Code Solution**
One place compares the live values with the saved ones: `vp_state_sync_prefs_locked()`, once per pass of the radio thread, which also does the
writing. No key handler touches the card. The two automatic calibrations ask for exactly what the keys ask for, and only while the radio is quiet: no
transmission followed, no alert, no calibration running. Any calibration restarts both clocks.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "VPS1\nmode=pmr\nthreshold=manual\nsensitivity=3\nmanual_dbm=-85\nmute=on\nstealth=on\nsiren=low\nauto_scan=60\nsensitivity=99\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.skipped == 1U && p.mode == ModePmr && p.threshold_mode == ThresholdManual && p.sensitivity == 3U && p.manual_dbm == -85 && p.muted && p.stealth && p.siren_level == SirenLow && vp_auto_scan_period_ms(p.auto_scan) == 3600000U);' && echo "PASS: every key is read, a value out of its range is skipped"
```
Scenarios `settings_persist`, `auto_scan`, `auto_calibration`; the clock was moved forward there, nobody waited for hours.

---

### Q92. A settings.cfg edited on a phone was ignored
**Problem**
The owner edited the file by hand and the app started with the defaults, then wrote them over his lines.

**Symptoms & Logs**
`settings.cfg: 0 accepted, 0 skipped (no VPS1 line: ignored)`.

**Root Cause**
Three reasons, each enough alone: the file had grown past the size the app was willing to read, the editor had put a byte order mark in front of the first
line, and `mode=TETRA` was not `mode=tetra`.

**Code Solution**
Up to 4 KB are read, a longer file up to its last whole line. A byte order mark is skipped, case does not matter, `#` ends a value. One line that makes sense
is enough for the file to count as settings; a file with none is kept as `settings.cfg.bad` before the defaults are written. Every key is written under a
comment with its valid values.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "\xEF\xBB\xBF# my notes\r\nvps1\r\nMode = TETRA   # police\r\nmute=ON\r\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && p.mode == ModeMonitorUl && p.muted); const char* g = "mode=pmr\n"; CHECK(vp_prefs_parse(g, strlen(g), &p).header_ok && p.mode == ModePmr);' && echo "PASS: a byte order mark, spaces, capitals and notes are fine"
```

---

### Q93. Folders of melodies, reports, and a real reset
**Problem**
Hundreds of melodies in folders, reports that pile up, and a Reset that only looked like one.

**Symptoms & Logs**
Each key on the row "Custom File" walked a flat list; a quiet evening left an empty report; after a Reset some things were still the old ones.

**Root Cause**
No list of the files fits in the RAM of a Flipper. A report was opened by its first line instead of its first alert. And a running app cannot
start again from inside.

**Code Solution**
* One folder is shown at a time. A key reads it once and keeps only the neighbours of the shown name (`platform/vp_melody_store.c`).
* The first alert creates the report; what came before waits in 1 KB of RAM. "Clear Reports" deletes only `.csv` and `.tmp` files of its own folder.
* "Reset Settings" ends the app, deletes `settings.cfg` and asks the firmware's loader to start the same file again (`vp_app_relaunch()`).

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(vp_melody_path_ok("pack/12_morse/ro/sos.csv", 24U) && !vp_melody_path_ok("a/b/c/d/sos.csv", 15U) && !vp_melody_path_ok("../x.csv", 8U) && !vp_melody_path_ok("/x.csv", 6U));' && echo "PASS: three folders deep, never outside sounds/"
```
Scenarios `melody_folders`, `melody_pack`, `clear_reports`, `reset_settings`. The restart was tried against a model of the loader, not on a Flipper.

---

## Threads, files and memory

### Q9. What uplink.cfg holds, and what a power cut leaves of it
**Problem**
The list of uplinks must survive a restart, a power cut and an owner with a text editor.

**Symptoms & Logs**
```text
Config: 3 accepted, 0 skipped
uplink.cfg unusable: recovered 3 uplinks from uplink.cfg.tmp (moved back to uplink.cfg)
```

**Root Cause**
`storage_common_rename()` is not atomic: the firmware deletes the old file first and gives the new name afterwards. A battery that dies in between leaves a
complete `uplink.cfg.tmp` and no `uplink.cfg`.

**Code Solution**
Plain text: the line `VPL3`, then one frequency in Hz per line, `#` for comments. A line that is no uplink of the grid is skipped and counted, a file without
the first line is refused whole. A save writes the `.tmp`, syncs, closes and renames. At the start `uplink.cfg` wins; without it a complete `.tmp`
is the newest list there is and is moved back. A failed rename keeps the `.tmp` only when it is the only copy. `settings.cfg` goes the same way.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'FrequencyList l; const char* t = "# c\r\nVPL3\r\n380012500\r\n380012500\r\n380025000\r\nabc\r\n384987500\r\n"; ConfigParseResult r = vp_config_parse(t, strlen(t), &l); CHECK(r.header_ok && l.count == 2U && r.skipped == 3U); char buf[256]; const size_t n = vp_config_format(&l, buf, sizeof buf); FrequencyList m; r = vp_config_parse(buf, n, &m); CHECK(n > 0U && m.count == 2U && vp_frequency_list_at(&m, 1U) == 384987500UL); CHECK(vp_config_format(&l, buf, 10U) == 0U);' && echo "PASS: duplicates, off-grid lines and text skipped, the list survives the round trip"
```
Scenarios `power_cut_recovery`, `stale_tmp_ignored`, `both_unusable`, `rename_cut_restart`.

---

### Q13. Which threads there are, and why none of them is for the card
**Problem**
A thread that ends while another one still talks to it is a write into freed memory.

**Symptoms & Logs**
Rare crashes at the exit that no log explains.

**Root Cause**
In this firmware a thread's id is the address of its object. A flag sent to a thread that has been freed lands in somebody else's memory. A thread for
the card, which answered the radio thread after a slow write, could do exactly that.

**Code Solution**
| Thread | Stack | Does |
|---|---:|---|
| main | 4,096 B | the screens and their keys, the tick, the melodies on the card, start and stop of the GPS |
| `LesRadio` | 4,096 B | the radio, the alerts, the reports, `uplink.cfg` and `settings.cfg` |
| `LesGps` | 1,024 B | reads the module, only while the GPS is On |

Nobody signals a thread. A wish is a field under `state_lock`; the radio thread takes it at the start of a pass, so it is neither lost nor done twice. The
price of writing files on the radio thread is that a slow card delays the next channel; the alert goes out before its line is written (Q103).

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re, glob
c = ''.join(open(p, encoding='utf-8').read() for p in glob.glob('tetra_sniffer/**/*.c', recursive=True))
made = sorted(re.findall(r'furi_thread_alloc_ex\("(\w+)"', c))
print('PASS' if made == ['LesGps', 'LesRadio'] else 'FAIL', 'threads:', made)
print('PASS' if 'furi_thread_flags_set' not in c else 'FAIL', 'no thread is signalled')
EOF
```

---

### Q14. The order of starting and stopping
**Problem**
At the exit, screens, locks, records and threads have to go in an order that neither crashes nor leaks.

**Symptoms & Logs**
`furi_check failed` in `view_dispatcher_free`, or a thread running on freed memory.

**Root Cause**
The dispatcher takes itself off the screen while it is freed, so the GUI record must still be open, and no screen may be registered any more. Everything the
threads use has to outlive them.

**Code Solution**
`vp_app_free()`: clear `app_running` → join the radio thread → stop the GPS → end the sound → the goodbye → the light of the display → take the
screens off, free the dispatcher, close the GUI → the 5 V, the locks, the block of the app → the crash record last. At the start the radio thread
goes first: looking for a module and measuring takes two seconds, and nothing in it waits for the melodies.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('tetra_sniffer/app/vp_app.c', encoding='utf-8').read(); c = c[c.index('void vp_app_free('):c.index('void vp_app_run(')]
steps = ['app_running = false', 'furi_thread_join(app->radio_thread)', 'vp_gps_stop(', 'vp_sound_deinit(', 'view_dispatcher_remove_view(', 'view_dispatcher_free(', 'furi_record_close(RECORD_GUI)', 'furi_mutex_free(app->state_lock)', '    free(app);', 'vp_diag_close()']
at = [c.index('\n' + s) if s.startswith(' ') else c.index(s) for s in steps]
print('PASS' if at == sorted(at) else 'FAIL', 'the order of the shutdown')
EOF
```
Every scenario of the simulator ends with an exit and counts what is still open.

---

### Q31. No check of malloc() for NULL, on purpose
**Problem**
"Production code never trusts the allocator." Why are there no checks?

**Symptoms & Logs**
A Flipper without memory stops with `out of memory` on the crash screen; it does not go on with a NULL pointer.

**Root Cause**
`malloc()` of this firmware ends in `furi_check(pvReturn, "out of memory")`. A branch for NULL would be code that can never run and hides where the failure
really is handled.

**Code Solution**
What is needed for the app to work is taken without a check. What is optional asks first: `vp_heap_allows()` leaves 4 KB for the firmware, and without
them the About page, the melody or the GPS says no and the radar goes on.

**Verification & Debugging Loop**
```bash
MOM="${MOM:-/root/Momentum-Firmware}"; [ -f "$MOM/furi/core/memmgr_heap.c" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
grep -q 'furi_check(pvReturn, xWantedSize ? "out of memory"' "$MOM/furi/core/memmgr_heap.c" && echo "PASS malloc() of the firmware never returns NULL" || echo "FAIL the premise: look at every malloc() again"
```

---

### Q34. Who may touch what
**Problem**
Three threads share one block of memory. A field read by one while another writes it shows up as a wrong number once a week.

**Symptoms & Logs**
Nothing on the Flipper; `WARNING: ThreadSanitizer: data race` in the simulator.

**Root Cause**
A compiler does not know which thread runs a function. The rule has to be written next to the field.

**Code Solution**
`platform/vp_state.h` groups the fields of `VineApp` by who may touch them:

| Group | Rule |
|---|---|
| shared | every access under `state_lock`; the screens draw from a copy (`UiSnapshot`) |
| the uplink list | under `freq_list_lock`; the two locks are never held together |
| of the radio thread | no lock, nobody else reads them |
| of the main thread | no lock, keys and tick run on the same thread |

No lock is held while the card works or a notification is sent, except the small one of the crash record; the questions asked all the time read an atomic
copy instead (Q106).

**Verification & Debugging Loop**
```bash
python3 -I tests/check_source_contracts.py | tail -n 1
```
The whole simulation also runs under ThreadSanitizer (`tests/run_simulation.py tsan`). A report there names both accesses: move the field to the right
group instead of locking the one line.

---

### Q52. The crash record, and what it cannot say
**Problem**
A BusFault restarts the Flipper and leaves nothing behind. The same fault would come back at every start.

**Symptoms & Logs**
`The previous run did not finish (in flight: radio probe); crash #1`, then `Safe mode, switched off: radio probe`.

**Root Cause**
RAM does not survive. A file does, if it is written before the risky step and not after.

**Code Solution**
`lastrun.txt` is one line, for example `VP1 a=00 q=02 l=03 c=1`: running now, switched off, last crash, how many. Five operations write themselves in and
out: the start, the probe of the module, the siren, a write of the report, the exit. An operation still written in at the next start is where the last run
died. The probe, the siren and the report then stay off until the owner clears the row "Safe Mode" (`core/vp_safemode.c`).

It says **where**, never **why**. A battery pulled at the wrong moment looks like a crash.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpBreadcrumb c; memset(&c, 0, sizeof c); c = vp_breadcrumb_enter(c, VpOpBoot); c = vp_breadcrumb_enter(c, VpOpRadioProbe); const VpBreadcrumb n = vp_breadcrumb_recover(c); CHECK(n.crashes == 1U && n.active == 0U && vp_quarantined(&n, VpOpRadioProbe) && !vp_quarantined(&n, VpOpBoot) && !vp_quarantined(&n, VpOpSiren)); const VpBreadcrumb ok = vp_breadcrumb_cleared(n); CHECK(ok.quarantine == 0U && ok.crashes == 0U);' && echo "PASS: a run that died in the probe switches the probe off, clearing brings it back"
```

---

### Q59. The run trace: the last line is the last step it reached
**Problem**
The app crashed at the start on a Flipper without a cable. The serial log was gone, and "it died during the start" was all anybody knew.

**Symptoms & Logs**
```text
[402 ms, heap 97616 B] R00
[409 ms, heap 97616 B] RP1
[411 ms, heap 97616 B] RP3
```
A `trace.txt` on the card belongs to a run that never ended. At the next start it becomes `crash_trace.txt`; its last line names the step that did not finish.

**Root Cause**
A line that is only written may still sit in a buffer. And nothing can be written in the moment of the crash.

**Code Solution**
With the row "Debug Trace" On, every stage line is written **and** synced before the step it names. The file itself is the detector: a clean end renames it to
`last_trace.txt`. A trace that cannot be written is switched off, never the run. It stops at 400 lines.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('tetra_sniffer/platform/vp_diag.c', encoding='utf-8').read()
f = c[c.index('static void trace_line('):]; f = f[:f.index('\n}\n')]
print('PASS' if f.index('storage_file_write(') < f.index('storage_file_sync(') else 'FAIL', 'a line is written and synced')
print('PASS' if 'CRASH_TRACE_PATH' in c and 'LAST_TRACE_PATH' in c else 'FAIL', 'a crash and a clean end leave different files')
EOF
```
The codes are in Q86, the registers of a crash in Q57.

---

### Q67. Leaving safe mode without a computer
**Problem**
After a crash the switched-off part came back only when `lastrun.txt` was deleted by hand.

**Symptoms & Logs**
The row "Safe Mode" reads On, the siren stays silent.

**Root Cause**
Deleting the file would also erase the record of what is running right now, so a second crash of the same run would go unnoticed.

**Code Solution**
OK or Left on the row clears what was switched off and the history, and keeps the operations in flight. The siren and the reports work again at once, the probe
at the next start. The row cannot be switched on by hand.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpBreadcrumb c; memset(&c, 0, sizeof c); c.quarantine = VpOpSiren; c.crashes = 3U; c = vp_breadcrumb_enter(c, VpOpLog); c = vp_breadcrumb_cleared(c); CHECK(c.quarantine == 0U && c.crashes == 0U && c.active == VpOpLog);' && echo "PASS: the past is cleared, what runs now stays on record"
```

---

### Q80. A GPS that has nothing to say gives everything back
**Problem**
A GPS that is switched on without a module holds a thread, a serial port that others may want, and a share of the 5 V.

**Symptoms & Logs**
`GPS: no $GP / $GN sentence within 3 s: switched off`, or `GPS: it could not start: switched off`.

**Root Cause**
Nothing tells the app that a module is there, except what it says.

**Code Solution**
Only a sentence with a right checksum from a GPS (`$GP`, `$GN`) counts as heard. After 3 s without one the thread ends, the port, the expansion
service, the buffer and the 5 V are given back and the switch goes to Off. Without an external board at the start the row is locked. The app never sends a
byte to the module.

**Verification & Debugging Loop**
```bash
grep -q "GPS_NMEA_WAIT_MS" tetra_sniffer/app/vp_app.c && grep -q "expansion_enable(gps->expansion)" tetra_sniffer/workers/vp_gps.c && echo "PASS a silent module is given up, the serial port goes back" || echo "FAIL the GPS"
```
Scenarios `gps`, `gps_busy`, `gps_shares_5v`, `gps_silent_off`, `gps_safe_mode`.

---

### Q81. A report on a card that may be pulled at any time
**Problem**
A file held open is lost with the card. A file opened for every line wears the card and holds up the radio.

**Symptoms & Logs**
`CSV log: N lines written, M lost` at the end. `SD!` next to the switch after a write the card refused.

**Root Cause**
Writing is slow and may fail; measuring may not wait for it.

**Code Solution**
Lines wait in 1 KB of RAM and go to the card when it is nearly full, after 5 s, or at the end. One write is open, append, close. The name is the date and time
of the start; a name that exists gets a number, nothing is ever overwritten. A write that was cut short is cut back to its last whole line.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(CSVLOG_FLUSH_MS == 5000U && CSVLOG_BUFFER == 1024U && CSVLOG_NAME_ATTEMPTS == 99U);' && echo "PASS: 1 KB, 5 s, 99 names"
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests, the lines of a report among them" || echo "FAIL the logic tests"
```
Scenarios `csvlog_session`, `csvlog_card_failures`, `csvlog_no_clock`.

---

### Q113. A report nobody could read on the Flipper
**Problem**
The reports are CSV files. On a screen 21 letters wide a line of 17 columns says nothing, and a computer is not always at hand.

**Symptoms & Logs**
The line of one transmission: `2026-12-25,14:32:07,3127.4,Activity ended,TETRA uplink,49,381.212500,-61,-90,29,12.3,...`. The part that matters is two
times, a channel and a level.

**Root Cause**
The file is written for a spreadsheet. Three more things stand in the way: the names of the events are in the language of the session, a report has
no upper limit in size, and the radio thread may be writing to the very file one wants to read.

**Code Solution**
* `core/vp_reader.c` reads the file a sector (512 bytes) at a time and keeps one line at a time. Only lines with a frequency **and** a duration count: the app
  writes one per transmission, when it ends. No name of an event is compared, so a report of any language reads the same.
* The start is the time of the line minus the duration, also across midnight. The last 24 transmissions stay in a ring, all are counted.
* `platform/vp_reports.c` finds the next older or newer report in one pass over the folder. The names begin with the date, so their order is the order in time; a session without a clock comes last.
* The card is read in the main thread before the model of the settings is locked. The text hangs under its row like the About page and is freed when it closes.
* It opens with its own first line at the top of the window (`page_place()`), so the row and the disclaimer make room for it. The name of the file stands
  without `.csv`: with the ending it takes two lines of the 128 pixels.
* `vp_alert_vibrate_once()` runs only when a report was found, so nothing moves under the thumb when there is no newer or older one.
* The heap is asked first (`vp_heap_allows()`); about 4 KB while a report opens, 2.4 KB while it is read, nothing otherwise.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'char t[32]; vp_reader_title("2026-12-25_14-32-07.csv", t, sizeof t); CHECK(!strcmp(t, "25.12.2026 14:32")); vp_reader_title("session_0A1B2C3D.csv", t, sizeof t); CHECK(!strcmp(t, "session_0A1B2C3D"));' && echo "PASS: a report is named by its day and hour"
```
The rest: `tests/run_logic_tests.py` (`test_reader.inc`: lines written by the app's own writer, in pieces of every size, and noise) and the scenario
`reports_read`: no folder, a report still being written, foreign languages, 1,500 transmissions, Clear Reports with a report open.

---

### Q114. The report on the phone
**Problem**
A phone cannot see the card of the Flipper, and it takes no files by NFC: Android and iOS accept text or a link.

**Symptoms & Logs**
An NTAG216, the largest chip of its family, holds 888 bytes. The first line of a report alone has 1,429.

**Root Cause**
Three limits at once: what a tag may contain, what fits into the memory a loaded program leaves (about 30 KB), and what a reader can address (32 KB).

**Code Solution**
* The Flipper answers as an NFC Forum Type 4 tag (`core/vp_tag.c` over the firmware's ISO 14443-4A listener). The firmware has such a tag too; the answers are our
  own because a reader that asks for more than was announced stops the Flipper there, and a phone must not be able to write.
* The tag holds a link, and the report is what follows its `#` (`core/vp_pack.c`). A browser does not send that part to a server. `docs/report/report.js` puts the file
  together again, byte for byte.
* Nothing is said twice: the first two lines are the same in every report and shrink to one character each, a column equal to the one above is left out. 1,262 rows
  took 31,707 bytes instead of about 100 KB.
* What does not fit is left out from the oldest row on, whole rows only, and counted. The page says so and calls the file `_part.csv`.
* The tag takes what the heap can spare (`vp_heap_room()`): the firmware's part is 11 KB, 8 KB more stay free for the log and the settings.
* The NFC chip and the internal CC1101 share an SPI bus. The radar goes on until a phone asks its first question; then the radio worker rests for `NFC_REST_MS` after each one.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(NFC_TEXT_MAX + 72U < 32768U && NFC_REST_MS == 700U && NFC_HEAP_OVERHEAD == 11264U);' && echo "PASS: a tag stays inside what a reader can address"
```
The rest: `tests/check_report_page.py` (packs reports with the app's code, unpacks them with the page's, compares the bytes), `test_sheet.inc` and the scenarios `nfc_report`,
`nfc_languages`, `heap_low`, with a model of a phone in `tests/sim/sim_nfc.inc`. No real phone was used.

---

### Q86. The codes in trace.txt
**Problem**
Sentences like "before the first SPI read" cost 2 KB of a program that lives in RAM.

**Symptoms & Logs**
`[412 ms, heap 97616 B] RP3`

**Root Cause**
The sentence is needed next to the code, not on the card.

**Code Solution**
The macro takes both and compiles only the code (`platform/vp_diag.h`).

| Code | Step |
|---|---|
| `B00` `B01` `B99` `B100` `B101` | entry; around the allocation; the screens ended; everything freed |
| `BA` … `BV` | the steps of `vp_app_alloc()` |
| `R00` `R01` `R02` | radio thread started; radio chosen; module lost |
| `RP0` … `RP9`, `RPE` | the probe of the module: 5 V, bus, chip select, first read, reset, preset, GDO0 |
| `G01` `G02` | GPS started, stopped |
| `S00` `S01` `S10` `S11` `S12` | bytes of stack never used: main, radio |
| `OP+` / `OP-` | a recorded operation starts, ends (Q52) |
| `PREV CRASH`, `SAFE 0`, `END` | the last run died; safe mode cleared; a clean end |

**Verification & Debugging Loop**
```bash
grep -q '#define VP_STAGE(code, text) vp_diag_stage(code)' tetra_sniffer/platform/vp_diag.h && echo "PASS only the code is compiled" || echo "FAIL the macro"
```

---

### Q99. Where 3 KB of memory came from
**Problem**
The program had 1 KB left under its limit, and the block of the app held 5.6 KB for the whole run.

**Symptoms & Logs**
`p sizeof(VineApp)` in the debugger: 5612.

**Root Cause**
Two tables were wider than what they hold. An uplink is one of 200 channels, eight bits of information in a field of 32. The state of a channel had four bytes
of padding. And two long texts that the app only ever copies to the card were part of the program.

**Code Solution**
* `FrequencyList` keeps the number of the channel; `vp_frequency_list_at()` turns it into Hz.
* `DetectState` is 12 bytes and an assert keeps it there. Since 2.5.0 there is one per look instead of one per channel, 104 instead of 216.
* The note of a report and the example melody are assets of the `.fap`: the firmware unpacks them to the card and the app copies them in steps of 128 bytes.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(sizeof(DetectState) == 12U && sizeof(((FrequencyList*)0)->uplink) == MAX_FREQUENCIES);' && echo "PASS: 12 bytes per channel, one byte per uplink"
[ -s tetra_sniffer/assets/report/note.txt ] && [ -s tetra_sniffer/assets/sounds/custom_melody.csv ] && echo "PASS the long texts are assets" || echo "FAIL the assets"
```

---

### Q105. A crash when the app is closed from outside with the settings open
**Problem**
`loader close` on the command line, or a phone or PC that ends the app, crashed the Flipper when a melody was shown on the row "Custom File" and not yet
applied.

**Symptoms & Logs**
In the simulator: `SIM VIOLATION: mutex lock error 22`. With Back, or from any other row, nothing.

**Root Cause**
Such a request stops the event loop with the settings still on the screen. `vp_app_free()` ends the sound, then removes the views; removing the view
that is shown calls its exit callback, which put the melody in use back, through the lock of a sound that no longer existed.

**Code Solution**
```c
// ui/vp_view_settings.c, settings_exit_callback()
if(vp_state_is_running(app)) {
    vp_sound_request(app, VpSoundSettingsClose);
    vp_melody_store_browse_end(app);
}
```
What was only shown is forgotten anyway when the app ends.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('tetra_sniffer/ui/vp_view_settings.c', encoding='utf-8').read()
f = c[c.index('static void settings_exit_callback('):]; f = f[:f.index('\n}\n')]
print('PASS' if f.index('if(vp_state_is_running(app)) {') < f.index('vp_sound_request(') < f.index('vp_melody_store_browse_end(') else 'FAIL', 'the sound is touched only while the app runs')
EOF
```
Scenario `closed_from_outside`.

---

### Q106. Work nobody saw: look-ups on the card, a second pass over the folder, a radar copied behind the settings
**Problem**
The app worked, but did a good part of its work twice or for nothing. On a Flipper that is battery, and time the radio waits.

**Symptoms & Logs**
Counted in the simulator, before and after: seven `mkdir` calls for one changed setting, one alert and one report write, now none; two passes over the
folder for each key on "Custom File", now one; 150 locks per second on an idle radar, now 90; the GPS thread woken for each of 960 bytes a second, now
about 30 times.

**Root Cause**
Each write made sure its folders exist, although they are missing once in the life of a card. A step to the next melody asked first where the neighbours
are, then where the new file stands, which the first pass already knows. Both screens copied the shared state ten times a second whichever was shown.
The switched-off features of Safe Mode were asked for under a lock that is held while the card works. The stream buffer of the GPS woke its reader
at one byte.

**Code Solution**
* `platform/vp_datadir.c`, `vp_data_file_open()`: the folders are made when the card refuses the file, not before.
* `platform/vp_melody_store.c`, `FolderScan`: one pass gives the neighbours and their places.
* `app->settings_shown`: only the screen that is shown is refreshed; the radar refreshes itself when it comes back.
* `platform/vp_diag.c`: the questions read an atomic copy and never wait for the card.
* `GPS_RX_TRIGGER` 32: the thread wakes for 32 bytes or after 100 ms.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'CHECK(GPS_RX_TRIGGER == 32U && GPS_READ_TIMEOUT_MS == 100U);' && echo "PASS: 32 bytes or 100 ms"
grep -q "app->settings_shown" tetra_sniffer/ui/vp_view_settings.c && grep -q "typedef struct {" tetra_sniffer/platform/vp_melody_store.c && echo "PASS the screens know which one is shown" || echo "FAIL settings_shown"
```
Scenarios `card_lookups`, `melody_one_pass`, `only_the_shown_screen`, `gps`; they print the counts.

---

## Build, tests and tools

### Q1. "Missing application manifest", and a linker error in a .csv
**Problem**
`./fbt fap_tetra_sniffer` does not find the app, or stops in a file that is no source.

**Symptoms & Logs**
```text
Missing application manifest for 'tetra_sniffer'
ld: .../applications_user/tetra_sniffer/notes.csv:0: syntax error
```

**Root Cause**
fbt looks for `application.fam` directly inside every folder of `applications_user/`, under exactly that name; an editor that saves `application.fam.txt`
or a copy one level too deep hides it. And its default mask for sources is `*.c*`, in all sub-folders: a `.csv` or a `.cfg` goes to the linker.

**Code Solution**
Copy the folder `tetra_sniffer`, not its contents and not the repository. The manifest says `sources=["*.c", "!assets"]`, so the example melody in
`assets/` stays out of the linker. Warnings such as "Invalid appid" name the manifest of another app and can be ignored.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import ast, re
src = open('tetra_sniffer/application.fam', encoding='utf-8').read(); ast.parse(src)
print('PASS' if 'appid="tetra_sniffer"' in src and 'sources=["*.c", "!assets"]' in src and 'targets=["f7"]' in src else 'FAIL', 'the manifest')
ver = re.search(r'fap_version="([\d.]+)"', src).group(1)
print('PASS' if '#define APP_VERSION "%s"' % ver in open('tetra_sniffer/core/vp_config.h', encoding='utf-8').read() else 'FAIL', 'one version, ' + ver)
EOF
```

---

### Q22. A function that is in the header but not for apps
**Problem**
A call compiles and then the app does not load.

**Symptoms & Logs**
An unresolved symbol at link time, or "outdated app" on the Flipper.

**Root Cause**
Apps may use only what `targets/f7/api_symbols.csv` marks with `+`. A `-` is in the firmware, but not for you: `fminf()`, `furi_hal_subghz_init()`.

**Code Solution**
`tests/check_api_symbols.py` looks every call up before the build does. What is missing gets a small helper of its own (`vp_clamp_i32()`).

**Verification & Debugging Loop**
```bash
MOM="${MOM:-/root/Momentum-Firmware}"; [ -f "$MOM/targets/f7/api_symbols.csv" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
MOMENTUM_DIR="$MOM" python3 -I tests/check_api_symbols.py | tail -n 1
```

---

### Q27. What each check proves, and what none of them can
**Problem**
"All tests pass" says nothing about what was tested.

**Symptoms & Logs**
A checker whose search pattern no longer matches anything is as green as one that found everything in order.

**Root Cause**
A check is code and has bugs. The only proof that it works is to see it fail.

**Code Solution**
| Tool in `tests/` | Looks at | Cannot see |
|---|---|---|
| `run_logic_tests.py` | `core/` as it is, under ASan and UBSan | anything that needs the firmware or time |
| `check_architecture.py` | layers, exports, file sizes | behaviour |
| `check_source_contracts.py` | rules of the text: what is locked, what is never called, what comes before what | behaviour |
| `check_api_symbols.py`, `check_cc1101_constants.py`, `check_firmware_facts.py` | the app against the sources of the firmware | whether a real chip agrees |
| `check_stack_frames.py` | the deepest chain of the app's own calls, per thread, on the ARM objects | the firmware's part of the stack |
| `run_static_analysis.py` | GCC's and clang's analysers | |
| `run_simulation.py` | the whole app, unchanged, on a simulated Flipper, with ASan or TSan | the air, the piezo, a real card, the battery |
| `run_mutation_controls.py` | 359 deliberate defects, one at a time: the tool that guards against each must fail | defects nobody thought of |
| `check_docs.py`, `fill_doc_tokens.py` | the numbers in the documents against the logs of this source tree | whether the prose is true |
| `run_kb_checks.py` | the last part of every entry here | the blocks marked `[manual]` |

`run_release_checks.py` runs them one after the other. Every log starts with the digest of the sources it belongs to, and a number in a document may come
only from a log with the digest of the sources in front of it. The simulation runs in real time: on a busy computer a timed check may fail without
a fault in the app, so repeat it once before you look for one.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/check_architecture.py | tail -n 1
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=siren-threshold-exclusive python3 -I tests/run_mutation_controls.py fast | tail -n 1
```
When a defect escapes, repair the tool and keep the row.

A control also goes blind without a sound, when the code around it changes. After the new scan of 2.5.0 four scenarios no longer reached the situation
their defect needs: a muted carrier that drops out for a second, clicks that go on after a handset has stopped, two tunes without a lock in a row, the
fastest alert instead of the slowest. Only the complete run of the controls showed it, so run it after every change of the design, not just the new rows.

---

### Q32. The modules, and the rule that keeps them apart
**Problem**
The first versions were one file of 2,305 lines. A change to an alert meant reading the screens, the card and two threads.

**Symptoms & Logs**
The tests had to cut the logic out of the file between two markers, and so tested a copy.

**Root Cause**
One file has no border that a compiler can guard.

**Code Solution**
Five layers. A file includes its own layer and the ones below. `core/` knows no firmware, so the host compiles and tests it as it is. No file is longer than
400 lines. fbt compiles every `*.c` below the app folder, so the folders cost nothing in the build.

| Layer | Files | Responsibility | Lines | Includes of the project |
|---|---|---|---:|---|
| 0 | `core/vp_config.h` | every constant that can be tuned, the version and its build stamp, asserts that keep the constants consistent | 444 | – |
| 0 | `core/vp_util.h` `core/vp_util.c` | clamp, comparison of ticks across the wrap of the clock, numbers to text | 51 | – |
| 0 | `core/vp_text.h` `core/vp_text.c` | UTF-8, Romanian letters to ASCII for the fonts, breaking a text into lines by its width | 218 | – |
| 0 | `core/vp_lang.h` `core/vp_lang.c` | every text of the screens in the two built-in languages, the names of the values | 471 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_datetime.h`, `core/vp_lang_pack.h`, `core/vp_siren.h` |
| 0 | `core/vp_lang_pack.h` `core/vp_lang_pack.c` | the other twelve languages: the format of a pack and its strict parser | 357 | `core/vp_lang.h` |
| 0 | `core/vp_about.h` `core/vp_about.c` | the About page: author, credit, biography, quotation | 270 | `core/vp_cc1101.h`, `core/vp_lang.h`, `core/vp_text.h` |
| 0 | `core/vp_channels.h` `core/vp_channels.c` | the TETRA and PMR446 grids, the uplink list, the modes | 196 | `core/vp_config.h` |
| 0 | `core/vp_look.h` `core/vp_look.c` | what one tuning covers, the order of the tour, the search for the channel of a transmission | 177 | `core/vp_channels.h`, `core/vp_config.h` |
| 0 | `core/vp_burst.h` `core/vp_burst.c` | is there a transmission in these levels: the judge of a frame | 173 | `core/vp_config.h`, `core/vp_util.h` |
| 0 | `core/vp_detect.h` `core/vp_detect.c` | thresholds, the state of one look, its resting level, the median of a calibration, when the siren is due | 318 | `core/vp_config.h`, `core/vp_util.h` |
| 0 | `core/vp_txtrack.h` `core/vp_txtrack.c` | which confirmations belong to one transmission, one per band | 232 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h` |
| 0 | `core/vp_watchdog.h` `core/vp_watchdog.c` | a carrier that never goes away is silenced | 171 | `core/vp_config.h` |
| 0 | `core/vp_telemetry.h` `core/vp_telemetry.c` | the counters of the radar and its last hit | 173 | `core/vp_channels.h`, `core/vp_util.h` |
| 0 | `core/vp_history.h` `core/vp_history.c` | the last sixteen transmissions | 96 | `core/vp_datetime.h`, `core/vp_telemetry.h`, `core/vp_util.h` |
| 0 | `core/vp_feedback.h` `core/vp_feedback.c` | the plan and the percent of a calibration, the rhythm of the sonar | 80 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h` |
| 0 | `core/vp_present.h` `core/vp_present.c` | frequency and level for the screen | 40 | `core/vp_util.h` |
| 0 | `core/vp_keys.h` `core/vp_keys.c` | what every key of the radar does, the pages of the list of the keys, the three quick OK | 238 | – |
| 0 | `core/vp_siren.h` `core/vp_siren.c` | the built-in sounds as functions of time: siren, walkie-talkie, settings, goodbye | 174 | `core/vp_config.h` |
| 0 | `core/vp_melody.h` `core/vp_melody.c` | the melody of a .csv: the format, its limits, the table of steps, the frame of a moment | 500 | `core/vp_config.h`, `core/vp_siren.h` |
| 0 | `core/vp_melody_fmf.h` `core/vp_melody_fmf.c` | the notes of a .fmf turned into the same table | 339 | `core/vp_melody.h` |
| 0 | `core/vp_cc1101.h` `core/vp_cc1101.c` | the CC1101 in numbers: headers, status, frequency word, level, preset, oscillator core | 247 | – |
| 0 | `core/vp_cfgtext.h` `core/vp_cfgtext.c` | the text of uplink.cfg | 118 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h` |
| 0 | `core/vp_prefs.h` `core/vp_prefs.c` | the text of settings.cfg, read with patience | 399 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_melody.h`, `core/vp_siren.h` |
| 0 | `core/vp_csvlog.h` `core/vp_csvlog.c` | the lines of a report, their header, the names of the files | 441 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_datetime.h`, `core/vp_lang.h` |
| 0 | `core/vp_reader.h` `core/vp_reader.c` | a report in words, for the screen | 221 | `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_lang.h`, `core/vp_util.h` |
| 0 | `core/vp_sheet.h` `core/vp_sheet.c` | a whole report as a page of text, the newest first | 101 | `core/vp_config.h`, `core/vp_lang.h`, `core/vp_reader.h` |
| 0 | `core/vp_pack.h` `core/vp_pack.c` | a report file packed into a link, so that a phone gets it back byte for byte | 175 | `core/vp_csvlog.h` |
| 0 | `core/vp_tag.h` `core/vp_tag.c` | the NFC tag that carries it: its files, its answers | 147 | – |
| 0 | `core/vp_datetime.h` `core/vp_datetime.c` | date and time, and whether the clock was ever set | 105 | `core/vp_config.h` |
| 0 | `core/vp_nmea.h` `core/vp_nmea.c` | the sentences of a GPS | 256 | – |
| 0 | `core/vp_safemode.h` `core/vp_safemode.c` | the crash record: its line, what it switches off | 250 | `core/vp_util.h` |
| 0 | `core/vp_trace.h` `core/vp_trace.c` | one line of the run trace | 73 | – |
| 0 | `core/vp_settings_rows.h` `core/vp_settings_rows.c` | the 28 rows of the settings, their labels and values | 550 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_melody.h`, `core/vp_nmea.h`, `core/vp_prefs.h`, `core/vp_settings_text.h`, `core/vp_util.h` |
| 0 | `core/vp_settings_nav.h` `core/vp_settings_nav.c` | the selection and the window of the settings list, in pixels | 245 | `core/vp_settings_rows.h` |
| 0 | `core/vp_settings_text.h` `core/vp_settings_text.c` | the numbers of the settings screen | 41 | `core/vp_util.h` |
| 1 | `platform/vp_state.h` `platform/vp_state.c` | `VineApp`, the memory the threads share, and the copy the screens draw from | 501 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_history.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_look.h`, `core/vp_nmea.h`, `core/vp_prefs.h`, `core/vp_settings_rows.h`, `core/vp_siren.h`, `core/vp_telemetry.h`, `core/vp_txtrack.h`, `core/vp_watchdog.h`, `platform/vp_csvlog_file.h`, `platform/vp_power.h`, `platform/vp_sound.h` |
| 1 | `platform/vp_input.h` `platform/vp_input.c` | the key events of the firmware as the ones of `core/` | 60 | `core/vp_keys.h` |
| 1 | `platform/vp_alert.h` `platform/vp_alert.c` | light, vibration, sonar, the call for a sound, Stealth | 211 | `core/vp_detect.h`, `platform/vp_state.h` |
| 1 | `platform/vp_sound.h` `platform/vp_sound.c` | every sound, played by a timer of the firmware: who goes first, who gives way | 489 | `core/vp_config.h`, `core/vp_melody.h`, `core/vp_siren.h`, `platform/vp_diag.h`, `platform/vp_state.h` |
| 1 | `platform/vp_melody_store.h` `platform/vp_melody_store.c` | the melodies on the card: browsing folders, trying, keeping | 447 | `core/vp_config.h`, `core/vp_melody.h`, `core/vp_melody_fmf.h`, `platform/vp_datadir.h`, `platform/vp_sound.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| 1 | `platform/vp_radio.h` `platform/vp_radio.c` | listening: the levels of one or two frequencies in turns, a window of a calibration | 110 | `core/vp_burst.h`, `core/vp_config.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h` |
| 1 | `platform/vp_radio_hal.h` `platform/vp_radio_hal.c` | the Flipper's own CC1101 or a module on the header behind one interface: probe, tune, lock, failover | 461 | `core/vp_cc1101.h`, `core/vp_config.h`, `platform/vp_cc1101_spi.h`, `platform/vp_diag.h`, `platform/vp_power.h`, `platform/vp_state.h` |
| 1 | `platform/vp_cc1101_spi.h` `platform/vp_cc1101_spi.c` | one complete access to a CC1101 over SPI per function | 187 | `core/vp_cc1101.h` |
| 1 | `platform/vp_power.h` `platform/vp_power.c` | the 5 V of the header, shared by the module and the GPS | 78 | `core/vp_cc1101.h` |
| 1 | `platform/vp_storage.h` `platform/vp_storage.c` | uplink.cfg and settings.cfg: saved through a temporary file, recovered after a power cut | 261 | `core/vp_cfgtext.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_prefs.h`, `platform/vp_datadir.h`, `platform/vp_state.h` |
| 1 | `platform/vp_datadir.h` `platform/vp_datadir.c` | the folders of the app, made when a write needs them; the assets copied to the card | 89 | `core/vp_config.h` |
| 1 | `platform/vp_csvlog_file.h` `platform/vp_csvlog_file.c` | the file of a report: buffer, writes, names; Clear Reports | 343 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_datetime.h`, `core/vp_lang.h`, `core/vp_util.h`, `platform/vp_datadir.h`, `platform/vp_diag.h`, `platform/vp_sysinfo.h` |
| 1 | `platform/vp_reports.h` `platform/vp_reports.c` | the reports on the card: the next older or newer one, reading it | 156 | `core/vp_config.h`, `core/vp_pack.h`, `core/vp_reader.h`, `core/vp_sheet.h`, `platform/vp_csvlog_file.h`, `platform/vp_datadir.h`, `platform/vp_sysinfo.h` |
| 1 | `platform/vp_nfc.h` `platform/vp_nfc.c` | the open report as an NFC tag, on the chip of the Flipper | 142 | `core/vp_config.h`, `core/vp_sheet.h`, `core/vp_tag.h`, `platform/vp_reports.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| 1 | `platform/vp_lang_store.h` `platform/vp_lang_store.c` | a language pack read from the card | 80 | `core/vp_config.h`, `core/vp_lang_pack.h`, `platform/vp_sysinfo.h` |
| 1 | `platform/vp_diag.h` `platform/vp_diag.c` | the crash record and the run trace on the card | 366 | `core/vp_config.h`, `core/vp_safemode.h`, `core/vp_trace.h`, `platform/vp_datadir.h` |
| 1 | `platform/vp_sysinfo.h` `platform/vp_sysinfo.c` | free memory, firmware, size of the app | 85 | `core/vp_about.h`, `core/vp_config.h` |
| 2 | `workers/vp_radio_worker.h` `workers/vp_radio_worker.c` | the radio thread: where to listen next, what was heard, the wishes of the screens | 379 | `core/vp_burst.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_look.h`, `core/vp_telemetry.h`, `core/vp_util.h`, `core/vp_watchdog.h`, `platform/vp_diag.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `workers/vp_calibration.h`, `workers/vp_radio_files.h`, `workers/vp_radio_log.h`, `workers/vp_radio_tx.h` |
| 2 | `workers/vp_radio_tx.h` `workers/vp_radio_tx.c` | a transmission: its alert, its channel, its end | 242 | `core/vp_burst.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_look.h`, `core/vp_telemetry.h`, `core/vp_txtrack.h`, `core/vp_util.h`, `core/vp_watchdog.h`, `platform/vp_alert.h`, `platform/vp_radio.h`, `platform/vp_state.h`, `workers/vp_radio_log.h` |
| 2 | `workers/vp_radio_log.h` `workers/vp_radio_log.c` | what the radio thread writes into the report | 266 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_lang.h`, `core/vp_nmea.h`, `core/vp_txtrack.h`, `core/vp_watchdog.h`, `platform/vp_csvlog_file.h`, `platform/vp_diag.h` |
| 2 | `workers/vp_radio_files.h` `workers/vp_radio_files.c` | clearing the uplink list | 49 | `core/vp_config.h`, `platform/vp_state.h`, `platform/vp_storage.h` |
| 2 | `workers/vp_calibration.h` `workers/vp_calibration.c` | the quick and the full calibration, the discovery of stations | 246 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_feedback.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `workers/vp_radio_log.h` |
| 2 | `workers/vp_gps.h` `workers/vp_gps.c` | the GPS thread | 188 | `core/vp_config.h`, `core/vp_nmea.h`, `platform/vp_diag.h`, `platform/vp_power.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| 3 | `ui/vp_view_radar.h` `ui/vp_view_radar.c` | the radar: its keys, its refresh | 193 | `core/vp_config.h`, `core/vp_detect.h`, `core/vp_history.h`, `core/vp_keys.h`, `core/vp_telemetry.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_input.h`, `platform/vp_state.h`, `ui/vp_radar_draw.h`, `ui/vp_view_settings.h` |
| 3 | `ui/vp_view_settings.h` `ui/vp_view_settings.c` | the settings: keys, choices | 386 | `core/vp_config.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_settings_nav.h`, `core/vp_settings_rows.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_diag.h`, `platform/vp_input.h`, `platform/vp_lang_store.h`, `platform/vp_melody_store.h`, `platform/vp_state.h`, `ui/vp_settings_draw.h`, `ui/vp_settings_page.h` |
| 3 | `ui/vp_settings_page.h` `ui/vp_settings_page.c` | the texts that open under a row of the settings: a report, the About page | 231 | `core/vp_config.h`, `core/vp_lang.h`, `core/vp_reader.h`, `core/vp_settings_nav.h`, `platform/vp_alert.h`, `platform/vp_nfc.h`, `platform/vp_reports.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h`, `ui/vp_settings_draw.h` |
| 3 | `ui/vp_radar_draw.h` `ui/vp_radar_draw.c` | the picture of the radar, of a calibration, of a detection, of the list of the keys | 326 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_detect.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_present.h`, `core/vp_telemetry.h`, `core/vp_text.h`, `platform/vp_state.h`, `tetra_sniffer_icons.h`, `ui/vp_widgets.h` |
| 3 | `ui/vp_settings_draw.h` `ui/vp_settings_draw.c` | the picture of the settings | 432 | `core/vp_about.h`, `core/vp_lang.h`, `core/vp_settings_nav.h`, `core/vp_settings_rows.h`, `core/vp_text.h`, `core/vp_util.h`, `platform/vp_reports.h`, `tetra_sniffer_icons.h`, `ui/vp_widgets.h` |
| 3 | `ui/vp_widgets.h` `ui/vp_widgets.c` | switch, value, button, badge in one bit per pixel | 299 | `tetra_sniffer_icons.h` |
| 4 | `app/vp_app.h` `app/vp_app.c` | start, tick, shutdown, starting again after a reset | 290 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h`, `platform/vp_csvlog_file.h`, `platform/vp_diag.h`, `platform/vp_lang_store.h`, `platform/vp_melody_store.h`, `platform/vp_power.h`, `platform/vp_sound.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `ui/vp_view_radar.h`, `ui/vp_view_settings.h`, `workers/vp_gps.h`, `workers/vp_radio_log.h`, `workers/vp_radio_worker.h` |
| 4 | `tetra_sniffer.c` | the entry point | 149 | `app/vp_app.h`, `core/vp_prefs.h`, `platform/vp_datadir.h`, `platform/vp_diag.h`, `platform/vp_state.h`, `platform/vp_storage.h` |

**Verification & Debugging Loop**
```bash
python3 -I tests/check_architecture.py | tail -n 1
```

---

### Q50. Testing a chip that is not there
**Problem**
No external board, no GPS and no second transmitter were at hand, and the code for them had to be right all the same.

**Symptoms & Logs**
A first scenario killed the module and passed, although the check it was meant for had been taken out: the next tune failed first, and the line was never
reached.

**Root Cause**
A friendly fake accepts what the real thing would refuse, and a test that never gets to the line proves nothing about it.

**Code Solution**
* The model of the CC1101 (`tests/sim/sim_ext_radio.inc`) has the chip's rules: a register written outside IDLE, a byte sent before the chip is ready, a
  status read without the burst bit or any command that transmits ends the run. It can be missing, wrong, stuck, loose or dead at a chosen moment.
* `SIM_EXT=pa4` or `pc3` puts every scenario on the external module.
* The model of the synthesizer has TI's rule for the two cores written down a second time, not taken from the app, and can refuse to lock.
* `VP_ENABLE_EXTERNAL_CC1101_PROBE` 0 in `core/vp_config.h` builds an app that never touches the header; the scenario `probes_off` proves it.
* Every rule has a deliberate defect that must be caught (Q27).

**Verification & Debugging Loop**
```bash
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=cc1101-burst-bit-lost,cc1101-rssi-offset python3 -I tests/run_mutation_controls.py fast | tail -n 1
```

---

### Q56. Measuring the stack from where the app starts
**Problem**
Every small function was within its limit, and the chain that runs first had never been measured.

**Symptoms & Logs**
```text
ok   tetra_sniffer_app  chain  556 B  (limit 2048, main thread: the whole app entry; margin 3540 B of 4096)
```

**Root Cause**
A check is only as good as the points it starts from. The deepest chain counts, not the largest frame.

**Code Solution**
`tests/check_stack_frames.py` compiles with `-fstack-usage` and follows the calls from every entry: the main thread, both workers, the drawing on the GUI
thread (2 KB in all), the callback of the timer (1 KB). The calls into the firmware are not in its numbers, so the limits are far below the size of the
stacks. The stack marks of a run trace (`S00` … `S12`, Q86) are the measurement on a Flipper.

**Verification & Debugging Loop**
```bash
MOM="${MOM:-/root/Momentum-Firmware}"; command -v arm-none-eabi-gcc >/dev/null && [ -d "$MOM/furi" ] || { echo "SKIP (needs a Momentum checkout and its ARM compiler)"; exit 0; }
MOMENTUM_DIR="$MOM" python3 -I tests/check_stack_frames.py | tail -n 1
```
When it fails, move the buffer to the heap. Never raise the limit.

---

### Q57. Reading the registers of a crash
**Problem**
The records of the app say where a run ended. Why it ended is in the registers of the processor, and only a debugger sees them.

**Symptoms & Logs**
A typical bus fault: `CFSR = 0x00008200`, `HFSR = 0x40000000`, and an address in `BFAR`.

**Root Cause**
The processor stops, the firmware restarts, the registers are gone.

**Code Solution**
1. Debugger on the header: SWDIO pin 12, SWCLK pin 10, GND. Settings > System > Debug On.
2. Build with `./fbt fap_tetra_sniffer` and keep `tetra_sniffer_d.elf` of that build.
3. `log` in the serial console, start the app, keep everything until the reset.
4. At the exception read PC, LR, CFSR (0xE000ED28), HFSR (0xE000ED2C), BFAR (0xE000ED38).
5. `python3 tests/decode_fault.py --cfsr … --hfsr … --bfar … --pc … --lr … --elf …`

An app is loaded somewhere in RAM: subtract the address the loader chose before you look an address up in the ELF. `BFAR` near zero is a null pointer,
0x2000… is RAM, 0x4000… is a peripheral.

**Verification & Debugging Loop**
```bash
python3 -I tests/decode_fault.py --self-test | tail -n 1
```

---

### Q74. The number after the version
**Problem**
Two builds of the same version look the same, and the one with the fix is not the one on the card.

**Symptoms & Logs**
The About page and the log show `2.6.1.202612250430`: version, date and minute of the build.

**Root Cause**
Only the build knows when it runs. A stamp typed into a header is old at the next build, and `__TIME__` makes two builds of the same source differ.

**Code Solution**
fbt runs the manifest as Python, so the manifest makes the stamp and hands it over as a define. `VP_BUILD_STAMP` in the environment wins: with the same
stamp the same source gives the same file, byte for byte.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import os, re
os.environ['VP_BUILD_STAMP'] = '202612250430'
got = {}
class T: EXTERNAL = 'x'
exec(compile(open('tetra_sniffer/application.fam', encoding='utf-8').read(), 'application.fam', 'exec'), {'App': lambda **k: got.update(k), 'FlipperAppType': T, '__name__': 'fam'})
print('PASS' if ('VP_BUILD_STAMP', '202612250430') in [tuple(d) for d in got['cdefines']] else 'FAIL', 'the stamp of the environment reaches the compiler')
EOF
```

---

### Q82. Finding bytes when the program is too large
**Problem**
`tests/verify_fap.py` refuses a program over its limit: 74,000 B up to 2.5, 78,000 B in 2.6, 82,000 B since 2.6.1.

**Symptoms & Logs**
`FAIL: the image the loader copies into RAM is 74355 B, at most 74000 B`

**Root Cause**
Texts and tables count as much as code, and the large ones are rarely where one would look.

**Code Solution**
Ask the build, not the memory of the author:
```text
arm-none-eabi-nm --print-size --size-sort --radix=d tetra_sniffer_d.elf | tail -n 30
```
Then: texts to assets (Q99), pointers to offsets (Q77), sentences to codes (Q86), 64-bit divisions out (the library function alone is several hundred
bytes). And code that says the same thing many times to a table: the settings were read by one chain of comparisons, written by another and checked by a
third; one row per setting (`pref_rows[]` in `core/vp_prefs.c`) gave 892 bytes back in 2.5.0, room for the list of the keys and the detections.

**Verification & Debugging Loop**
```bash
f=dist/tetra_sniffer.fap; [ -f "$f" ] || { echo "SKIP (no .fap in dist/)"; exit 0; }
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/verify_fap.py "$f" | grep -v "^PASS" | head -n 3; MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/verify_fap.py "$f" | tail -n 1
```
