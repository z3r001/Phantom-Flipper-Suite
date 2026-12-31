/**
 * vp_config.h - every tunable constant of TETRA Sniffer in one place
 *
 * Layer: 0 (core, pure)
 * Preprocessor constants and compile-time checks only: no function, no Furi include, so the
 * host unit tests can include this file with nothing but the C library.
 */
#pragma once

// One copy of the log tag for the whole image, defined in core/vp_util.c: a literal here would be stored once per source file.
extern const char VP_TAG[];
#define TAG VP_TAG

#define APP_VERSION "2.6.1" // the release (SemVer): CHANGELOG.yaml and application.fam (fap_version) carry the same number
// The name of the app: TETRA Sniffer everywhere (the launcher shows it too, application.fam), "Vine Poliția PRO" on the
// Romanian screens (core/vp_lang.c).
#define APP_NAME          "TETRA Sniffer"
#define APP_NAME_ASCII    "TETRA Sniffer" // the name in the trace and the serial log (ASCII)
#define APP_NAME_RO       "Vine Poli\u021Bia PRO" // the Romanian name (UTF-8: t-comma), for the session log
// The build stamp: YYYYMMDDHHMM of the build, set by application.fam (the local time of the machine that builds, or
// VP_BUILD_STAMP from the environment). The screens, the logs and the trace show the release with its stamp ("2.6.1.202612250430"),
// so two builds of one release are told apart. A build that gets no stamp (the host tests) shows twelve zeros: never a date that could
// pass for a real build.
#ifndef VP_BUILD_STAMP
#define VP_BUILD_STAMP 000000000000
#endif
#define VP_STRINGIFY_(x)  #x
#define VP_STRINGIFY(x)   VP_STRINGIFY_(x)
#define APP_BUILD_STAMP   VP_STRINGIFY(VP_BUILD_STAMP)
#define APP_VERSION_FULL  APP_VERSION "." APP_BUILD_STAMP
_Static_assert(sizeof(APP_BUILD_STAMP) == 13U, "the build stamp is YYYYMMDDHHMM: twelve digits");

// ---- TETRA 380-400 MHz band, ETSI variant A: center = 390 MHz + 12.5 kHz + n*25 kHz ----
// RF caveat: the CC1101 is specified for 300-348 / 387-464 / 779-928 MHz. The downlink
// (390-395) and PMR446 (446) lie inside that range; the uplink (380-385 MHz) lies below
// 387 MHz. Momentum's HAL accepts it (extended range 378-481 MHz, "the PLL may not lock"),
// so MONITOR_UL / HYBRID reception there is not guaranteed by the data sheet. The author confirmed
// reception at 381 MHz on his Flipper (Momentum, internal CC1101); other units and modules are not measured.
#define DOWNLINK_START  390012500UL
#define DOWNLINK_END    394987500UL
#define DOWNLINK_STEP   25000UL
#define UPLINK_OFFSET   10000000UL
#define UPLINK_MIN      (DOWNLINK_START - UPLINK_OFFSET)
#define UPLINK_MAX      (DOWNLINK_END - UPLINK_OFFSET)
#define CHANNEL_COUNT   (((DOWNLINK_END - DOWNLINK_START) / DOWNLINK_STEP) + 1UL)
#define MAX_FREQUENCIES 200

// ---- PMR446 analog channels 1..16: 446.00625 MHz + n * 12.5 kHz ----
#define PMR_START         446006250UL
#define PMR_STEP          12500UL
#define PMR_CHANNEL_COUNT 16UL

_Static_assert(
    ((DOWNLINK_END - DOWNLINK_START) % DOWNLINK_STEP) == 0UL,
    "Downlink range must be a whole number of channel steps");
_Static_assert(CHANNEL_COUNT <= MAX_FREQUENCIES, "List must be able to hold every channel");
_Static_assert(
    (PMR_START + ((PMR_CHANNEL_COUNT - 1UL) * PMR_STEP)) == 446193750UL,
    "PMR446 channel 16 must be 446.19375 MHz");

// ---- Detection ----
// AUTO threshold  = noise floor of the band + (MARGIN_MAX_DB - sensitivity) dB
// MANUAL threshold = absolute value in MANUAL_THRESHOLD_MIN..MAX dBm
// Hysteresis: a channel is "released" only below (threshold - HYSTERESIS_DB).
#define RSSI_MIN_DBM             (-127)
#define RSSI_MAX_DBM             0
#define SENSITIVITY_MIN          0
#define SENSITIVITY_MAX          17
#define SENSITIVITY_DEFAULT      14 // 20 - 14 = 6 dB above the noise floor
#define MARGIN_MAX_DB            20
#define HYSTERESIS_DB            3
#define MANUAL_THRESHOLD_MIN     (-90)
#define MANUAL_THRESHOLD_MAX     (-60)
#define MANUAL_THRESHOLD_DEFAULT (-80)
#define NOISE_FLOOR_DEFAULT      (-100)
#define NOISE_FLOOR_MIN          (-125)
#define NOISE_FLOOR_MAX          (-55)
#define DETECT_CONFIRM           3U // verdicts in a row that make an alert: a first sight and two frames, or three frames after a faint one
#define VISIT_ROUNDS             (DETECT_CONFIRM + 3U) // the longest stay on one look that cannot make up its mind
#define DISCOVER_CONFIRM         2U // consecutive windows before a downlink is registered
#define MIN_HITS                 2U // samples above threshold needed inside one window

// ---- How long the radio listens ----
// A TETRA handset sends in one slot of four, 12.83 ms of every 56.67 ms. A downlink carrier and an analog PMR carrier are continuous, so
// a short window is enough for them; the one of PMR also makes a DMR Tier I carrier (27.5 ms of every 60) confirmable, because the
// DETECT_CONFIRM windows in a row fit into one burst (KB Q40).
#define SCAN_WINDOW_MS    16U
#define PMR_WINDOW_MS     6U
#define MONITOR_WINDOW_MS 52U // an uplink in a calibration: longer than the silence between two bursts, so the peak of a window means the same everywhere
#define SAMPLE_DELAY_MS   1U
#define IDLE_POLL_MS      100U
// The level is valid 1.31 ms after the radio starts to receive, and 0.27 later for every step the gain has to take with a strong signal
// (TI DN505, 58 kHz filter); until then it belongs to the frequency before. A tune takes about a millisecond, so the third tick after it
// began finds a settled level. One that began late in its tick, because another thread had the processor, does not have that long: no
// level is taken before the time below has passed. The calibration compares neighbours with each other and allows for a second step.
#define RSSI_SETTLE_TICKS 3U
#define RSSI_VALID_US     1600U
#define RSSI_EXACT_US     1850U
_Static_assert(RSSI_EXACT_US < (RSSI_SETTLE_TICKS - 1U) * 1000U, "A tune of a millisecond must find a settled level at the third tick, not at the fourth");
_Static_assert(
    PMR_WINDOW_MS >= (2U * MIN_HITS * SAMPLE_DELAY_MS),
    "PMR window must hold at least 2 x MIN_HITS samples");
_Static_assert(
    PMR_WINDOW_MS <= SCAN_WINDOW_MS,
    "PMR carriers are continuous: the PMR window must not be longer than the scan window");

// ---- the frame of TETRA (core/vp_burst.h) ----
#define TETRA_FRAME_MS 57U // 4 slots x 14.167 ms = 56.67 ms, rounded up
#define TETRA_BURST_US 12833U // what a handset sends of its slot: 231 symbols
#define FRAME_SAMPLES  TETRA_FRAME_MS
// First sight: two frequencies take turns for a frame. A turn is the settling and TURN_SAMPLES levels, and it comes back after two of
// them: the longest time without a level, from the last one of a turn to the first one of the next, and from the last one of the frame to
// the first one of the frame that would follow, must be shorter than a burst. So no burst passes unheard, on either of the two, and a
// frame serves twice as many channels as it would one after the other.
#define TURNS        4U
#define TURN_SAMPLES 5U
#define TURN_TICKS   (RSSI_SETTLE_TICKS + TURN_SAMPLES - 1U) // the next tune begins with the tick of the last level
#define TURN_GAP_MS  ((2U * TURN_TICKS) - (TURN_SAMPLES - 1U)) // between two turns of the same frequency
#define TURNS_GAP_US ((170000U / 3U) - (1000U * ((2U * (TURNS - 1U) * TURN_TICKS) + (TURN_SAMPLES - 1U)))) // across the end of the frame, 56.67 ms
_Static_assert((TURN_GAP_MS + (MIN_HITS - 1U)) * 1000U < TETRA_BURST_US, "A burst always covers MIN_HITS levels: the gap between two turns must be shorter");
_Static_assert(TURNS_GAP_US + ((MIN_HITS - 1U) * 1000U) < TETRA_BURST_US, "... and so must the one across the end of the frame");
_Static_assert((TURNS * 2U * TURN_TICKS) + 1U >= TETRA_FRAME_MS && (TURNS * 2U * TURN_TICKS) <= TETRA_FRAME_MS, "The turns fill one frame, no more and no less");
_Static_assert(TURNS * TURN_SAMPLES <= FRAME_SAMPLES, "One buffer serves the turns and the frame");
// Both numbers were tried against noise of the chip's own spread (1.6 dB from one level to the next): one quiet look in fifty is suspected.
#define SUSPECT_OVER 4 // steps (2 dB): what a level must stand out before it counts
#define SUSPECT_SUM  9 // steps (4.5 dB): what they must add up to
// The frame that decides: BURST_RUN levels in a row are the burst (it lasts 12.8, the level follows its start within 1.4), BURST_SLOPE at
// either end belong to neither side. BURST_SOLID of them must be over the threshold when it is the threshold that decides.
#define BURST_RUN   10U
#define BURST_SLOPE 2U
#define BURST_SOLID 7U
#define BURST_JITTER_MS 4U // how far the run may slide inside its burst from one frame to the next: 12.8 - 10, and a level to spare
_Static_assert((BURST_RUN * 1000U) < TETRA_BURST_US - 1400U + 1000U, "The run must fit into what is left of a burst once the level has followed it");
// A faint handset must stand out from its silence by the margin of the AUTO threshold (MARGIN_MAX_DB - sensitivity), at least by this:
// the mean of ten levels of plain noise stays within 1.5 dB of its surroundings.
#define FAINT_MARGIN_MIN_DB 3

// ---- What one tuning covers (core/vp_look.h) ----
#define PMR_LOOK_CHANNELS 4U // 4 x 12.5 kHz: the outer ones lie 18.75 kHz off the middle, the filter reaches 29
_Static_assert((PMR_CHANNEL_COUNT % PMR_LOOK_CHANNELS) == 0U, "The looks cover the 16 channels exactly");

// ---- Calibration: how many channels are sampled to estimate each band's noise floor ----
#define CAL_QUICK_DL_STRIDE 10U // start-up: every 10th downlink channel (20): only the "Noise DL" row reads this floor
#define CAL_QUICK_UL_STRIDE 10U // start-up: every 10th uplink grid channel (20)
#define CAL_FULL_DL_STRIDE  1U // on demand: all 200 downlink channels + discovery
#define CAL_FULL_UL_STRIDE  1U // on demand: all 200 uplink grid channels (noise floor only, not traffic detection)
_Static_assert(CAL_FULL_DL_STRIDE == 1U && CAL_FULL_UL_STRIDE == 1U, "A full calibration covers every channel of the downlink and uplink grids");
// The floor is the median of window peaks, and the peak of noise depends on how many samples lie behind it, not on which channel they come
// from. So the full run listens a quarter of a window on each uplink and takes four neighbours together as one window: every channel is
// measured, the floor means the same as in the scan, and the radar is blind for 7 seconds instead of 16.
#define CAL_FULL_UL_GROUP 4U
_Static_assert((MONITOR_WINDOW_MS % CAL_FULL_UL_GROUP) == 0U, "A group of short windows must hold as many samples as one window of the scan");
// Progress bar: one unit = one channel measurement. The discovery phase of a full run re-measures the carriers the
// downlink pass found, a number that is only known at that point, so it gets a fixed share of the bar that its
// own progress fills (see core/vp_feedback.c). A quick run has no discovery phase.
#define CAL_DISCOVERY_UNITS 20U
// Calibration sonar: one beep + one vibration pulse every vp_sonar_interval_ms(progress): SONAR_START_INTERVAL_MS
// at 0 %, shrinking linearly to SONAR_END_INTERVAL_MS at 100 %. Design values: nobody has listened to them on
// a real Flipper yet. The pulse is played by the notification service (queued, never blocking).
#define SONAR_START_INTERVAL_MS 900U
#define SONAR_END_INTERVAL_MS   160U
#define SONAR_PULSE_MS          50U
_Static_assert(SONAR_START_INTERVAL_MS > SONAR_END_INTERVAL_MS, "The sonar must speed up, not slow down");
_Static_assert(SONAR_PULSE_MS < SONAR_END_INTERVAL_MS, "A pulse must be over before the next one is due, at the fastest rate too");
_Static_assert(SONAR_START_INTERVAL_MS <= 60000U, "The interval arithmetic must stay far from 32-bit overflow");

// ---- Alerts / UI timing ----
#define ALERT_COOLDOWN_MS 1500U // LED / vibration alerts: at most one per 1.5 s

// ---- Police-siren alert (only for an extremely strong TETRA uplink) ----
// The siren is SIREN_YELPS rising whoops that last ALERT_SEQUENCE_MS in total (sound: platform/vp_sound.c, shape:
// core/vp_siren.c; lights and vibration: a notification sequence started at the same moment). It plays only when
// the peak of the confirming window is >= RSSI_EXTREME_THRESHOLD_DBM, i.e. the transmitter is
// practically next to the Flipper. After it, the siren stays silent for ALERT_PAUSE_MS, counted
// from the END of the sound. The alert does not wait for the sound, so the end is computed:
// call time + ALERT_SEQUENCE_MS + SIREN_END_SLACK_MS (thread start and fade-out latency;
// the value is a margin, not a measurement). LED and vibration alerts keep their own
// ALERT_COOLDOWN_MS above, so a normal detection is never delayed by the siren pause.
#define RSSI_EXTREME_THRESHOLD_DBM (-65)
#define ALERT_SEQUENCE_MS          1200U
#define ALERT_PAUSE_MS             30000U
#define SIREN_END_SLACK_MS         100U
#define SIREN_COOLDOWN_MS          (ALERT_SEQUENCE_MS + SIREN_END_SLACK_MS + ALERT_PAUSE_MS)
_Static_assert(RSSI_EXTREME_THRESHOLD_DBM > RSSI_MIN_DBM && RSSI_EXTREME_THRESHOLD_DBM <= RSSI_MAX_DBM, "The siren threshold must be a valid RSSI");
_Static_assert(SIREN_COOLDOWN_MS >= (ALERT_SEQUENCE_MS + ALERT_PAUSE_MS), "The pause must start after the sound has ended");
// ---- Siren sound (the buzzer part of the alert; core/vp_siren.c turns these into frequency + volume) ----
// Three rising "whoops" (SIREN_YELPS) of SIREN_YELP_MS each. A whoop is a smooth exponential glide of exactly
// one octave, SIREN_FREQ_LOW_HZ -> SIREN_FREQ_HIGH_HZ, in the band where the Flipper's piezo speaker radiates
// best (about 2-3 kHz).
// The glide takes SIREN_SWEEP_MS, the rest of the whoop is silence. The frequency is held for SIREN_STEP_MS
// (every change restarts the PWM timer, a restart per 20 ms is much less audible than one per 10 ms), the
// volume is updated every SIREN_FRAME_MS: SIREN_ATTACK_MS fade-in and SIREN_RELEASE_MS fade-out take the
// clicks out. The volume steps are the user's choice (settings row "Siren volume"); the HAL applies
// volume^3 to the PWM pulse width, so the steps are spread to be clearly different.
// The numbers were chosen on paper and checked in the simulator, not on the piezo itself.
#define SIREN_YELPS                3U
#define SIREN_YELP_MS              400U
#define SIREN_SWEEP_MS             300U
#define SIREN_FREQ_LOW_HZ          1600U
#define SIREN_FREQ_HIGH_HZ         3200U
#define SIREN_STEP_MS              20U
#define SIREN_FRAME_MS             10U
#define SIREN_ATTACK_MS            30U
#define SIREN_RELEASE_MS           50U
#define SIREN_PREVIEW_MS           SIREN_SWEEP_MS // the settings row plays one whoop
#define SIREN_VOLUME_LOW_PERMILLE  450U
#define SIREN_VOLUME_MID_PERMILLE  700U
#define SIREN_VOLUME_HIGH_PERMILLE 1000U
#define CONFIRM_BEEP_HZ            1000.0f // the confirmation beep of the Language row (Romanian only)
#define CONFIRM_BEEP_MS            60U
#define CONFIRM_BEEP_VOLUME        0.5f
// The error beep of the Custom File row (a file that is not a valid melody): two low beeps, far from the 1 kHz confirmation and from
// the 1.6-3.2 kHz siren, so the ear tells them apart without looking.
#define ERROR_BEEP_HZ              400U
#define ERROR_BEEP_ON_MS           90U
#define ERROR_BEEP_GAP_MS          70U
#define ERROR_BEEP_MS              (ERROR_BEEP_ON_MS + ERROR_BEEP_GAP_MS + ERROR_BEEP_ON_MS)
#define ERROR_BEEP_PERMILLE        500U
// The roger beep of a strong PMR446 transmission (the walkie-talkie "end of message" chirp): 1000 Hz, a gap, 1500 Hz, in the volume
// of the Siren Volume row. Built into the image: nothing is read from the card, the custom melody does not replace it.
#define ROGER_LOW_HZ               1000U
#define ROGER_LOW_MS               55U
#define ROGER_GAP_MS               25U
#define ROGER_HIGH_HZ              1500U
#define ROGER_HIGH_MS              85U
#define ROGER_MS                   (ROGER_LOW_MS + ROGER_GAP_MS + ROGER_HIGH_MS)
#define EXIT_BEEP_HZ               1800U // the double beep of leaving the app (Back long): on - gap - on, in the volume of the siren level
#define EXIT_BEEP_ON_MS            40U
#define EXIT_BEEP_GAP_MS           40U
#define EXIT_BEEP_MS               ((2U * EXIT_BEEP_ON_MS) + EXIT_BEEP_GAP_MS)
#define EXIT_BEEP_FRAME_MS         10U // the blocking loop of platform/vp_sound.c steps by this: the 40 / 40 / 40 ms edges fall on frames
_Static_assert((EXIT_BEEP_ON_MS % EXIT_BEEP_FRAME_MS) == 0U && (EXIT_BEEP_GAP_MS % EXIT_BEEP_FRAME_MS) == 0U, "exit beep edges on frames");
#define ROGER_FRAME_MS             5U // the timer frame of this sound: the 55 / 25 / 85 ms edges fall on frames
// The settings answer with one short beep when they open and a lower one when they close, so the ear knows the direction. The HAL cubes
// the volume, so 70 % of the siren's level sounds about a third as loud: a touch on the shoulder, not an alert.
#define SETTINGS_BEEP_OPEN_HZ      2000U
#define SETTINGS_BEEP_CLOSE_HZ     1500U
#define SETTINGS_BEEP_MS           40U
#define SETTINGS_BEEP_VOLUME_PCT   70U // of the Siren Volume row
_Static_assert(SETTINGS_BEEP_OPEN_HZ > SETTINGS_BEEP_CLOSE_HZ, "The settings open on the higher tone");
_Static_assert(SETTINGS_BEEP_VOLUME_PCT >= 1U && SETTINGS_BEEP_VOLUME_PCT <= 100U, "Never louder than the siren");
// Three short OK in a row (each within this time of the one before) switch Stealth. Between 350 and 400 ms by the specification.
#define OK_TRIPLE_WINDOW_MS        400U
_Static_assert((ROGER_LOW_MS % ROGER_FRAME_MS) == 0U && (ROGER_GAP_MS % ROGER_FRAME_MS) == 0U && (ROGER_HIGH_MS % ROGER_FRAME_MS) == 0U,
               "The roger beep edges must fall on timer frames");
_Static_assert(OK_TRIPLE_WINDOW_MS >= 350U && OK_TRIPLE_WINDOW_MS <= 400U, "The triple click window is 350..400 ms");
_Static_assert((SIREN_YELPS * SIREN_YELP_MS) == ALERT_SEQUENCE_MS, "The whoops must fill the alert sequence exactly");
_Static_assert(SIREN_SWEEP_MS < SIREN_YELP_MS, "Each whoop ends with a pause");
_Static_assert(SIREN_FREQ_HIGH_HZ == (2U * SIREN_FREQ_LOW_HZ), "The glide table is for exactly one octave");
_Static_assert((SIREN_STEP_MS % SIREN_FRAME_MS) == 0U && (SIREN_SWEEP_MS % SIREN_STEP_MS) == 0U, "Frame, step and sweep must divide evenly");
_Static_assert((SIREN_ATTACK_MS + SIREN_RELEASE_MS) <= SIREN_SWEEP_MS, "The fades must fit into one glide");
_Static_assert(SIREN_ATTACK_MS >= SIREN_FRAME_MS && SIREN_RELEASE_MS >= SIREN_FRAME_MS, "A fade needs at least one frame");
_Static_assert(SIREN_PREVIEW_MS <= SIREN_SWEEP_MS && SIREN_PREVIEW_MS < ALERT_SEQUENCE_MS, "The preview is one glide, shorter than the alert");
_Static_assert(SIREN_VOLUME_LOW_PERMILLE < SIREN_VOLUME_MID_PERMILLE && SIREN_VOLUME_MID_PERMILLE < SIREN_VOLUME_HIGH_PERMILLE && SIREN_VOLUME_HIGH_PERMILLE <= 1000U, "Volume steps rise and stay within 0..1");
#define REALERT_MS        5000U

// ---- one transmission = one alert (core/vp_txtrack.c) ----
// The detector judges every channel on its own, but one transmission is seen on several channels: the 58 kHz receive filter lets a
// carrier through on the channels next to it (+-1 TETRA channel, +-2 PMR channels), a handset a few metres away overloads the front end
// on many more, and a TETRA burst (one slot in four) or a DTX pause lets a channel drop under its threshold and confirm again in the
// next frame. Without a tracker one press of a PTT would be a burst of alerts. Every band of the radar (TETRA UL, PMR)
// follows ONE transmission at a time:
//   - its first confirmation (DETECT_CONFIRM windows on one look) is the alert: banner, LED / vibration, siren, one radar event. Then the
//     radio finds out which channel it is (below), and one "Alert" line is written;
//   - while it lasts, a confirmation on any other look of the band, a look that confirms again after a TDMA gap and a re-alert of
//     the detector are no new alert: a re-alert of the look that confirmed it is a "Still active" line, nothing else; a look
//     TX_RECENTER_DB louder than the centre moves the centre there (the LAST bar and the banner follow, nothing is counted);
//   - it is over when the look that confirmed it was measured quiet and nothing was heard in the band for TX_HANG_MS (a DTX pause, a TDMA
//     gap or the revisit of the scan is not an end). Its end waits TX_POST_GUARD_MS more, because people take a breath between two presses:
//     what comes meanwhile within TX_GUARD_HZ of its centre goes on with it, what comes further away is another handset and a new alert;
//   - one "Activity ended" line then, with its duration (up to the last thing that was heard) and its peak.
// Right in front of a handset that overloads the radio, the look that hears it first may be any of them; the scan is back at the loudest
// within a tour. So the "Alert" line, which names one channel and one level for good, is written TX_NAMED_MS after the alert.
#define TX_HANG_MS       1500U
#define TX_POST_GUARD_MS 1200U
#define TX_GUARD_HZ      50000UL
#define TX_RECENTER_DB   3 // a look of the scan this much louder than the centre moves it (the scan's looks are not taken side by side)
#define TX_NAMED_MS      1000U
_Static_assert(TX_HANG_MS > (3U * TETRA_FRAME_MS) && TX_HANG_MS >= 1000U, "A DTX pause (400 - 650 ms) and a few TDMA frames are no end");
_Static_assert(TX_NAMED_MS < TX_HANG_MS && TX_NAMED_MS < REALERT_MS, "The \"Alert\" line comes before every other line of its transmission");
// Which channel is it? Inside the filter all of them sound alike. So the radio listens on both sides of a channel, just far enough for its
// signal to sit on the edge of the filter: when it is the right one, both sides are equally loud (or equally silent); one channel off,
// one side hears the signal whole and the other nothing. The scale tips towards the transmitter, and the radio follows it.
#define TX_SIDE_UL_HZ    37500UL // a TETRA channel is 24.3 kHz wide: a third of it is left inside
#define TX_SIDE_PMR_HZ   31250UL // a PMR carrier is narrow: just outside
#define TX_BALANCE       10 // quarters of a dB: the two sides count as equally loud (noise alone tips them by less)
#define TX_GONE          16 // quarters of a dB: no louder than this over the silent side of the comparison before is silence too
#define TX_CENTER_STEPS  4U // the longest walk; a transmitter further away is found by the scan (TX_RECENTER_DB)
_Static_assert(TX_GUARD_HZ >= (2UL * PMR_STEP) && TX_GUARD_HZ >= DOWNLINK_STEP, "The guard covers what the receive filter lets through");

// ---- the resting level of every look ----
// The AUTO threshold of a band is one number (median floor of the band + margin). A source that is ALWAYS there on some
// channels (measured on the owner's Flipper: a hump about 400 kHz wide around 381.45 MHz, -88 dBm, steady within 2 dB, above the
// threshold in 20 windows of 21 on 17 adjacent channels) sits above it for ever and would alert as "TETRA uplink".
// A handset is a CHANGE; a spur is the normal state of its place. Every look (core/vp_look.h) therefore tracks its own resting level, and
// in AUTO its threshold is the higher of the band threshold and (resting level + BASELINE_MARGIN_DB). An owner who asks for a margin
// under that (Sensitivity 15 to 17) gets it here too, down to BASELINE_MARGIN_MIN_DB.
//   - the first window sets the level (what is there when monitoring starts is the background), unless it is more
//     than BASELINE_FIRST_SPAN_DB over the band threshold: a signal that strong at first sight is judged by the band threshold;
//   - a window inside the margin moves the level 1 dB towards it (the level follows the typical value, not the extremes);
//   - a window above the margin does not move it, unless the level stays put (within BASELINE_STEADY_BAND_DB) for
//     BASELINE_ADOPT_MS: a carrier that does not change for that long is adopted as background;
//   - the level never goes above BASELINE_MAX_DBM: a strong signal is never taken for background, however steady.
// MANUAL threshold: untouched (the owner's number is absolute).
#define BASELINE_MARGIN_DB      6
#define BASELINE_MARGIN_MIN_DB  4
#define BASELINE_STEADY_BAND_DB 3
#define BASELINE_ADOPT_MS       20000U
#define BASELINE_MAX_DBM        (-75)
#define BASELINE_FIRST_SPAN_DB   12
_Static_assert(BASELINE_MARGIN_MIN_DB > HYSTERESIS_DB && BASELINE_MARGIN_MIN_DB <= BASELINE_MARGIN_DB, "The margin over the resting level must be wider than the hysteresis");
_Static_assert(BASELINE_MAX_DBM < RSSI_EXTREME_THRESHOLD_DBM, "A signal that can sound the siren must never be adopted as background");

// ---- the continuous carrier watchdog (core/vp_watchdog.c) ----
// A carrier that is simply always there (a stuck relay, a local interferer, a beacon) is no event, yet it stays above the threshold and
// alerts again every REALERT_MS. The resting level above adopts a weak steady carrier after BASELINE_ADOPT_MS and never a strong one
// (BASELINE_MAX_DBM), and in MANUAL it adopts none: the watchdog is the filter that works in every case, and it works first.
//   - a frequency found above the threshold (and past the MIN_HITS filter) is followed in a fixed table of WATCHDOG_ENTRIES entries;
//   - a window that finds it absent for WATCHDOG_CONTINUITY_MS (after its last sighting) or longer ends the run;
//   - a run that lasts longer than WATCHDOG_MUTE_AFTER_MS mutes the frequency: no alert (sound, vibration, LED, banner), no radar
//     event, no line in the report; the live level on the radar still shows what the radio measures;
//   - a muted frequency that is not seen above the threshold for longer than WATCHDOG_RELEASE_MS is released: its next sighting is new.
// The first alert is heard and the "Still active" lines of the first WATCHDOG_MUTE_AFTER_MS are written (a long call of a real handset gets its alert).
#define WATCHDOG_ENTRIES       32U
#define WATCHDOG_CONTINUITY_MS 1500U
#define WATCHDOG_MUTE_AFTER_MS 12000U
#define WATCHDOG_RELEASE_MS    3000U
_Static_assert(WATCHDOG_CONTINUITY_MS < WATCHDOG_RELEASE_MS, "A run ends sooner than a muted carrier is released");
_Static_assert(WATCHDOG_RELEASE_MS < WATCHDOG_MUTE_AFTER_MS, "A carrier is muted after longer than it takes to release it");
_Static_assert(WATCHDOG_MUTE_AFTER_MS > REALERT_MS, "A carrier gets its alert and at least one \"Still active\" line before it is muted");
_Static_assert(TX_HANG_MS < WATCHDOG_MUTE_AFTER_MS, "A transmission ends long before its carrier could be muted");
_Static_assert(WATCHDOG_ENTRIES >= 16U && WATCHDOG_ENTRIES <= 64U, "The table of the watchdog is a small fixed one");
#define ALERT_BANNER_MS   1000U
#define UI_TICK_MS        100U
// The LAST bar of the radar (the last confirmed hit) is drawn inverted for this long after the hit, then framed: a hit the
// owner has not seen yet stands out, an old one stays readable. The bar itself stays until the next hit.
#define LAST_HIT_HOT_MS   10000U
_Static_assert(LAST_HIT_HOT_MS >= ALERT_BANNER_MS, "A fresh hit stays marked at least as long as its banner");


// A detection opened with LEFT / RIGHT stays on the screen this long after the last of the two; an alert closes it at once.
#define HIT_SHOWN_MS 8000U

// ---- Persistence ----
#define STORAGE_PARENT_PATH "/ext/apps_data"
#define STORAGE_PATH        STORAGE_PARENT_PATH "/tetra_sniffer"
#define STORAGE_OLD_PATH    STORAGE_PARENT_PATH "/law_enforcement_sniffer" // the folder up to 2.5, when the app had another name
#define CONFIG_FULL_PATH    STORAGE_PATH "/uplink.cfg"
#define CONFIG_TEMP_PATH    STORAGE_PATH "/uplink.cfg.tmp"
// The language and the other settings (core/vp_prefs.h): a file of their own, so clearing the uplink list keeps them.
#define PREFS_FULL_PATH STORAGE_PATH "/settings.cfg"
#define PREFS_TEMP_PATH STORAGE_PATH "/settings.cfg.tmp"
#define PREFS_BAD_PATH  STORAGE_PATH "/settings.cfg.bad" // a settings.cfg that was there but is not one is kept here (the defaults are then written)
#define PREFS_FILE_MAX  4096U // the largest settings.cfg that is read whole (the app writes about 1.6 KB with its comments); a larger one
                              // (a hand-edited file full of notes) is read up to its last whole line within this size, never ignored
#define CONFIG_BUFFER_SIZE  4096U // the largest uplink.cfg that is read (a hand-edited file may carry comments)
// What the app writes is at most the comment line, the magic line and MAX_FREQUENCIES lines of 9 digits: the save needs only this
// (tests/test_pure.c formats a full list into exactly this).
#define CONFIG_TEXT_MAX     (80U + (MAX_FREQUENCIES * 10U))
#define CONFIG_MAGIC_LINE   "VPL3"

// ---- Diagnostics ----
// A BusFault reboots the Flipper without a trace the app could read, so the app keeps a breadcrumb on the SD card (the risky
// operations that are running) and, after a crash, switches off the feature that was running (core/vp_safemode.h,
// platform/vp_diag.c). Deleting this file re-enables everything.
#define DIAG_PATH STORAGE_PATH "/lastrun.txt"
// The run trace: one flushed line per start-up stage, so that a crash leaves the LAST point the run reached on the card
// (core/vp_trace.h, platform/vp_diag.c). trace.txt exists only while a run is in progress: a clean end renames it to
// last_trace.txt, so a trace.txt found at the next start is the trace of a run that died, and it is kept as crash_trace.txt
// (an older crash trace is replaced). Delete the three files whenever you like; the app never reads them.
#define TRACE_PATH       STORAGE_PATH "/trace.txt"
#define LAST_TRACE_PATH  STORAGE_PATH "/last_trace.txt"
#define CRASH_TRACE_PATH STORAGE_PATH "/crash_trace.txt"
// Compile-time switches for a hardware bisection (build with -D...=0). They are plain values, not #if blocks: the code behind
// them stays compiled and type-checked in every build, the compiler drops it when the switch is 0.
#ifndef VP_ENABLE_EXTERNAL_CC1101_PROBE
#define VP_ENABLE_EXTERNAL_CC1101_PROBE 1 // 0 = never probe the external CC1101 on the GPIO header: the internal radio is used
#endif
_Static_assert(
    VP_ENABLE_EXTERNAL_CC1101_PROBE == 0 || VP_ENABLE_EXTERNAL_CC1101_PROBE == 1, "The probe switch is 0 or 1");

// ---- The external module ----
// 5 V on the GPIO header (pin 1) feeds many external modules through the regulator of their board: the firmware's own
// Sub-GHz app switches it on before it looks for an external CC1101. After switching it on the probe waits this long.
#define EXT_POWER_SETTLE_MS 50U
// A module that stops answering while the app runs counts as lost (the Flipper's own chip measures from then on) only when
// EXT_LOST_MIN_FAILURES accesses in a row failed AND none worked for EXT_LOST_MS: a loose contact that comes back keeps it.
#define EXT_LOST_MIN_FAILURES 5U
#define EXT_LOST_MS           5000U
// Calibrations of the external synthesizer per tune before the window is given up (FSCAL1 = 0x3F: no lock; core/vp_cc1101.h)
#define EXT_PLL_CAL_TRIES     3U
_Static_assert(EXT_LOST_MIN_FAILURES >= 1U && EXT_LOST_MS >= 1000U, "A lost module needs failed accesses and at least a second without one that worked");

// ---- Session log (CSV on the SD card) ----
// One file per session, named after the start of the session ("2026-11-24_14-01-03.csv"; "session_1A2B3C4D.csv" without a valid clock). See core/vp_csvlog.h.
#define REPORT_DIR             STORAGE_PATH "/reports"
#define CSVLOG_NAME_EXT        ".csv"
#define CSVLOG_BASE_MAX        24U // the name of a session without its extension ("2026-11-24_14-01-03", "session_1A2B3C4D"), NUL included
#define CSVLOG_NAME_MAX        32U // the name of its file: the base, "_99" when that name exists, ".csv", NUL
#define CSVLOG_NAME_ATTEMPTS   99U // names tried when the name of the session exists: a file is never overwritten
#define ASSET_COPY_CHUNK       128U // platform/vp_datadir.c copies an asset in steps of this many bytes (on the caller's stack)
#define ASSET_NOTE_MAX         2048U // the largest note of a report that is copied from assets/report/note.txt
#define CSVLOG_BUFFER          1024U // the lines waiting for the next write (on the heap only while the log is on)
// Furi's malloc() never returns NULL: a block the heap cannot give stops the Flipper (furi_check). Every block of a feature
// the owner switches on (the log's buffer, the About accordion, the GPS) is taken only when the
// largest free block of the heap holds it and HEAP_RESERVE_BYTES more, left for the firmware (the GUI, the storage service, the
// notifications); otherwise the feature says so and stays off. The blocks the app cannot run without are taken at the start.
#define HEAP_RESERVE_BYTES     4096U
// The NFC tag of an open report (platform/vp_nfc.c). A Flipper with this program in its memory has about 30 KB left then, so every
// part is counted.
#define NFC_TEXT_MAX           32000U // a read reaches 32,767 bytes
#define NFC_TEXT_MIN           1024U // under it there is no tag
#define NFC_HEAP_OVERHEAD      11264U // what the firmware takes for a tag: its thread (8 KB of stack), five frames, the lists
#define NFC_HEAP_SPARE         4096U // stays free beside HEAP_RESERVE_BYTES: the session log and the writes of the settings go on
#define NFC_REST_MS            700U // the radio measures nothing so long after a question of a phone: its field is next to the antenna
#define HEAP_NAME_ACCORDION    "a text of the settings" // the name of a refusal in the log (not a text of the screens)
#define HEAP_NAME_MELODY       "the custom melody" // the file buffer and the parsed melody (platform/vp_melody_store.c)
// ---- Custom melody (a .csv of tones or a .fmf of notes for the siren, core/vp_melody.h): the one folder the files are taken from ----
#define MELODY_DIR             STORAGE_PATH "/sounds"
#define MELODY_EXAMPLE_NAME    "custom_melody.csv" // written only when the folder holds no .csv or .fmf at all, never over an existing file
#define CSVLOG_FLUSH_MS        5000U // the longest a line waits in RAM: a crash or a pulled card loses at most this much of the log
// The RTC of a Flipper that was never set reads 2000-01-01: a year below this is "no valid clock", never a date to print.
#define REPORT_MIN_VALID_YEAR  2024U
_Static_assert(CSVLOG_BUFFER >= 3U * 320U, "The buffer must hold a few of the longest lines (CSVLOG_LINE_MAX)");
_Static_assert(
    CSVLOG_NAME_MAX >= (CSVLOG_BASE_MAX - 1U) + 3U + (sizeof(CSVLOG_NAME_EXT) - 1U) + 1U,
    "A file name holds the longest base, \"_99\" and the extension");

// ---- GPS: a GPS module (NMEA 0183) on the USART of the GPIO header: pin 13 = TX of the Flipper (to the module's RX),
// pin 14 = RX of the Flipper (from the module's TX), GND, and 3V3 (pin 9) or 5 V (pin 1, switched on while the GPS runs when it
// was off). Only while Settings -> GPS is On (gps=on in settings.cfg); the expansion service, which also listens on that USART,
// is disabled meanwhile. See workers/vp_gps.h and core/vp_nmea.h. ----
#define GPS_BAUD             9600U // the default of NEO-6M / NEO-M8N / ATGM336H modules
#define GPS_RX_BUFFER        512U // bytes between the interrupt and the GPS thread: more than half a second at 9600 bps
#define GPS_RX_TRIGGER       32U // the GPS thread wakes for this many bytes (or at its timeout), not for each one: 30 times a second instead of 960
#define GPS_HEAP_OVERHEAD    512U // the firmware's blocks around them (the thread, its name, the stream buffer's header)
#define GPS_THREAD_STACK     1024U
#define GPS_READ_TIMEOUT_MS  100U // the longest the GPS thread waits for bytes (and for its stop)
#define GPS_FIX_MAX_AGE_MS   5000U // a position older than this is no position (the log's columns stay empty)
#define GPS_DATA_MAX_AGE_MS  3000U // no sentence for this long: the Settings row says "--" (nothing heard on the wire)
// A start that hears no $GP / $GN sentence with a right checksum within this time (or finds the USART busy) gives everything
// back and switches the GPS off (settings.cfg too): no thread, no USART, no RAM for a module that is not there
#define GPS_NMEA_WAIT_MS     3000U
_Static_assert(GPS_RX_BUFFER >= 2U * 96U, "The buffer must hold two of the longest NMEA lines");
