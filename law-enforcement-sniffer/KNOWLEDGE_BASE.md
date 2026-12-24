# Law Enforcement Sniffer: knowledge base (v2.4.0)

Questions that came up while the app was built and used, with the answer the code gives today. Every entry has the same five parts:
**Problem**, **Symptoms & Logs**, **Root Cause**, **Code Solution**, **Verification & Debugging Loop**. The last part holds shell
commands to run from the folder that contains `law_enforcement_sniffer/` and `tests/`; each line prints `PASS` or `FAIL`.
`tests/run_kb_checks.py` runs them all. Blocks that need a Momentum checkout look for it in `MOM` and print `SKIP` without one; blocks
marked `# [manual]` need the device or a long run.

What the entries say about the firmware was read in Momentum's sources at API 87.1 (commit `d3f89df`). Nothing here was run on a radio
bench; where a statement comes from the simulator or from a calculation, the entry says so.

The numbers are the order in which the entries were written, so a reference such as Q32 stays valid. A missing number belonged to a part
that is no longer in the app. A paragraph that begins with a version ("1.1 update") says what that version changed.

---

## Behaviour, texts and settings

### Q1. `fbt` prints "Invalid appid" warnings, then "Missing application manifest for 'law_enforcement_sniffer'"
**Problem**
`./fbt fap_law_enforcement_sniffer` does not build the app: fbt cannot find the application manifest and the Flipper app is never compiled.

**Symptoms & Logs**
```
fbt: warning: Failed parsing manifest '<some path>/application.fam' : Invalid appid '.cli_gui'.
Must match regex 're.compile(\'^[a-z0-9_]+$\')'
...
Missing application manifest for 'law_enforcement_sniffer'
```

**Root Cause**
Confirmed cause: the manifest was saved as `application.fam.txt` (an SFTP listing showed a 384-byte file
displayed as `applica…am.txt`). fbt only reads files named exactly `application.fam`, so it never found a
manifest for the appid. The earlier theory about a trailing comma was wrong (a trailing comma is legal
Python); do not go looking for commas.

The "Invalid appid" warnings are a separate thing: they name the manifest that failed to parse, and it
belongs to another application in a scanned folder, not to this one. They are noise for this project.

Constraints enforced by `scripts/fbt/appmanifest.py`: `appid` must match `^[a-z0-9_]+$`;
`fap_version` as a string needs at least two numeric components (`"0.9.0"` is accepted); every id in
`requires` must be a known app (`gui`, `notification`, `storage` are); `targets` limits the build to
the listed hardware targets.

**Code Solution**
```python
App(
    appid="law_enforcement_sniffer",
    name="Vine Politia PRO",
    apptype=FlipperAppType.EXTERNAL,
    entry_point="vine_app_main",
    stack_size=4096,
    requires=["gui", "notification", "storage"],
    targets=["f7"],
    fap_category="Sub-GHz",
    fap_description="TETRA 380-400 MHz and PMR446 RF presence monitor (RSSI only, no decoding).",
    fap_author="Călin Cătălin Alexandru",
    fap_version="0.9.0",
    fap_icon="icon.png",
    fap_icon_assets="images",     # images/*.png -> I_<name>
)
```
`targets=["f7"]` is deliberate: the F18 API table has no `furi_hal_subghz*` exports (0 against 32 for
F7), so the app cannot link there. `requires` lists only what the source includes (`gui`,
`notification`, `storage`); the radio is reached through the HAL, not through the Sub-GHz app.
`fap_icon_assets="images"` makes fbt convert every PNG of `law_enforcement_sniffer/images/` into an `I_<name>` icon. Rename on the Pi if needed: `mv application.fam.txt application.fam`.

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
import ast, os, re
src = open('law_enforcement_sniffer/application.fam').read(); ast.parse(src)
print('PASS' if re.search(r'appid="[a-z0-9_]+"', src) else 'FAIL', 'appid format')
print('PASS' if re.search(r'fap_version="\d+\.\d+(\.\d+)?"', src) else 'FAIL', 'fap_version format')
print('PASS' if 'targets=["f7"]' in src else 'FAIL', 'target f7')
print('PASS' if 'fap_icon_assets="images"' in src and os.path.isfile('law_enforcement_sniffer/images/s_gps.png') else 'FAIL', 'icon asset folder declared and present')
print('PASS' if os.path.isfile('law_enforcement_sniffer/application.fam') and not os.path.exists('law_enforcement_sniffer/application.fam.txt') else 'FAIL', 'manifest file name')
PYEND
MOM="${MOM:-/root/Momentum-Firmware}"
[ -f "$MOM/scripts/fbt/appmanifest.py" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
MOM="$MOM" python3 -I - <<'PYEND'
# the real manifest class of the checkout accepts the file
import os, re, sys
sys.path.insert(0, os.environ['MOM'] + '/scripts')
from fbt.appmanifest import FlipperApplication, FlipperAppType
made = []
exec(compile(open('law_enforcement_sniffer/application.fam').read(), 'application.fam', 'exec'),
     {'App': lambda **kw: made.append(FlipperApplication(**kw)), 'FlipperAppType': FlipperAppType})
a = made[0]
ver = re.search(r'APP_VERSION "([\d.]+)"', open('law_enforcement_sniffer/core/vp_config.h').read()).group(1)
ok = (a.appid == 'law_enforcement_sniffer' and a.entry_point == 'law_enforcement_sniffer_app' and list(a.targets) == ['f7']
      and tuple(a.fap_version[:2]) == tuple(int(x) for x in ver.split('.')[:2]))
print('PASS' if ok else 'FAIL', 'FlipperApplication accepts application.fam')
PYEND
```
Then `./fbt fap_law_enforcement_sniffer` from the Momentum root; ignore warnings that name other manifests.

---

### Q2. The icon: why `icon.png` and not `icon.xbm`
**Problem**
The app icon has to show up in the Apps menu exactly as drawn; which source format guarantees that with Momentum's converter?

**Symptoms & Logs**
No build error. The icon in the Apps menu would show inverted (white figure on a black tile, or the
other way round) when the `.xbm` bytes are used as the source.

**Root Cause**
`documentation/AppManifests.md`: `fap_icon` is "a `.png` file, 1-bit color depth, 10x10px". Momentum's
`scripts/flipper/assets/icon.py` converts every input through `png2xbm` (ImageMagick/PIL), and the
XBM it produces uses 1 = black = drawn pixel. A hand-written `.xbm` fed to that path is interpreted as
an image with the opposite polarity, so it comes out inverted. In a 1-bit grayscale PNG `0` is black,
so the drawn pixels must be `0`.

**Code Solution**
`icon.png`: 10 x 10, bit depth 1, color type 0 (grayscale), with the drawn pixels black. Since 0.8.1 the glyph is the antenna tower
of the supplied visual asset pack (`01_DEVICE/icon.png`, SHA-256 `4826f42c7e177f2a28cbe189d75557d98aaa0bd9ff7a7ff10235d328f2d79c47`),
as XBM rows `0x10,0x00,0x38,0x00,0x54,0x00,0x92,0x00,0x10,0x00,0x18,0x00,0x14,0x00,0x3e,0x00,0x22,0x00,0xc3,0x00` (the figure of 0.8.0
and earlier is retired, and so is the old `icon.xbm`). The icon is `law_enforcement_sniffer/icon.png`; the start-up picture is a different file,
`law_enforcement_sniffer/images/*.png`.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import struct, zlib
d = open('law_enforcement_sniffer/icon.png', 'rb').read()
assert d[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
w, h, depth, ctype = struct.unpack('>IIBB', d[16:26])
print('PASS' if (w, h, depth, ctype) == (10, 10, 1, 0) else 'FAIL', 'IHDR 10x10, 1-bit grayscale:', (w, h, depth, ctype))
i, idat = 8, b''
while i < len(d):
    n, = struct.unpack('>I', d[i:i+4])
    if d[i+4:i+8] == b'IDAT': idat += d[i+8:i+8+n]
    i += 12 + n
raw, stride, rows, prev = zlib.decompress(idat), 2, [], bytearray(2)
for r in range(10):                                  # undo the PNG row filters
    f, cur = raw[r*3], bytearray(raw[r*3+1:r*3+3])
    for x in range(2):
        a = cur[x-1] if x else 0; b = prev[x]; c = prev[x-1] if x else 0
        if f == 1: cur[x] = (cur[x] + a) & 255
        elif f == 2: cur[x] = (cur[x] + b) & 255
        elif f == 3: cur[x] = (cur[x] + ((a + b) >> 1)) & 255
        elif f == 4:
            p = a + b - c; pa, pb, pc = abs(p-a), abs(p-b), abs(p-c)
            cur[x] = (cur[x] + (a if pa <= pb and pa <= pc else (b if pb <= pc else c))) & 255
    rows.append(cur); prev = cur
xbm = [0x10,0x00,0x38,0x00,0x54,0x00,0x92,0x00,0x10,0x00,0x18,0x00,0x14,0x00,0x3e,0x00,0x22,0x00,0xc3,0x00]
ok = all(((xbm[y*2 + x//8] >> (x % 8)) & 1) != ((rows[y][x//8] >> (7 - x % 8)) & 1) for y in range(10) for x in range(10))
print('PASS' if ok else 'FAIL', 'drawn pixels of the glyph are black in the PNG')
EOF
```
On the device the icon must look like the glyph (a dark antenna tower with signal marks on a light tile) in Apps -> Sub-GHz.

---

### Q3. The app starts but the screen stays empty
**Problem**
The app launches and keeps running, but the display stays blank.

**Symptoms & Logs**
No crash, no log line, a blank screen while the app is "running" (versions 0.1.0 - 0.3.2).

**Root Cause**
`View` callbacks do not receive the same pointer. From `applications/services/gui/view.c`:
```c
void* data = view_get_model(view);        // the MODEL, not view->context
view->draw_callback(canvas, data);
```
`ViewDrawCallback` is `void (*)(Canvas*, void* model)`, while `ViewInputCallback` is
`bool (*)(InputEvent*, void* context)`. The old code set the app only through `view_set_context()` and
never allocated a model, so the draw callback received `NULL` and drew nothing.

**Code Solution**
```c
typedef struct { VineApp* app; } VineViewModel;

// ui/vp_view_radar.c (the splash view in ui/vp_view_splash.c is built the same way)
View* vp_radar_alloc(VineApp* app) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLockFree, sizeof(VineViewModel));
    VineViewModel* view_model = view_get_model(view);
    view_model->app = app;                         // written once, read-only afterwards
    view_commit_model(view, false);                // LockFree: nothing to unlock
    view_set_context(view, app);                   // used by the INPUT callback
    view_set_draw_callback(view, radar_draw_callback);
    view_set_input_callback(view, radar_input_callback);
    return view;
}

void radar_draw_callback(Canvas* canvas, void* model) {
    const VineViewModel* view_model = model;
    UiSnapshot snap;
    vp_state_take_snapshot(view_model->app, &snap);  // copies the shared state under state_lock
    ...
```
The draw callback runs in the GUI thread, so it works on a copy (`UiSnapshot`) and never holds
`state_lock` while drawing.

**Verification & Debugging Loop**
```bash
# 2.1: two views (radar, settings; the frequency editor went with the Custom band), each with a locking model; no splash
[ "$(grep -l 'view_allocate_model(view, ViewModelTypeLocking, sizeof(' law_enforcement_sniffer/ui/*.c | wc -l)" = 2 ] && echo "PASS the two views allocate a locking model" || echo "FAIL model allocated"
grep -q 'static void radar_draw_callback(Canvas\* canvas, void\* model)' law_enforcement_sniffer/ui/vp_view_radar.c && echo "PASS the radar draws its model" || echo "FAIL the radar draws its model"
grep -q 'view_dispatcher_switch_to_view(app->view_dispatcher, ViewIdRadar)' law_enforcement_sniffer/app/vp_app.c && echo "PASS the radar is the first view" || echo "FAIL the first view"
```
Host simulation: every scenario renders frames with the real u8g2 library and the real Flipper fonts and
checks that no text leaves the 128 x 64 screen (`python3 tests/run_simulation.py asan`, Q27). On the device the title must be visible within a second of the start.

---

### Q4. Keys do nothing and Back cannot leave the app
**Problem**
The app ignores key presses and Back does not leave it; the whole Flipper UI can freeze.

**Symptoms & Logs**
No reaction to any key. After about 16 key presses the whole Flipper UI could freeze because the GUI
thread blocked.

**Root Cause**
`ViewDispatcher` does not call the view's input callback from the GUI thread. Its viewport callback only
queues the event (`VIEW_DISPATCHER_QUEUE_LEN` is 16, `furi_message_queue_put(..., FuriWaitForever)`).
The queue is drained by the event loop inside `view_dispatcher_run()`. The old `vine_app_main` polled
`app_running` with `furi_delay_ms()` and never called it, so nothing consumed the queue, the callback
never ran and a full queue blocked the producer. Back is handled in the same loop: if the view does not
consume it and no `previous` view exists, the dispatcher calls the navigation callback and stops only
when that callback returns `false` (`view_dispatcher.c`).

**Code Solution**
```c
bool app_navigation_callback(void* context) { UNUSED(context); return false; }  // false = stop

view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
view_dispatcher_set_navigation_event_callback(app->view_dispatcher, app_navigation_callback);
view_dispatcher_set_tick_event_callback(app->view_dispatcher, app_tick_callback, furi_ms_to_ticks(UI_TICK_MS));

int32_t vine_app_main(void* p) {
    VineApp* app = vp_app_alloc();
    furi_thread_start(app->radio_thread);
    furi_thread_start(app->motion_thread);       // 0.9.0: and the buzzer thread
    view_dispatcher_run(app->view_dispatcher);   // blocks until Back on the radar
    vp_app_free(app);
    return 0;
}
```
`radar_input_callback` returns `false` for a short Back (the key is not consumed), so the dispatcher's
navigation path runs. In the settings list the *previous* callback returns `ViewIdRadar`, so Back goes
back to the radar instead of leaving the app.

**0.9.0 update.** The sketch above shows two worker threads; the app starts three (`VineRadio`, `VineMotion` and the siren thread `VineBuzzer`). The Back rule moved into the key table (`vp_radar_key()` in `core/vp_keys.c`, Q5 and Q45): a short Back is not consumed and ends the app (also during a calibration, scenario `quit_in_calibration`), a long Back is consumed and starts the full recalibration, and the About screen leaves Back to the dispatcher, whose previous-view callback returns to the settings list.

**Verification & Debugging Loop**
```bash
grep -q 'view_dispatcher_run(app->view_dispatcher);' law_enforcement_sniffer/app/vp_app.c && echo "PASS dispatcher runs" || echo "FAIL dispatcher runs"
grep -q 'view_dispatcher_set_navigation_event_callback' law_enforcement_sniffer/app/vp_app.c && echo "PASS navigation callback" || echo "FAIL navigation callback"
grep -q 'view_dispatcher_set_tick_event_callback' law_enforcement_sniffer/app/vp_app.c && echo "PASS tick callback" || echo "FAIL tick callback"
grep -q 'result.consumed = false;' law_enforcement_sniffer/core/vp_keys.c && grep -q 'return (VpKey)\|VpKeyBack' law_enforcement_sniffer/platform/vp_input.c && echo "PASS a short Back is left to the dispatcher (key table)" || echo "FAIL Back handled in the input callback"
grep -q 'view_set_previous_callback' law_enforcement_sniffer/ui/vp_view_settings.c && echo "PASS settings Back returns to the radar" || echo "FAIL settings previous callback"
```
Host simulation: every scenario ends with Back on the radar and checks that the dispatcher stops within
1.5 s with no record left open; `settings` presses Back inside the list (the radar must come back, the app
must not quit) and `quit_in_calibration` presses Back in the middle of a calibration. On the device: Back
returns to the Apps menu within about 200 ms.

---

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
| Up / Down | previous / next mode | Down: Stealth |
| Left / Right | less / more sensitive | Right: full calibration |
| OK | mute (three in a row: Stealth, Q97) | settings |
| Back | full calibration | leave the app (Q98) |

```c
// core/vp_keys.c: only Short and Long can carry an action
if(press == VpPressShort) { switch(key) { case VpKeyUp: if(!busy) result.action = RadarActionModePrev; break; ... } }
else if(press == VpPressLong) { switch(key) { case VpKeyRight: if(!busy) result.action = RadarActionCalibrateFull; break; case VpKeyDown: result.action = RadarActionStealthToggle; break; ... } }
// Press, Release and Repeat: consumed, no action (a held key never repeats an action).
```
Up to 2.3.0 the pad was used the other way: Left / Right walked the modes and Up / Down set the sensitivity. The owner asked for the two
pairs to change places; the held keys moved with them, so the whole map turned a quarter clockwise. While a calibration runs (`busy`) only OK
short, Down long and Back long act: the radar cannot change the mode or the level in the middle of a measurement run, and a short Back is
swallowed.

**Verification & Debugging Loop**
The program compiles the shipped `core/vp_keys.c` and checks the whole table: the map above, no action on Press / Release / Repeat, no key whose
short and long press do the same thing, and nothing that would start or change a measurement while busy.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q5-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_keys.h"
int main(void) {
    int bad = 0, n = 0;
    static const struct { VpKey key; RadarAction on_short, on_long; } map[] = {
        {VpKeyUp, RadarActionModePrev, RadarActionNone}, {VpKeyDown, RadarActionModeNext, RadarActionStealthToggle},
        {VpKeyLeft, RadarActionLevelDown, RadarActionNone}, {VpKeyRight, RadarActionLevelUp, RadarActionCalibrateFull},
        {VpKeyOk, RadarActionMuteToggle, RadarActionOpenSettings}, {VpKeyBack, RadarActionCalibrateFull, RadarActionNone},
    };
    for(size_t i = 0; i < sizeof map / sizeof map[0]; i++) {
        if(vp_radar_key(map[i].key, VpPressShort, false).action != map[i].on_short || vp_radar_key(map[i].key, VpPressLong, false).action != map[i].on_long) { bad++; printf("FAIL: the map of key %d\n", (int)map[i].key); }
        n += 2;
    }
    for(int k = 0; k < VpKeyCount; k++) {
        for(int busy = 0; busy < 2; busy++) {
            const RadarKeyResult press = vp_radar_key((VpKey)k, VpPressPress, busy), release = vp_radar_key((VpKey)k, VpPressRelease, busy), repeat = vp_radar_key((VpKey)k, VpPressRepeat, busy);
            const RadarKeyResult s = vp_radar_key((VpKey)k, VpPressShort, busy), l = vp_radar_key((VpKey)k, VpPressLong, busy);
            n += 4;
            if(press.action != RadarActionNone || release.action != RadarActionNone || repeat.action != RadarActionNone) { bad++; printf("FAIL: key %d acts on Press / Release / Repeat\n", k); }
            if(s.action != RadarActionNone && s.action == l.action) { bad++; printf("FAIL: key %d does the same on a short and on a long press\n", k); }
            if(busy && (s.action == RadarActionLevelUp || s.action == RadarActionLevelDown || s.action == RadarActionModePrev || s.action == RadarActionModeNext || s.action == RadarActionCalibrateFull || l.action == RadarActionCalibrateFull || l.action == RadarActionOpenSettings)) { bad++; printf("FAIL: key %d changes something while busy\n", k); }
        }
    }
    if(bad) return 1;
    printf("PASS %d combinations: the map, only Short and Long act, busy keeps measurement runs undisturbed\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_keys.c -o "$d/p" && "$d/p"
grep -q 'case InputTypeRepeat:' law_enforcement_sniffer/platform/vp_input.c && grep -q 'case InputTypeRelease:' law_enforcement_sniffer/platform/vp_input.c && echo "PASS the translation layer names all five input types" || echo "FAIL input types"
```
Host simulation: `radar_keys` (every direction key, short and held, idle and during a calibration), `pmr_hybrid`, `full_calibration`,
`back_keys`. If a key does two things, look for a handler that reads `InputTypeRelease`.

---

### Q6. `-Werror=sign-compare` on `storage_file_read` / `storage_file_write`
**Problem**
A signed / unsigned comparison breaks the build under fbt's `-Werror`.

**Symptoms & Logs**
```
law_enforcement_sniffer.c:239:66: error: comparison of integer expressions of different signedness:
'size_t' {aka 'unsigned int'} and 'int' [-Werror=sign-compare]
```
(0.3.2 had it twice.)

**Root Cause**
`api_symbols.csv`: `storage_file_read` / `storage_file_write` return `size_t`. The old code compared them
with `(int)(count * sizeof(...))`. A cast of a *constant* is accepted, a cast of a *variable* expression
is not.

**Code Solution**
```c
const size_t length = (size_t)size;                       // size_t on both sides
if(storage_file_read(file, buffer, length) == length) { ... }
written = (storage_file_write(file, data, length) == length) && storage_file_sync(file);   // storage_replace_file(), 1.1
```
**1.1 update.** `uplink.cfg` and `settings.cfg` are written by one function, `storage_replace_file()` in `platform/vp_storage.c` (Q29); the comparison is the same.

**Verification & Debugging Loop**
```bash
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -v '_Static_assert' | grep -c '== (int)')" = 0 ] && echo "PASS no int casts on size_t results" || echo "FAIL int cast on a size_t result"
grep -q 'storage_file_write(file, data, length) == length' law_enforcement_sniffer/platform/vp_storage.c && echo "PASS size_t compared with size_t" || echo "FAIL write result compare"
```
The real proof is a compile with fbt's flags (Q23, Q25).

---

### Q7. Frequencies shown as 390.012 instead of 390.0125, and the PMR grid
**Problem**
Channel frequencies are shown with a lost digit, so neighboring channels look identical.

**Symptoms & Logs**
`F: 390.012 MHz` for a channel at 390 012 500 Hz; neighboring channels looked like duplicates.

**Root Cause**
Three decimals can only print kHz. The ETSI TS 100 392-15 variant-A grid in the 380-400 MHz band is
`390 MHz + 12.5 kHz + n x 25 kHz`; the range 390 012 500 .. 394 987 500 Hz is 199 whole 25 kHz steps, i.e.
200 channels. PMR446 has 16 channels at `446.00625 MHz + n x 12.5 kHz` (n = 0..15, last = 446.19375).
Five decimals show both grids exactly (`390.01250`, `446.00625`). The +12.5 kHz offset of the TETRA
grid is the best-supported value, **not confirmed for the Romanian network** (TECHNICAL_GAPS section 2).

**Code Solution**
```c
uint32_t vp_freq_whole_mhz(uint32_t hz) { return hz / 1000000UL; }
uint32_t vp_freq_frac_5(uint32_t hz)    { return (hz % 1000000UL) / 10UL; }   // 12500 Hz -> 01250
snprintf(line, sizeof(line), "F: %lu.%05lu MHz", vp_freq_whole_mhz(f), vp_freq_frac_5(f));

_Static_assert(((DOWNLINK_END - DOWNLINK_START) % DOWNLINK_STEP) == 0UL, "...");
_Static_assert(CHANNEL_COUNT <= MAX_FREQUENCIES, "...");
```
Uplink range derived from the downlink grid: 380 012 500 .. 384 987 500 Hz.

**Verification & Debugging Loop**
```bash
grep -q '"%lu.%05lu MHz"' law_enforcement_sniffer/ui/vp_radar_draw.c && echo "PASS 5 decimals" || echo "FAIL 5 decimals"
python3 -I tests/probe_pure.py '
CHECK(CHANNEL_COUNT == 200UL);
CHECK(vp_scan_channel_downlink(0) == 390012500UL && vp_scan_channel_downlink(199) == 394987500UL);
CHECK(vp_channel_frequency(KindUplink, 0) == 380012500UL && vp_channel_frequency(KindUplink, 199) == 384987500UL);
CHECK(vp_freq_whole_mhz(390012500UL) == 390UL && vp_freq_frac_5(390012500UL) == 1250UL);   /* 390.01250 */
CHECK(vp_freq_whole_mhz(446006250UL) == 446UL && vp_freq_frac_5(446006250UL) == 625UL);    /* 446.00625 */
CHECK(vp_pmr_channel(0) == 446006250UL && vp_pmr_channel(15) == 446193750UL);
'
```

---

### Q8. Why timed overlays are armed with a start tick and expired in the tick callback
**Problem**
A banner or text overlay that is timed with a deadline tick misbehaves when the 32-bit tick counter wraps.

**Symptoms & Logs**
Latent bug, not seen on a bench: after about 24.8 days of uptime the banner or the special text stays on
screen or never shows.

**Root Cause**
`furi_get_tick()` is a 32-bit counter. A signed comparison `(int32_t)(now - deadline) >= 0` with a
deadline stored as 0 turns false once `now >= 2^31` (24.8 days at 1 kHz).

**Code Solution**
```c
bool vp_ticks_elapsed(uint32_t now, uint32_t start, uint32_t duration) {
    return (uint32_t)(now - start) >= duration;        // modulo arithmetic: correct across the wrap
}
// armed when the event happens (flag + start tick) ...
app->alert_active = true;  app->alert_start_tick = now;
// ... and disarmed by the 10 Hz tick callback, so a stale start tick is never compared later
if(app->alert_active && vp_ticks_elapsed(now, app->alert_start_tick, furi_ms_to_ticks(ALERT_BANNER_MS)))
    app->alert_active = false;
```
The radio windows, the re-alert interval, the notification cooldown and the shake detector all use the
same helper.

**Verification & Debugging Loop**
```bash
grep -q 'return (uint32_t)(now - start) >= duration;' law_enforcement_sniffer/core/vp_util.c && echo "PASS wrap-safe elapsed" || echo "FAIL wrap-safe elapsed"
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c '(int32_t)(now')" = 0 ] && echo "PASS no signed tick compare" || echo "FAIL signed tick compare"
python3 -I tests/probe_pure.py '
CHECK(vp_ticks_elapsed(0x100u, 0xFFFFFF00u, 0x200u) && !vp_ticks_elapsed(0x100u, 0xFFFFFF00u, 0x201u));
CHECK(vp_ticks_elapsed(1000u, 0u, 1000u) && !vp_ticks_elapsed(999u, 0u, 1000u));
'
```
Host simulation: scenario `tick_wrap_alert` sets the fake tick counter 512 ms before the 32-bit wrap (the wrap
happens inside the start-up calibration) and checks that the alert and the 5 s re-alert after it still fire.

---

### Q9. What `uplink.cfg` contains, why it is plain text, and when it is written
**Problem**
What does the saved uplink list contain, in which format, and when is it written?

**Symptoms & Logs**
0.3.x stored `last_rssi`, `peak_rssi`, `detected` per entry although the requirement is "no detection
history"; a layout change of the struct made an old file read as garbage; 0.4.x - 0.5.x used a binary
header + `uint32` array that could not be edited or inspected without a hex dump.

**Root Cause**
The file was a raw dump of an in-memory struct: persistence format and runtime layout were coupled, and
every re-detection of a known carrier looked like a "change".

**Code Solution**
Plain text, one value per line, ASCII only:
```
# Vine Politia PRO uplink list: one frequency in Hz per line
VPL3
380012500
381012500
```
```c
// parse: blank lines and '#' lines ignored; the first other line must be the magic "VPL3", else the
// whole file is rejected; afterwards each line is one uplink in Hz: not a number, off the 25 kHz grid,
// outside 380.0125-384.9875 MHz, duplicate, or list full -> skipped and counted, never fatal.
ConfigParseResult vp_config_parse(const char* buf, size_t len, FrequencyList* list);
// save: format in RAM (4 KB heap buffer), write uplink.cfg.tmp, sync, close, then storage_common_rename() onto
// uplink.cfg. That rename is NOT atomic (the firmware deletes the old file first); the loader falls back to
// uplink.cfg.tmp when uplink.cfg is missing or unusable (Q29).
bool vp_storage_save_config(VineApp* app);
```
A file bigger than 4 KB is rejected (200 lines of at most 10 digits fit in about 2.2 KB). The app writes
only when the list changed (a new carrier in SCAN_DL up to 0.9.3, the end of a calibration that discovered carriers; since 1.0 only the latter, Q62),
so a hand-edited file is not rewritten. A binary file from 0.4.x / 0.5.x has no `VPL3` line and is
rejected; the list is rediscovered in one sweep. What a power cut during a save leaves behind, and how the
next start recovers it, is Q29.

**Verification & Debugging Loop** (runs the shipped parser and formatter)
```bash
python3 -I tests/probe_pure.py '
FrequencyList l; char buf[512];
const char* t = "# c\nVPL3\n380012500\n380012500\n380025000\nabc\n384987500\n";
ConfigParseResult r = vp_config_parse(t, strlen(t), &l);
CHECK(r.header_ok && l.count == 2 && r.accepted == 2 && r.skipped == 3);   /* duplicate, off-grid, text */
const char* nohdr = "380012500\n";
r = vp_config_parse(nohdr, strlen(nohdr), &l);
CHECK(!r.header_ok && l.count == 0);                                         /* no magic: rejected whole */
const char* crlf = "VPL3\r\n380012500\r\n";
r = vp_config_parse(crlf, strlen(crlf), &l);
CHECK(r.header_ok && l.count == 1 && vp_frequency_list_at(&l, 0) == 380012500UL);          /* Windows line ends */
size_t n = vp_config_format(&l, buf, sizeof buf);
FrequencyList m; r = vp_config_parse(buf, n, &m);
CHECK(n > 0 && r.header_ok && m.count == 1 && vp_frequency_list_at(&m, 0) == 380012500UL); /* round trip */
CHECK(vp_config_format(&l, buf, 10) == 0);                                      /* too small: refuses, never overruns */
'
grep -q 'storage_common_rename(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH)' law_enforcement_sniffer/platform/vp_storage.c && echo "PASS save = tmp + sync + rename (not atomic, see Q29)" || echo "FAIL save sequence"
```
Host simulation: `existing_list` (hand-edited file with two bad lines and a duplicate -> 3 uplinks),
`corrupt_cfg` (no magic line -> an empty list; the start mode is HYBRID since 1.0), `storage_failures` (rename / write failing: discovery still
works in RAM, the complete tmp file is kept only when uplink.cfg is absent and removed otherwise, a failed write
leaves uplink.cfg untouched, the next save contains the whole list) and the four power-cut scenarios of Q29.

---

### Q32. Why the 2,305-line `law_enforcement_sniffer.c` became a layered set of modules, and the rule that keeps them apart
**Problem**
Version 0.6.1 was one file of 2,305 lines that mixed grids and list arithmetic, the detector, the CC1101 calls, the SD card, two threads, two screens and the shutdown order. The request was to split it completely, with a full justification, without changing the behavior and without making the build harder than `cp -r` + `./fbt fap_law_enforcement_sniffer`.

**Symptoms & Logs**
Nothing fails at build time; the cost is in review and in verification:
* the unit tests of 0.6.1 had to cut the decision logic out of the shipped file between two text markers (`BEGIN/END PURE LOGIC`), so the tests compiled a copy of the code, not the code;
* every `static` helper in one translation unit is invisible to the linker, so an unused one is a `-Werror` failure and a dead one can only be found by reading;
* one change to the alert rules meant re-reading screens, storage and threads;
* nothing stopped UI code from calling the HAL or the pure logic from including a Furi header, so the "pure" claim was a convention, not a fact.

**Root Cause**
One file has no enforceable boundary. Three alternatives were weighed:

| Option | Verdict |
|---|---|
| keep one file and rely on comments | the status quo; boundaries stay a convention |
| a split by `#include "x.c"` (a "unity" build) | looks modular, but there is still one translation unit and no interface; rejected |
| separate `.c` / `.h` pairs, one directory per layer, one-way includes, exported names `vp_*`, rules checked by a script | chosen: the compiler enforces the interfaces, `tests/check_architecture.py` enforces the layers |

fbt compiles every `*.c` below the app folder (`GatherSources([app.sources, "!lib"])`, default glob `*.c*`, recursive), so subfolders need no entry in `application.fam`; the include root is the app folder (`CPPPATH` contains `app._appdir`), so `#include "core/vp_util.h"` works from any file.

The layers (a file may include its own layer and the layers below, never above):

| Layer | Files | Single responsibility | Lines | Project includes |
|---|---|---|---|---|
| L0 | `core/vp_config.h` | every tunable constant, the version and its build stamp (APP_VERSION_FULL), compile-time assertions (grid, timing, transmission tracking, siren, diagnostics switch, settings geometry) | 353 | C library only |
| L0 | `core/vp_util.h` `core/vp_util.c` | clamp, wrap-safe tick comparison, integer to decimal text | 49 | C library only |
| L0 | `core/vp_text.h` `core/vp_text.c` | UTF-8 stepping, folding of Romanian letters to ASCII for the fonts, word wrap on a pixel width | 218 | C library only |
| L0 | `core/vp_about.h` `core/vp_about.c` | author, brand, biography, status and quotation blocks, the Romanian page (2.0: the English page is deleted): the single source of the author data (the About accordion) | 271 | `core/vp_cc1101.h`, `core/vp_lang.h`, `core/vp_text.h` |
| L0 | `core/vp_lang.h` `core/vp_lang.c` | the two languages of the screens (Romanian, the default, and English): one table with every on-screen text in both columns, the names of the values of the settings list | 450 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_datetime.h`, `core/vp_lang_pack.h`, `core/vp_siren.h` |
| L0 | `core/vp_settings_rows.h` `core/vp_settings_rows.c` | the 24 rows of the settings list in their order, and the label of each row in the language of the screens | 531 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_melody.h`, `core/vp_nmea.h`, `core/vp_prefs.h`, `core/vp_settings_text.h`, `core/vp_util.h` |
| L0 | `core/vp_prefs.h` `core/vp_prefs.c` | settings.cfg text format and tolerant parser: the language and the switches that survive a restart; keys of older versions are read and dropped (no file I/O) | 454 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_melody.h`, `core/vp_siren.h` |
| L0 | `core/vp_present.h` `core/vp_present.c` | frequency and meter arithmetic for the screens | 40 | `core/vp_util.h` |
| L0 | `core/vp_channels.h` `core/vp_channels.c` | downlink and PMR grids, uplink list, signal class (VOICE / PMR), mode cycle (Hybrid, Tetra, PMR), scan scheduler | 264 | `core/vp_config.h` |
| L0 | `core/vp_profile.h` `core/vp_profile.c` | the detection profile of a signal class (window, hits, confirmation) | 43 | `core/vp_channels.h`, `core/vp_config.h` |
| L0 | `core/vp_detect.h` `core/vp_detect.c` | RSSI to dBm, thresholds, hysteresis detector, calibration math, alert style, the siren rule (extreme peak, pause) | 288 | `core/vp_config.h`, `core/vp_util.h` |
| L0 | `core/vp_feedback.h` `core/vp_feedback.c` | calibration progress plan and percent, sonar interval | 80 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h` |
| L0 | `core/vp_keys.h` `core/vp_keys.c` | the key tables of the radar and About screens (action and "consumed" flag) | 180 | C library only |
| L0 | `core/vp_cfgtext.h` `core/vp_cfgtext.c` | uplink.cfg text format and parser (no file I/O) | 118 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h` |
| L0 | `core/vp_siren.h` `core/vp_siren.c` | the siren as a pure function of time: the glide, fades and volume of the classic tone, the length and the pause | 136 | `core/vp_config.h` |
| L0 | `core/vp_cc1101.h` `core/vp_cc1101.c` | CC1101 SPI header bytes, status decoding, frequency registers, RSSI decoding, the 56-byte RSSI preset (23 register pairs), the rule that declares a module lost, the rule that says whose 5 V of the header it is | 255 | C library only |
| L0 | `core/vp_datetime.h` `core/vp_datetime.c` | a calendar date and time and the rule that decides whether the device clock may be printed | 109 | `core/vp_config.h` |
| L0 | `core/vp_safemode.h` `core/vp_safemode.c` | the crash breadcrumb: format, strict parser (2.0: the retired bit of the accelerometer probe is dropped), recovery after a crash, which feature is switched off | 250 | `core/vp_util.h` |
| L0 | `core/vp_trace.h` `core/vp_trace.c` | one line of the run trace kept on the card (tick, free heap, sanitised text, cut marker) and the limit of the file | 73 | C library only |
| L0 | `core/vp_csvlog.h` `core/vp_csvlog.c` | the session log line by line (2.0): one CSV line per event, the header, the BOM, the file names, escaping of data text | 442 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_datetime.h`, `core/vp_lang.h` |
| L0 | `core/vp_lang_pack.h` `core/vp_lang_pack.c` | the twelve language packs (2.0): the .lng format, the strict parser, one pack on the heap | 327 | `core/vp_lang.h` |
| L0 | `core/vp_nmea.h` `core/vp_nmea.c` | NMEA 0183 sentences of a GPS: checksum, talker rule ($GP / $GN only), latitude / longitude / satellites | 293 | C library only |
| L0 | `core/vp_settings_nav.h` `core/vp_settings_nav.c` | the selection and the window of the settings list in pixels (2.0): rows, text blocks, the disclaimer head and its stop | 241 | `core/vp_settings_rows.h` |
| L0 | `core/vp_telemetry.h` `core/vp_telemetry.c` | the live telemetry of the radar (1.2): confirmed events per band (TDL, TUL, PMR) and the last hit | 174 | `core/vp_channels.h`, `core/vp_util.h` |
| L0 | `core/vp_watchdog.h` `core/vp_watchdog.c` | the carrier watchdog: a carrier that never goes away is muted | 171 | `core/vp_config.h` |
| L1 | `platform/vp_state.h` `platform/vp_state.c` | `VineApp` (the shared state), view model, UI snapshot, run flag, the transmission tracker | 456 | `core/vp_cc1101.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_nmea.h`, `core/vp_prefs.h`, `core/vp_settings_rows.h`, `core/vp_siren.h`, `core/vp_telemetry.h`, `core/vp_txtrack.h`, `core/vp_watchdog.h`, `platform/vp_csvlog_file.h`, `platform/vp_power.h`, `platform/vp_sound.h` |
| L1 | `platform/vp_input.h` `platform/vp_input.c` | Furi `InputEvent` to the pure key / press enums | 60 | `core/vp_keys.h` |
| L1 | `platform/vp_alert.h` `platform/vp_alert.c` | LED / vibration alerts, siren and sonar requests, stealth | 208 | `core/vp_detect.h`, `platform/vp_state.h` |
| L1 | `platform/vp_storage.h` `platform/vp_storage.c` | uplink.cfg and settings.cfg: save (tmp + sync + rename) and load with recovery | 280 | `core/vp_cfgtext.h`, `core/vp_channels.h`, `core/vp_config.h`, `core/vp_prefs.h`, `platform/vp_state.h` |
| L1 | `platform/vp_datadir.h` `platform/vp_datadir.c` | 2.3: the app data folder made once for every writer (diagnostics, session log, melody store) | 21 | `core/vp_config.h` |
| L1 | `platform/vp_diag.h` `platform/vp_diag.c` | the breadcrumb file `lastrun.txt` and the run trace (`trace.txt` while a run is in progress, `last_trace.txt` after a clean end, `crash_trace.txt` after a crash), the stage codes (B.., R.., RP.., G.., S.., 2.0) | 371 | `core/vp_config.h`, `core/vp_safemode.h`, `core/vp_trace.h` |
| L1 | `platform/vp_radio.h` `platform/vp_radio.c` | one RSSI measurement window, the band guard | 71 | `core/vp_config.h`, `core/vp_detect.h`, `core/vp_util.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h` |
| L1 | `platform/vp_cc1101_spi.h` `platform/vp_cc1101_spi.c` | the SPI link to an external CC1101: one call is one complete chip access (ready wait, strobe, register, burst, state change) | 181 | `core/vp_cc1101.h` |
| L1 | `platform/vp_radio_hal.h` `platform/vp_radio_hal.c` | dual radio: the Flipper's own CC1101 or an external CC1101 module (5 V of the header, detection, reset proof, preset, GDO2, EXTI self-test, tune, RSSI, failover to the internal chip) | 462 | `core/vp_cc1101.h`, `core/vp_config.h`, `platform/vp_cc1101_spi.h`, `platform/vp_diag.h`, `platform/vp_power.h`, `platform/vp_state.h` |
| L1 | `platform/vp_csvlog_file.h` `platform/vp_csvlog_file.c` | the session log on the card (2.0): its file, its 1 KB buffer, its writes (open, append, close) | 339 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_datetime.h`, `core/vp_lang.h`, `core/vp_util.h`, `platform/vp_diag.h`, `platform/vp_sysinfo.h` |
| L1 | `platform/vp_lang_store.h` `platform/vp_lang_store.c` | a language pack read from the card into the heap while it is in use (2.0) | 83 | `core/vp_config.h`, `core/vp_lang_pack.h`, `platform/vp_sysinfo.h` |
| L1 | `platform/vp_power.h` `platform/vp_power.c` | the 5 V of the GPIO header shared by the external CC1101 and the GPS (2.0) | 78 | `core/vp_cc1101.h` |
| L1 | `platform/vp_sound.h` `platform/vp_sound.c` | the speaker without a thread of the app (2.0): the siren, its preview and the beep rendered by a timer of the firmware's timer service, reaped by the main tick | 423 | `core/vp_config.h`, `core/vp_melody.h`, `core/vp_siren.h`, `platform/vp_diag.h`, `platform/vp_state.h` |
| L1 | `platform/vp_sysinfo.h` `platform/vp_sysinfo.c` | the facts of this Flipper that the About accordion shows (heap, firmware, size of the app) | 75 | `core/vp_about.h`, `core/vp_config.h` |
| L2 | `workers/vp_radio_worker.h` `workers/vp_radio_worker.c` | the radio thread: scan, detect, discovery, uplink.cfg and settings.cfg writes; every window goes to the transmission tracker | 355 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_profile.h`, `core/vp_telemetry.h`, `core/vp_util.h`, `core/vp_watchdog.h`, `platform/vp_diag.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `workers/vp_calibration.h`, `workers/vp_radio_files.h`, `workers/vp_radio_log.h`, `workers/vp_radio_tx.h` |
| L2 | `workers/vp_calibration.h` `workers/vp_calibration.c` | noise-floor calibration (quick and full, three bands) and carrier discovery, progress and sonar | 249 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_feedback.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `workers/vp_radio_log.h` |
| L2 | `workers/vp_gps.h` `workers/vp_gps.c` | the GPS thread on the USART 13 / 14 at 9600 bps (2.0): on only while the switch is On, gives everything back when it stops | 188 | `core/vp_config.h`, `core/vp_nmea.h`, `platform/vp_diag.h`, `platform/vp_power.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| L2 | `workers/vp_radio_files.h` `workers/vp_radio_files.c` | the file work of the radio worker: the uplink list | 52 | `core/vp_config.h`, `platform/vp_state.h` |
| L2 | `workers/vp_radio_log.h` `workers/vp_radio_log.c` | what the radio worker writes in the session log: the events of the scan (2.0), one Alert line per transmission (2.1) | 266 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_csvlog.h`, `core/vp_lang.h`, `core/vp_nmea.h`, `core/vp_txtrack.h`, `core/vp_watchdog.h`, `platform/vp_csvlog_file.h`, `platform/vp_diag.h` |
| L3 | `ui/vp_view_radar.h` `ui/vp_view_radar.c` | the radar and calibration screens in the language of the screens: drawing, key handling, repaint tick | 159 | `core/vp_config.h`, `core/vp_detect.h`, `core/vp_keys.h`, `core/vp_telemetry.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_input.h`, `platform/vp_state.h`, `ui/vp_radar_draw.h`, `ui/vp_view_settings.h` |
| L3 | `ui/vp_view_settings.h` `ui/vp_view_settings.c` | the settings list (22 rows, looked up by position, never kept as pointers; labels and values in the language of the screens, the RO/EN switch) | 422 | `core/vp_config.h`, `core/vp_keys.h`, `core/vp_lang.h`, `core/vp_settings_nav.h`, `core/vp_settings_rows.h`, `core/vp_util.h`, `platform/vp_alert.h`, `platform/vp_diag.h`, `platform/vp_input.h`, `platform/vp_lang_store.h`, `platform/vp_melody_store.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h`, `ui/vp_settings_draw.h` |
| L3 | `ui/vp_radar_draw.h` `ui/vp_radar_draw.c` | the picture of the radar, the calibration and the telemetry (1.2) | 250 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_lang.h`, `core/vp_present.h`, `core/vp_telemetry.h`, `core/vp_text.h`, `law_enforcement_sniffer_icons.h`, `platform/vp_state.h`, `ui/vp_widgets.h` |
| L3 | `ui/vp_settings_draw.h` `ui/vp_settings_draw.c` | the picture of the settings screen (1.2; 2.0: the disclaimer head, the notes, the About accordion) | 416 | `core/vp_about.h`, `core/vp_lang.h`, `core/vp_settings_nav.h`, `core/vp_settings_rows.h`, `core/vp_text.h`, `core/vp_util.h`, `law_enforcement_sniffer_icons.h`, `ui/vp_widgets.h` |
| L3 | `ui/vp_widgets.h` `ui/vp_widgets.c` | the 1-bit controls the screens are drawn with: switch, pill, button, badges (1.2) | 288 | `law_enforcement_sniffer_icons.h` |
| L4 | `app/vp_app.h` `app/vp_app.c` | allocation, view dispatcher, tick (radar, settings, GPS, the end of a sound), run loop, shutdown order | 287 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h`, `platform/vp_csvlog_file.h`, `platform/vp_diag.h`, `platform/vp_lang_store.h`, `platform/vp_melody_store.h`, `platform/vp_power.h`, `platform/vp_sound.h`, `platform/vp_state.h`, `platform/vp_storage.h`, `ui/vp_view_radar.h`, `ui/vp_view_settings.h`, `workers/vp_gps.h`, `workers/vp_radio_log.h`, `workers/vp_radio_worker.h` |
| L0 | `core/vp_txtrack.h` `core/vp_txtrack.c` | one transmission = one alert (2.1): the transmissions the scan follows, one per band (TETRA uplinks, PMR), and what a window says about them (new, repeat, moved, end) | 210 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_util.h` |
| L0 | `core/vp_settings_text.h` `core/vp_settings_text.c` | the numbers of the settings screen as text (2.1) | 42 | `core/vp_util.h` |
| L2 | `workers/vp_radio_tx.h` `workers/vp_radio_tx.c` | one transmission = one alert (2.1): centring on the strongest neighbour, the alert (banner, LED, vibration, siren), the end of a transmission | 199 | `core/vp_channels.h`, `core/vp_config.h`, `core/vp_detect.h`, `core/vp_telemetry.h`, `core/vp_txtrack.h`, `core/vp_util.h`, `core/vp_watchdog.h`, `platform/vp_alert.h`, `platform/vp_radio.h`, `platform/vp_radio_hal.h`, `platform/vp_state.h`, `workers/vp_radio_log.h` |
| L0 | `core/vp_melody_fmf.h` `core/vp_melody_fmf.c` | the Flipper Music Format (.fmf) of the firmware Music Player read into the same melody table (pure, host tested) | 336 | `core/vp_melody.h` |
| L0 | `core/vp_melody.h` `core/vp_melody.c` | the custom melody: the strict .csv grammar and its limits, the fixed table of steps, the frame of a moment (pure, host tested) | 501 | `core/vp_config.h`, `core/vp_siren.h` |
| L1 | `platform/vp_melody_store.h` `platform/vp_melody_store.c` | the melodies on the card (main thread): the sounds/ folder, the example, the choice of a file in name order, its check and its hand-over to the sound | 446 | `core/vp_config.h`, `core/vp_melody.h`, `core/vp_melody_fmf.h`, `platform/vp_sound.h`, `platform/vp_state.h`, `platform/vp_sysinfo.h` |
| entry | `law_enforcement_sniffer.c` | `law_enforcement_sniffer_app()` only: allocate, run, free | 142 | `app/vp_app.h`, `core/vp_prefs.h`, `platform/vp_diag.h`, `platform/vp_state.h`, `platform/vp_storage.h` |

Measured effect: no source file exceeds 400 lines (the largest is `ui/vp_view_settings.c` since 1.1; the SPI primitives of the radio HAL moved into `platform/vp_cc1101_spi.c` in 1.1 to keep `platform/vp_radio_hal.c` under the limit); the whole `core/` layer compiles and is tested on the host without a single Furi header; `law_enforcement_sniffer.c` is the entry point only. The cost is file size, measured with `readelf -S` on the two release `.fap` files (23,796 B for 0.6.1, 32,244 B for 0.8.2, +8,445 B in section sizes): `.text` +1,488 B and `.rodata` +774 B (the splash picture is 348 B of it) are code and data that are new in 0.7.0 - 0.8.2 (splash, siren, module glue); the symbol and string tables grow by 3,796 B and the relocation tables by 2,387 B, which is metadata: every function keeps a name, every cross-module call is a relocation (the build uses `-mlong-calls -mword-relocations`). About 73 % of the growth is therefore metadata that does not occupy RAM as code does; only the allocated sections are loaded, but the loaded size was not measured on a device (TECHNICAL_GAPS 8.3). **0.9.0 update.** The layout grew from 34 (0.8.2) to 86 source files (the report, the dual-radio HAL, the buzzer thread, the key tables, the About screen); the release `.fap` of 0.9.0 is 113,984 B (TECHNICAL_GAPS 8.3), and the layer rule did not change: `tests/check_architecture.py` still passes with the same five layers.

**Code Solution**
```c
// law_enforcement_sniffer.c: the whole entry point
#include "app/vp_app.h"

int32_t vine_app_main(void* p) {
    UNUSED(p);
    VineApp* app = vp_app_alloc();
    vp_app_run(app);
    vp_app_free(app);
    return 0;
}
```
`platform/vp_state.h` owns `struct VineApp` (the shared state and its two locks); workers, views and the app layer receive the pointer, never a global. Every non-static function is named `vp_*`, is declared in the header of its module and is used by someone else; the one exception is `vine_app_main`, which fbt calls by the manifest's `entry_point`.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/check_architecture.py | tail -n 1
python3 -I - <<'PYEND'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer')
entry = (app / 'law_enforcement_sniffer.c').read_text()
defs = re.findall(r'^[A-Za-z_][\w\s\*]*\([^;]*\)\s*\{', entry, flags=re.M)
print('PASS' if len(defs) == 1 and 'law_enforcement_sniffer_app' in defs[0] else 'FAIL', 'the entry file defines one function:', defs)
sizes = {str(p.relative_to(app)): len(p.read_text().splitlines()) for p in app.rglob('*') if p.suffix in ('.c', '.h')}
print('PASS' if max(sizes.values()) <= 400 else 'FAIL', '%d files, largest %s' % (len(sizes), max(sizes, key=sizes.get)))
core = ''.join(p.read_text() for p in (app / 'core').glob('*'))
print('PASS' if not re.search(r'#include\s*<(furi|gui|storage|notification)', core) and '#include "platform/' not in core else 'FAIL', 'core/ has no Furi, GUI or upward include')
PYEND
```
`tests/run_mutation_controls.py` proves that the checker can fail: it adds `#include <furi.h>` to a `core/` file, an upward include from `core/` and from `platform/`, and requires a non-zero exit each time (Q38). If a later edit fails the check, the message names the file and the include that crosses the line; move the code to the right layer instead of loosening the rule.

---

### Q35. When may the siren sound? One signal threshold, one value to compare, three exclusions
**Problem**
The buzzer must sound only when a TETRA transmitter is extremely close, and never for a normal detection; normal detections keep the LED and vibration alert without the buzzer.

**Symptoms & Logs**
Before 0.8.0 the app had no buzzer path. The first draft of the rule invites three mistakes, visible only in use:
```
ALERT TETRA UL 381012500 Hz, peak -91 dBm          # normal detection: no sound (correct)
ALERT TETRA UL 381012500 Hz, peak -64 dBm, SIREN   # extremely close: siren
```
* comparing the live `rssi_dbm` of the screen instead of the confirming window makes the decision flicker with every sample;
* a siren on PMR446 (walkie-talkies, no police) or while the user has muted the app or switched on stealth would break the existing promises of OK-short (mute) and shake / RIGHT-long (stealth = no sound, no light).

**Root Cause**
The detector already hands the worker `window.peak_dbm`: the strongest RSSI sample of the measurement window that confirmed the alert, converted to an integer dBm by `vp_rssi_to_dbm()` (NaN and out-of-range are clamped before the cast, Q23). That is the single value to compare. The automatic detection threshold is the calibrated noise floor of the band plus `MARGIN_MAX_DB - sensitivity` dB (`MARGIN_MAX_DB` is 20, the default floor -100 dBm), so a normal detection sits in the region of -100 .. -80 dBm and `RSSI_EXTREME_THRESHOLD_DBM = -65` is the "practically next to me" level well above it. The value is a design default, not a measured distance: how many meters -65 dBm is depends on the antenna, the terminal's power and the surroundings (TECHNICAL_GAPS 3.11).

**Code Solution**
```c
#define RSSI_EXTREME_THRESHOLD_DBM (-65)
_Static_assert(RSSI_EXTREME_THRESHOLD_DBM > RSSI_MIN_DBM && RSSI_EXTREME_THRESHOLD_DBM <= RSSI_MAX_DBM, "...");

bool vp_signal_is_extreme(int32_t peak_dbm) { return peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM; }   // -65 qualifies, -66 does not

// workers/vp_radio_worker.c, inside the notification cooldown:
siren = (pick->kind != KindPmr) && (style == AlertStyleFull) &&
        vp_siren_due(vp_signal_is_extreme(peak_dbm), app->siren_played, now, app->last_siren_tick,
                     furi_ms_to_ticks(SIREN_COOLDOWN_MS));
```
`AlertStyleFull` is the style produced by `vp_alert_style(muted, stealth)` only when the app is neither muted nor in stealth. The log line carries the peak and the word SIREN, so a field test can be read from the CLI `log`.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'CHECK(!vp_signal_is_extreme(-66)); CHECK(vp_signal_is_extreme(-65)); CHECK(vp_signal_is_extreme(-64)); CHECK(vp_signal_is_extreme(RSSI_MAX_DBM)); CHECK(!vp_signal_is_extreme(RSSI_MIN_DBM)); CHECK(vp_siren_due(true, false, 0U, 0U, 1000U)); CHECK(!vp_siren_due(false, false, 0U, 0U, 1000U));'
python3 -I tests/check_source_contracts.py | tail -n 1
for scenario in siren_threshold siren_mute_stealth pmr_hybrid; do
  SIM_SCENARIO=$scenario MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |checks|exit code" | tail -n 3 || exit 1
done
```
`siren_threshold` drives carriers at -66, -65 and -64 dBm and requires the siren only from -65 up; `siren_mute_stealth` requires no buzzer note while muted or in stealth and a siren at once after both are left; `pmr_hybrid` requires no buzzer note for a PMR alert at -65 dBm. The mutation controls change `>=` to `>`, remove the PMR exclusion and remove the style condition; each one must make a check fail (Q38).


**0.9.0 update.** The decision rule is unchanged (TETRA only, full style, extreme confirming peak). Two things were added around it: the "Siren volume" row (Off / Low / Mid / High) - with Off the alert keeps its LED and vibration and does not start the pause - and the sound itself, which is no longer a chirp inside the notification sequence but three whoops (a 1,600 -> 3,200 Hz glide). Where this entry says "yelp" or "buzzer note", read "whoop".

---

### Q37. The siren's lights and vibration: why the delays add up to 1200 ms and why only exported delays are used
**Problem**
The siren alert (an extremely strong TETRA uplink, volume other than Off) shows a red / blue / red LED sequence and vibrates for `ALERT_SEQUENCE_MS` = 1200 ms; the sound has to last as long as the lights. Up to 0.8.x one `NotificationSequence` (`sequence_police_yelp`) carried the lights, the vibration and the three chirps E6 -> A6 -> C7. In 0.9.0 the sound left the sequence, which was renamed `sequence_police_lights`; the 1200 ms rule stayed, because the sound (3 whoops of 400 ms) and the lights must end together, and the 30 s pause is counted from that end (Q36). Since 2.0 the sound is rendered by a timer of the firmware (Q84).

**Symptoms & Logs**
Two defects of the first draft of the chirp sequence, both found by adding the numbers up and by checking the SDK, not by listening:
```
chirp:  e6 +60, a6 +60, c7 +100, off, +100   ->  320 ms        (x2)
chirp:  e6 +60, a6 +60, c7 +120, off         ->  240 ms
total:  320 + 320 + 240 = 880 ms, not 1200 ms
error:  'message_delay_60' undeclared (first use in this function)     [-Werror]
```
Both defects belong to the old chirp draft; the current sequence has the same arithmetic rule (delays = 1200 ms) and the same exported-delays rule, and a source contract and the scenario `siren_extreme` guard them.

**Root Cause**
`notification_messages.h` exports exactly `message_delay_1 / 10 / 25 / 50 / 100 / 250 / 500 / 1000`; there is no 60 or 120 ms delay, so a sequence with such a delay does not compile. A whoop period of 400 ms is therefore built as 250 + 100 + 50. `notification_message()` queues the sequence and returns at once; the notification thread then plays it. Vibration and LED states set by a sequence stay set until the same sequence clears them, so the last color ends with `message_vibro_off` and `message_red_0`; a sequence that ends with an output on would leave it on until the next alert.

**Code Solution**
```c
// platform/vp_alert.c: 3 whoops x (250 + 100 + 50) ms = 1200 ms = ALERT_SEQUENCE_MS
static const NotificationSequence sequence_police_lights = {
    &message_display_backlight_on,
    &message_vibro_on,
    &message_red_255,  &message_delay_250, &message_delay_100, &message_delay_50, &message_red_0,
    &message_blue_255, &message_delay_250, &message_delay_100, &message_delay_50, &message_blue_0,
    &message_red_255,  &message_delay_250, &message_delay_100, &message_delay_50, &message_vibro_off, &message_red_0,
    NULL,
};

// vp_alert_play(): the lights are queued, the sound is started by a thread flag in the same call
notification_message(app->notifier, &sequence_police_lights);
furi_thread_flags_set(furi_thread_get_id(app->buzzer_thread), BuzzerFlagSiren);
```
`notification_message_block()` exists but is deliberately not used: it would hold the radio worker for 1.2 s and the app would miss the next channels. The sound is not part of the sequence any more, so the Flipper's own speaker-volume setting no longer scales it: the app has its own volume (Off / Low / Mid / High); the vibration setting of the Flipper still applies to the lights sequence.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'KBPY'
import re
src = open('law_enforcement_sniffer/platform/vp_alert.c', encoding='utf-8').read()
body = src[src.index('sequence_police_lights = {'):]; body = body[:body.index('NULL,')]
delays = [int(n) for n in re.findall(r'message_delay_(\d+)', body)]
cfg = open('law_enforcement_sniffer/core/vp_config.h', encoding='utf-8').read()
total = int(re.search(r'ALERT_SEQUENCE_MS\s+(\d+)U', cfg).group(1))
colors = re.findall(r'message_(red|blue)_255', body)
print('PASS' if sum(delays) == total == 1200 else 'FAIL', 'delays add up to', sum(delays), 'ms, ALERT_SEQUENCE_MS =', total)
print('PASS' if colors == ['red', 'blue', 'red'] else 'FAIL', 'LED order red / blue / red:', colors)
print('PASS' if 'message_note_' not in body and 'message_sound_off' not in body else 'FAIL', 'no sound in the lights sequence (the buzzer thread plays it)')
print('PASS' if body.rstrip().endswith('&message_red_0,') and 'message_vibro_off' in body else 'FAIL', 'the sequence ends with the vibration and the LED off')
print('PASS' if 'message_delay_60' not in src and 'message_delay_120' not in src else 'FAIL', 'only delays that the firmware exports')
KBPY
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_api_symbols.py | tail -n 1
SIM_SCENARIO=siren_extreme MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E ' 0 failures$|exit code 0'
```
The simulator records every `notification_message()` call with its messages; `siren_extreme` rebuilds the lights sequence from the recorded messages (red / blue / red, the 1200 ms sum, vibration off at the end) and checks the sound that the fake speaker recorded (three whoops). The sound quality itself (the loudness of the piezo, how sharp the sweep is) cannot be judged by any host check: listen on the device, and if the lights and the sound drift apart change only the delays and the `SIREN_*` constants together, then re-run this block.

---

### Q44. Romanian text on a font that has no Romanian letters: real spelling in the data, folded copy on the screen, wrap by pixels
**Problem**
The owner's name ("Călin Cătălin Alexandru"), the brand ("Ciocanul lui Călin"), the biography ("DESPRE MINE"), the status line and the Sun Tzu quotation must appear in the app, spelled correctly, and in the Markdown report. The Flipper's fonts hold ASCII only: a character such as `ă`, `ș` or `ț`
is not drawn at all, so a name drawn as it is loses letters ("Clin Ctlin"). A second problem is the width: the screen is 128 pixels wide and the texts are long, so a paragraph has to be broken into lines, and a break in the middle of a two-byte letter produces an invalid string.

**Symptoms & Logs**
* The About screen with the unfolded text would show gaps where the letters are. The host simulation draws with the real Flipper fonts and checks the premise instead of assuming it: `sim_text_width(FontSecondary, "\xC4\x83") == 0` while `"a"` has a width (scenario `about_screen`, the message says "the font is expected to have no ă").
* Seen on the screen after the fix: `Calin Catalin Alexandru`, `By Ciocanul lui Calin`, `"Toate razboaiele se bazeaza pe inselaciune."` (up to 1.0 the list row of the settings was the hand-folded `ABOUT_ROW_LABEL_ASCII`; since 1.1 the row is folded from the credit of the About page of the language of the screens, `Creat de Ciocanul lui Calin` or `By Ciocanul lui Calin`). The report and the README keep `Călin Cătălin Alexandru`, `Ciocanul lui Călin` and `Internă` / `Externă`.
* A damaged text (an overlong sequence `C0 80`, a truncated lead byte, a lone continuation byte) folds to `?` characters, never to a crash or a half character: `a\xC0\x80b` becomes `a??b`.

**Root Cause**
1. *The data and the display have different needs, so they are two representations of one source.* `core/vp_about.h` holds every string as UTF-8 with the real spelling (the compiler reads the sources as UTF-8: `strlen("ă") == 2`). The screen draws `vp_ascii_fold()` of it; the report writes the original (the file is UTF-8 without a BOM, which every Markdown viewer reads as UTF-8).
   The single source of the author data is `vp_author_info(language)`: the About screen and every report read the same values, so the app cannot show one name and write another (the page is Romanian in every language).
2. *The fold is a table, not a guess.* `ă â -> a`, `î -> i`, `ș ş -> s`, `ț ţ -> t` (and the capitals), typographic quotes `„ “ ” « »` -> `"`, `‘ ’` -> `'`, dashes -> `-`, the no-break space -> a space, everything else -> `?`. Both the comma-below letters (U+0219, U+021B) and the old cedilla code points (U+015F, U+0163) are folded, because Romanian text in the wild uses both.
   `vp_utf8_step()` validates every sequence (continuation bytes, overlong forms, the range up to U+10FFFF, surrogates); an invalid or truncated sequence is one unit of one byte, so the caller always makes progress.
3. *Wrapping is done on the folded text, by pixel width, with a measure that the caller supplies.* `vp_wrap_text()` is greedy: it breaks at spaces, drops the spaces between lines, honors `\n`, splits a word that is wider than a line between two characters, and gives a single over-wide character a line of its own; it never breaks inside a multibyte character (the wrap test runs on the UTF-8 original as well).
   The UI passes the canvas width function, so the pure core needs no Furi and the host test uses a fixed-pitch stand-in.
4. *Scope of the personal data.* The biography and the status line are defined in `vp_about.h`, are drawn on the About screen and appear in the README; they are **not** part of `VpAuthorInfo` and therefore never reach the report or the manifest. The quotation is an adaptation of the opening sentence of chapter I of Sun Tzu's *The Art of War*
   ("All warfare is based on deception"), labeled "adaptare" on the screen, not a quotation from a published Romanian edition.
5. *No invented contact data.* `ABOUT_EMAIL`, `ABOUT_SITE` and `ABOUT_AUTHOR_NAME` may be redefined on the compiler command line; an empty value hides its line on the screen and stays empty in the report.

**Code Solution**
```c
// core/vp_about.h (the data: real spelling)
#define ABOUT_AUTHOR_NAME     "Călin Cătălin Alexandru"
#define ABOUT_CREDIT          "Creat de " ABOUT_BRAND_NAME   // the title of the Romanian page and the last row of the list (1.1)
#define ABOUT_CREDIT_EN       "By " ABOUT_BRAND_NAME         // the English page (1.1)

// core/vp_settings_rows.c (the list row, 1.1): folded from the credit of the page, no hand-made twin to keep in step
vp_ascii_fold(vp_author_info(language)->credit, scratch, cap);

// ui/vp_view_about.c (the screen): fold once, wrap by pixels, keep the layout on the heap
vp_ascii_fold(blocks[b].text, layout->folded, sizeof(layout->folded));
const size_t lines = vp_wrap_text(layout->folded, about_measure, &measure, ABOUT_TEXT_W, layout->wrapped, room);

// core/vp_text.c
static char fold_codepoint(uint32_t cp) {
    switch(cp) {
    case 0x0103: /* ă */ case 0x00E2: /* â */ return 'a';
    case 0x0219: /* ș */ case 0x015F: /* ş */ return 's';
    ...
    default: return '?';
    }
}
```

**Verification & Debugging Loop**
The program compiles every shipped `core/*.c` with the sanitizers and checks the cases above: the name, the brand, the quotation and every About text fold to pure ASCII without a single `?`, bad UTF-8 is safe, a full output buffer is never overrun, and the biography wraps into lines no wider than the screen, with both ends of every line on a character boundary.
The screen itself is checked by the simulation scenario `about_screen` (real fonts: the frames are compared line by line, the bottom of the scroll is found by pixel comparison, no frame violates the screen), and `test_about` in `tests/test_pure.c` pins every block and its order.
```bash
# [manual] record of the version it was written for: the English About page and its ABOUT_*_EN constants were removed in 2.0 (VP-222); the folding and the wrap are held by the logic tests
set -o pipefail
d=$(mktemp -d /tmp/vp-q44-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_about.h"
#include "core/vp_settings_rows.h"
#include "core/vp_text.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
/* a stand-in for the canvas: 6 px per CHARACTER (a multibyte sequence is one character), like a fixed-pitch font */
static uint32_t measure(const char* text, size_t len, void* context) {
    (void)context;
    uint32_t chars = 0;
    for(size_t i = 0; i < len;) { uint32_t cp; i += vp_utf8_step(&text[i], len - i, &cp); chars++; }
    return chars * 6U;
}
static int is_continuation(const char* p) { return (((unsigned char)*p) & 0xC0U) == 0x80U; }
int main(void) {
    char folded[400];
    /* 1. the owner's name, the brand and the biography keep the real spelling in the data and fold to pure ASCII for the screen */
    CHECK(strlen("ă") == 2 && strlen("Călin") == 6);                       /* the compiler reads the sources as UTF-8 */
    vp_ascii_fold(ABOUT_AUTHOR_NAME, folded, sizeof folded);
    printf("%s -> %s\n", ABOUT_AUTHOR_NAME, folded);
    CHECK(!strcmp(folded, "Calin Catalin Alexandru"));
    vp_ascii_fold(ABOUT_CREDIT, folded, sizeof folded);
    CHECK(!strcmp(folded, "Creat de Ciocanul lui Calin"));                   /* the Romanian page and its list row (1.1) */
    vp_ascii_fold(ABOUT_CREDIT_EN, folded, sizeof folded);
    CHECK(!strcmp(folded, "By Ciocanul lui Calin"));                         /* the English page and its list row */
    char scratch[SETTINGS_LABEL_CHARS];
    CHECK(!strcmp(vp_settings_label(SettingsItemAbout, VpLanguageRo, scratch, sizeof scratch), "Creat de Ciocanul lui Calin"));
    CHECK(!strcmp(vp_settings_label(SettingsItemAbout, VpLanguageEn, scratch, sizeof scratch), "By Ciocanul lui Calin"));
    const char* const texts[] = {ABOUT_BIO, ABOUT_STATUS, ABOUT_QUOTE, ABOUT_QUOTE_SOURCE, ABOUT_BIO_HEADING, ABOUT_STATUS_HEADING,
                                 ABOUT_BIO_EN, ABOUT_STATUS_EN, ABOUT_QUOTE_EN, ABOUT_QUOTE_SOURCE_EN, ABOUT_BIO_HEADING_EN, ABOUT_STATUS_HEADING_EN};
    for(size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
        const size_t len = vp_ascii_fold(texts[i], folded, sizeof folded);
        CHECK(len == strlen(folded) && len < 320U);
        for(size_t k = 0; k < len; k++) CHECK((unsigned char)folded[k] < 0x80U && folded[k] != '?');
    }
    vp_ascii_fold(ABOUT_QUOTE, folded, sizeof folded);
    printf("%s\n", folded);
    CHECK(!strcmp(folded, "\"Toate razboaiele se bazeaza pe inselaciune.\""));
    vp_ascii_fold(ABOUT_QUOTE_EN, folded, sizeof folded);
    CHECK(!strcmp(folded, "\"All warfare is based on deception.\""));        /* the English page: Giles's translation (1.1) */
    /* 2. bad input never breaks it: an overlong sequence, a truncated one, a stray continuation byte, a full buffer */
    CHECK(vp_ascii_fold("a\xC0\x80" "b", folded, sizeof folded) == 4 && !strcmp(folded, "a??b"));
    CHECK(vp_ascii_fold("x\xC4", folded, sizeof folded) == 2 && !strcmp(folded, "x?"));
    CHECK(vp_ascii_fold("x\x83y", folded, sizeof folded) == 3 && !strcmp(folded, "x?y"));
    char tiny[6];
    CHECK(vp_ascii_fold("Călin Cătălin", tiny, sizeof tiny) == 5 && !strcmp(tiny, "Calin") && vp_ascii_fold("x", tiny, 0) == 0);
    /* 3. word wrap: no line wider than the screen, nothing lost, never inside a multibyte character */
    VpWrapLine lines[40];
    const uint32_t max_px = 124U;
    const size_t count = vp_wrap_text(ABOUT_BIO, measure, NULL, max_px, lines, 40U);
    printf("the biography wraps into %u lines of at most %u px\n", (unsigned)count, (unsigned)max_px);
    CHECK(count >= 5U && count < 40U);
    size_t covered = 0;
    for(size_t i = 0; i < count; i++) {
        const char* text = ABOUT_BIO + lines[i].start;
        CHECK(lines[i].len > 0 && measure(text, lines[i].len, NULL) <= max_px);
        CHECK(!is_continuation(text) && !is_continuation(text + lines[i].len));       /* both ends sit on a character boundary */
        covered += lines[i].len;
    }
    CHECK(covered + count - 1U >= strlen(ABOUT_BIO) - 8U);                            /* only the spaces between lines are dropped */
    /* a word wider than a line is split between two characters, a single over-wide character still gets a line */
    const char* const longword = "Supercalifragilisticexpialidocious";
    const size_t split = vp_wrap_text(longword, measure, NULL, 60U, lines, 40U);
    CHECK(split >= 4U);
    for(size_t i = 0; i < split; i++) CHECK(measure(longword + lines[i].start, lines[i].len, NULL) <= 60U);
    CHECK(vp_wrap_text("ă", measure, NULL, 2U, lines, 40U) == 1U && lines[0].len == 2U);
    CHECK(vp_wrap_text("", measure, NULL, 124U, lines, 40U) == 0U && vp_wrap_text("abc", measure, NULL, 124U, lines, 0U) == 0U);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: real spelling in the data, ASCII on the screen, safe on bad UTF-8, wrap on character boundaries\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -o "$d/p" && "$d/p"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
grep -q "vp_ascii_fold" law_enforcement_sniffer/core/vp_text.h && echo "PASS the folding of the Romanian letters is in core/vp_text.h" || echo "FAIL vp_ascii_fold"
python3 -I tests/run_logic_tests.py | tail -n 1 | grep -q " 0 failures$" && echo "PASS the logic tests (core/, host build with the sanitizers)" || echo "FAIL the logic tests"
```
When a text shows `?` on the screen the fold table lacks that letter: add it to `fold_codepoint()` and to the probe; when a line is cut, compare `ABOUT_TEXT_W` (vp_view_about.c (1.x, removed in 2.0)) with the pixel width the canvas reports.

---

### Q49. CC1101 over SPI: the six places where a plausible register access is wrong
**Problem**
Writing a second CC1101 driver (for the external module, Q48) is mostly a matter of not repeating the classic mistakes, each of which compiles, runs and returns a plausible number. The app needs only: version check, reset, preset, frequency, RX, RSSI, idle, power-down. No transmit strobe exists in the source.

**Symptoms & Logs**
* A VERSION that reads `00` or `FF`: an empty bus (SO low or stuck high), not a "new revision".
* An RSSI that is always `-74.0 dBm`: raw 0, which a dead bus produces; or the strobe of the SRX command instead of a read.
* A tune that lands about 4 % off the channel (a 27 MHz crystal in the frequency word, where the board has 26 MHz: control `cc1101-crystal-27`): the chip listens beside the channel and the level never follows the signal.
* `External CC1101: the reset did not take effect (IOCFG0 reads 12, expected 3F)`: SRES was not executed (a line held, a module that ignores the strobe).
* The probe output below: `RSSI status register 0x34: read header F4; the same address without the burst bit (B4) is the SRX strobe, not a read`.

**Root Cause**
1. *The burst bit selects a status register.* Registers 0x30-0x3D are strobes when written and status registers when read **with** bit 6 (burst) set; without it the same header is a command. `vp_cc1101_header_read_status()` is the only function that builds that header (0xF1 for VERSION, 0xF4 for RSSI); `vp_cc1101_header_read(0x34)` would be 0xB4 = SRX | read. Control `cc1101-burst-bit-lost`.
2. *RSSI is two's complement in half decibels with an offset of 74 dB*: `(int8_t raw) / 2 - 74` (datasheet 17.3). Raw 0x00 is -74.0 dBm, 0x64 is -24.0, 0xA0 is -122.0, 0x80 is -138.0. The most believable wrong level, -74 dBm, is exactly what a dead bus reads; the HAL therefore never trusts the value without the RX state in the status byte (Q48). Control `cc1101-rssi-offset`.
3. *The status byte comes first in every access* (bit 7 = chip not ready, bits 6..4 = state). Checking it costs nothing and turns a silent failure into a `false`.
4. *Reset and power-down have rules.* SRES is followed by a wait for SO to fall (the HAL's `ext_open()` does it at the next access), and the reset is proven by IOCFG0 = 0x3F; SPWD is accepted in IDLE only and takes effect when CS goes high; SFRX in IDLE only; the synthesizer is calibrated with SCAL after every new frequency word, and the state polled until IDLE.
5. *The frequency word.* `FREQ = hz * 2^16 / 26 MHz`, truncated (the firmware truncates as well), a resolution of 396.7 Hz; the real frequency is computed back from the word and returned. 390.0125 MHz gives `0F 00 1F` and 390 012 298 Hz. The bands the firmware accepts are 281-361, 378-481 and 749-962 MHz (both ends included); an invalid frequency writes no register at all (control `cc1101-invalid-frequency-tuned`).
   The chip's **specified** bands are 300-348, 387-464 and 779-928 MHz: the TETRA uplink at 380-385 MHz is inside what the firmware accepts but below the specification, so reception there is best effort and untested.
6. *One preset, two chips, one changed byte.* The 46 bytes (18 register pairs, the terminator, 8 bytes of PATABLE) are the firmware's 2-FSK async preset with MDMCFG4 changed from 0x67 to 0xF7 (the receive filter bandwidth from 270.8 kHz to 58 kHz: a narrower filter, chosen for the 25 kHz channel grid; its effect on a real signal was not measured); the internal chip takes the array as it is, the external chip is written pair by pair and read back. No register above 0x2E is ever a preset pair.
   `tests/check_cc1101_constants.py` compares every address, the strobes, the bands, the preset (all bytes except MDMCFG4) and the pins with `lib/drivers/cc1101_regs.h`, `furi_hal_subghz.c` and the SPI configuration of the reviewed Momentum.

**Code Solution**
```c
// core/vp_cc1101.c
uint8_t vp_cc1101_header_read_status(uint8_t reg) { return (uint8_t)(VP_CC1101_READ | VP_CC1101_BURST | reg); }   // 0x31 -> 0xF1, 0x34 -> 0xF4
float vp_cc1101_rssi_dbm(uint8_t raw) { const int8_t steps = (int8_t)raw; return (steps / 2.0f) - 74.0f; }
bool vp_cc1101_version_valid(uint8_t version) { return (version == 0x14U) || (version == 0x04U); }
```

**Verification & Debugging Loop**
The program compiles the shipped `core/*.c` with the sanitizers: the header bytes, the clash between the status read and the SRX strobe, the RSSI values at the ends and in the middle, the status byte, the version, the frequency word against the integer formula, the bands (including that an invalid frequency leaves the registers untouched), the preset layout and the labels of the antenna.
The second command compares the same numbers with the firmware sources (needs the Momentum checkout).
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q49-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include "core/vp_cc1101.h"
#include "core/vp_lang.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    /* 1. the header byte: bit 7 = read, bit 6 = burst. A status register (0x30..0x3D) shares its address with the strobes. */
    CHECK(vp_cc1101_header_write(VP_CC1101_REG_IOCFG0) == 0x02U && vp_cc1101_header_read(VP_CC1101_REG_IOCFG0) == 0x82U);
    CHECK(vp_cc1101_header_write_burst(VP_CC1101_REG_PATABLE) == 0x7EU);
    CHECK(vp_cc1101_header_read_status(VP_CC1101_STATUS_VERSION) == 0xF1U && vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI) == 0xF4U);
    printf("RSSI status register 0x34: read header %02X; the same address without the burst bit (%02X) is the SRX strobe, not a read\n", vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI), vp_cc1101_header_read(VP_CC1101_STATUS_RSSI));
    CHECK(vp_cc1101_header_read(VP_CC1101_STATUS_RSSI) == (VP_CC1101_STROBE_SRX | VP_CC1101_READ));
    /* 2. RSSI: two's complement, half a dB per step, offset -74 dB. A dead bus reads raw 0 = a believable -74 dBm. */
    CHECK(vp_cc1101_rssi_dbm(0x00U) == -74.0f && vp_cc1101_rssi_dbm(0x64U) == -24.0f && vp_cc1101_rssi_dbm(0xA0U) == -122.0f && vp_cc1101_rssi_dbm(0x80U) == -138.0f && vp_cc1101_rssi_dbm(0xFFU) == -74.5f);
    printf("raw 00 -> %.1f dBm, raw 64 -> %.1f, raw A0 -> %.1f, raw 80 -> %.1f, raw FF -> %.1f\n", vp_cc1101_rssi_dbm(0x00U), vp_cc1101_rssi_dbm(0x64U), vp_cc1101_rssi_dbm(0xA0U), vp_cc1101_rssi_dbm(0x80U), vp_cc1101_rssi_dbm(0xFFU));
    /* 3. the status byte: bit 7 = chip NOT ready, bits 6..4 = the state; an empty bus (0x00) says "ready, IDLE", never RX */
    CHECK(vp_cc1101_status_ready(0x1FU) && vp_cc1101_status_state(0x1FU) == VpCc1101StateRx && !vp_cc1101_status_ready(0x8FU) && vp_cc1101_status_state(0x00U) == VpCc1101StateIdle);
    CHECK(vp_cc1101_status_state(0x6FU) == VpCc1101StateRxOverflow && vp_cc1101_status_state(0x2FU) == VpCc1101StateTx);
    /* 4. the version: 0x14 and 0x04 only; 0x00 and 0xFF are what an empty or a stuck bus reads */
    CHECK(vp_cc1101_version_valid(0x14U) && vp_cc1101_version_valid(0x04U) && !vp_cc1101_version_valid(0x00U) && !vp_cc1101_version_valid(0xFFU) && !vp_cc1101_version_valid(0x33U));
    /* 5. the frequency word: hz * 2^16 / 26 MHz, truncated, 396.7 Hz per step; the same bands as the firmware accepts */
    uint8_t r[3] = {0, 0, 0};
    uint32_t real = vp_cc1101_frequency_regs(390012500UL, r);
    const uint32_t word = ((uint32_t)r[0] << 16) | ((uint32_t)r[1] << 8) | r[2];
    printf("390.0125 MHz -> FREQ2/1/0 = %02X %02X %02X (word %lu), the synthesizer gets %lu Hz\n", r[0], r[1], r[2], (unsigned long)word, (unsigned long)real);
    CHECK(real != 0U && real <= 390012500UL && 390012500UL - real < 397U && word == (uint32_t)(((uint64_t)390012500ULL << 16) / 26000000ULL));
    CHECK(vp_cc1101_frequency_valid(381012500UL) && vp_cc1101_frequency_valid(446006250UL) && vp_cc1101_frequency_valid(394987500UL));   /* 380-385 MHz is below the specified 387 MHz but inside what the firmware accepts */
    CHECK(!vp_cc1101_frequency_valid(0U) && !vp_cc1101_frequency_valid(200000000UL) && !vp_cc1101_frequency_valid(362000000UL) && !vp_cc1101_frequency_valid(1000000000UL));
    uint8_t untouched[3] = {0xAA, 0xBB, 0xCC};
    CHECK(vp_cc1101_frequency_regs(362000000UL, untouched) == 0U && untouched[0] == 0xAA && untouched[1] == 0xBB && untouched[2] == 0xCC);   /* an invalid frequency writes nothing */
    /* 6. the preset (2.0: 23 register pairs, Q87): the terminator, 8 bytes of PATABLE = 56 bytes, no register above 0x2E, MDMCFG4 = 0xF5 */
    const uint8_t* p = vp_cc1101_rssi_preset();
    int seen_mdmcfg4 = 0; uint8_t mdmcfg4 = 0;
    for(unsigned i = 0; i < VP_CC1101_PRESET_PAIRS; i++) {
        CHECK(p[2U * i] <= 0x2EU);
        if(p[2U * i] == 0x10U) { seen_mdmcfg4++; mdmcfg4 = p[2U * i + 1U]; }
    }
    CHECK(VP_CC1101_PRESET_BYTES == 56U && p[46] == 0x00U && p[47] == 0x00U && seen_mdmcfg4 == 1 && mdmcfg4 == 0xF5U);
    printf("preset: %u bytes, MDMCFG4 = %02X (the firmware's 2-FSK async preset has 67: 270.8 kHz RX filter -> 58 kHz)\n", (unsigned)VP_CC1101_PRESET_BYTES, mdmcfg4);
    /* 7. labels (the language table, ASCII on the screen; 2.0: no report); a value outside the enum is the internal radio */
    CHECK(!__builtin_strcmp(vp_lang_antenna(VpLanguageRo, VpRadioExternal), "Externa") && !__builtin_strcmp(vp_lang_antenna(VpLanguageEn, VpRadioExternal), "External") && !__builtin_strcmp(vp_lang_antenna(VpLanguageRo, (VpRadioSource)7), "Interna"));
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: headers, RSSI, status, version, frequency word, preset, labels\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -lm -o "$d/p" && "$d/p"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_cc1101_constants.py | tail -n 1
```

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

### Q76. Which VCO core the CC1101 must use at 380–385, 390–395 and 446 MHz, and how the app sets it
**Problem**
The synthesizer of the CC1101 has two VCO cores. The firmware never chooses one: after a reset the calibration picks a core by
itself (TEST0.VCO_SEL_CAL_EN = 1) at every frequency. TI's SmartRF exports force the high core near the top of each band. Which
setting is right for the uplinks (380–385 MHz, under TI's 387 MHz edge), the downlinks (390–395 MHz) and PMR446?

**Symptoms & Logs**
None on the screen: a wrong core shows up as a calibration that does not lock (FSCAL1 = 0x3F, KI-01) or as a level a few dB off.
2.0 logs `CC1101: no PLL lock at <Hz> Hz with either VCO core (<n> so far)` when neither core locks.

**Root Cause**
TI's rule (SmartRF Studio, TI E2E "CC1101 VCO selection"): in 387–464 MHz the high core is forced from 430.5 MHz on (TEST0 = 0x09,
FSCAL2 = 0x2A); below, TEST0 = 0x0B (selection stage on) and FSCAL2 = 0x0A, the reset values. The other bands switch at 322.88 MHz
(300–348) and 861 MHz (779–928). The firmware's extended bands (281–361, 378–481, 749–962 MHz) extend TI's bands, so they take
their rule.

**Code Solution**
```c
// core/vp_cc1101.c
bool vp_cc1101_vco_high(uint32_t hz) {
    if(hz <= 361000000UL) return hz >= 322880000UL;
    if(hz <= 481000000UL) return hz >= 430500000UL;
    return hz >= 861000000UL;
}
// platform/vp_radio_hal.c: written only when the choice changes (hal.vco caches it; every bring-up resets it to VCO_LOW)
static bool vco_select(const FuriHalSpiBusHandle* spi, bool high) {
    const uint8_t want = high ? VCO_HIGH : VCO_LOW;
    if(hal.vco == want) return true;
    hal.vco = VCO_UNKNOWN;
    if(!vp_cc1101_spi_vco(spi, high)) return false; // FSCAL2, then TEST0 (IDLE only)
    hal.vco = want;
    return true;
}
```

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re, pathlib
c = pathlib.Path("law_enforcement_sniffer/core/vp_cc1101.c").read_text()
ok = all(s in c for s in ("return hz >= 322880000UL;", "return hz >= 430500000UL;", "return hz >= 861000000UL;"))
h = pathlib.Path("law_enforcement_sniffer/core/vp_cc1101.h").read_text()
ok = ok and all(s in h for s in ("VP_CC1101_TEST0_VCO_HIGH  0x09U", "VP_CC1101_FSCAL2_VCO_HIGH 0x2AU", "VP_CC1101_TEST0_VCO_LOW   0x0BU", "VP_CC1101_FSCAL2_VCO_LOW  0x0AU"))
print("PASS" if ok else "FAIL", "TI's VCO rule and the two register pairs")
EOF
```
In the simulator `vco_bands_internal` and `vco_bands_external` count the writes: exactly two per band change, TI's pair at every
calibration (`tunes_off_rule == 0`).

---

### Q77. The built-in texts as one block with 16-bit offsets (the image limit)
**Problem**
The image the loader copies into RAM must stay under 74,000 B. 2.0 added the VCO choice, the lock fallback, the GPS lock and the
disclaimer head; the image reached 74,355 B.

**Symptoms & Logs**
`tests/verify_fap.py`: `FAIL: the image the loader copies into RAM is 74355 B, at most 74000 B`.

**Root Cause**
The table of the built-in texts was `const char* strings[VpStrCount][2]`: 92 rows × 2 pointers × 4 B = 736 B of pointers on top of
the texts.

**Code Solution**
```c
// core/vp_lang.c: one list, expanded three times
#define VP_STRINGS(X) X(VpStrRowMode, "Mod", "Mode") /* ... 92 rows ... */
typedef struct {
#define VP_STR_FIELDS(id, ro, en) char id##_ro[sizeof(ro)]; char id##_en[sizeof(en)];
    VP_STRINGS(VP_STR_FIELDS)
} LangBlob;                                       // every text with its NUL, one after the other
static const LangBlob blob = { VP_STRINGS(VP_STR_VALUES) };
static const uint16_t offsets[VpStrCount][VP_LANGUAGE_BUILTIN] = { VP_STRINGS(VP_STR_OFFSETS) }; // 2 B per text
_Static_assert(LANG_ROWS == (int)VpStrCount, "one row of texts per VpStr");  // an id written twice is a duplicate member: an error
```
`vp_str()` returns `(const char*)&blob + offsets[id][lang]`. Together with shorter log lines and the removed English About page the
image went back under the limit.

**Verification & Debugging Loop**
```bash
grep -q "static const uint16_t offsets\[VpStrCount\]\[VP_LANGUAGE_BUILTIN\]" law_enforcement_sniffer/core/vp_lang.c && \
grep -q "_Static_assert(LANG_ROWS == (int)VpStrCount" law_enforcement_sniffer/core/vp_lang.c && echo "PASS offsets, counted rows" || echo "FAIL"
python3 -I tests/run_logic_tests.py | tail -1   # every text of both languages is read back by tests/test_lang.inc
```

---

### Q78. The disclaimer is the head of the settings list (navigation in pixels)
**Problem**
The owner wants the disclaimer right under the title, above the first row, in every language, and no longer in the accordion.

**Symptoms & Logs**
In 1.2 / early 2.0 the disclaimer was the first block of the About accordion: invisible until the accordion was opened.

**Root Cause**
The settings list is measured in pixels (`core/vp_settings_nav.c`): rows of 17 px, blocks of 9 px lines, a 51 px window. A text
above the first row needs its own place in that geometry, or the first row and the disclaimer fight for the top of the window.

**Code Solution**
```c
// core/vp_settings_nav.c
uint32_t y = (blocks != NULL) ? ((uint32_t)blocks->head * SETTINGS_LINE_H) : 0U; // the rows start under the head
// the "head stop": the highest whole-line position that still holds the first row whole (0 for a head of <= 3 lines)
g->head_top = ((need + SETTINGS_LINE_H - 1U) / SETTINGS_LINE_H) * SETTINGS_LINE_H; // need = y0 + 17 - 51, at least 0
static uint32_t nav_row_stop(const NavGeometry* g, uint32_t pos) { return (pos == 0U) ? g->head_top : g->y[pos]; }
```
The GUI thread lays the disclaimer out (`note_layout(..., VpStrDisclaimer, SETTINGS_HEAD_W)`, 118 px, at most three lines,
`cut` set when the text needs more) and publishes the count in `blocks.head`. The accordion's first stop scrolls the head away.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -1          # test_custom_settings_head: 3 and 4 lines, open accordion, wraps
# simulator: settings_head (14 languages: whole, <= 3 lines, first row whole under it, UP / DOWN / wrap), about_accordion
```

---

### Q87. The narrow-band register set, and the three points of the request that the documents contradict
**Problem**
Request B gave exact register values for 380–385 MHz and three timing rules. Each value had to be checked against the documents
the request names (SWRS061, DN022, DN505) before it went into the preset of both chips.

**Symptoms & Logs**
The request: MDMCFG4 0xF5, MDMCFG3 0x83, FSCTRL1 0x06, FSCTRL0 0x00, FREND1 0x56, FIFOTHR 0x47, TEST2 0x81, TEST1 0x35,
AGCCTRL2 / 1 / 0 0x03 / 0x40 / 0x91, MDMCFG2 0x00, PKTCTRL0 0x32, FSCAL3 0xE9, MCSM0 0x08, TEST0 / FSCAL2 per band; a
450 µs settle after SRX, a 16–18 ms dwell with samples every 200 µs, an FSCAL1 cache with a recalibration every 15 s.

**Root Cause**
The registers are consistent with the documents: 0xF5 and 0xF7 give the same 58 kHz filter (CHANBW_E = 3, CHANBW_M = 3; only
DRATE_E differs, which an RSSI-only receiver never uses), the AGC values are SmartRF's narrow-band set, FSCAL3 0xE9 enables the
charge-pump calibration. The three rules are not: DN505 puts a valid RSSI at about 1.3–2.1 ms after RX starts with a 58 kHz
filter, not 450 µs; a TETRA mobile sends one slot of four in a 56.67 ms frame, so a 16–18 ms dwell sees its burst on about one
visit in three (the 60 ms window sees every one); the firmware calibrates the internal chip in every
`furi_hal_subghz_set_frequency()` (a cache cannot skip it), and TI's fast hopping caches FSCAL3, FSCAL2 and FSCAL1 together.
The owner decided (10:13): the registers as asked, the 60 ms window, the 1 ms settle with `MIN_HITS = 2`, no cache.

**Code Solution**
```c
static const uint8_t rssi_preset[VP_CC1101_PRESET_BYTES] = {    // core/vp_cc1101.c, 23 pairs, both chips
    0x02, 0x0D, 0x0B, 0x06, 0x08, 0x32, 0x07, 0x04, 0x14, 0x00, 0x13, 0x02, 0x12, 0x00, 0x11, 0x83, 0x10, 0xF5,
    0x15, 0x47, 0x18, 0x08, 0x19, 0x16, 0x1D, 0x91, 0x1C, 0x40, 0x1B, 0x03, 0x20, 0xFB, 0x22, 0x10, 0x21, 0x56,
    0x03, 0x47, 0x2C, 0x81, 0x2D, 0x35, 0x0C, 0x00, 0x23, 0xE9, 0x00, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
```
TEST0 / FSCAL2 stay out of the preset: they follow the frequency (Q76), FSCAL1 is read after every calibration (Q79).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'EOF'
bw = lambda reg: 26e6 / (8 * (4 + ((reg >> 4) & 3)) * 2 ** (reg >> 6))
rate = lambda m4, m3: (256 + m3) * 2 ** (m4 & 15) * 26e6 / 2 ** 28
print('PASS' if abs(bw(0xF5) - bw(0xF7)) < 1 and abs(bw(0xF5) - 58035.7) < 1 else 'FAIL', 'MDMCFG4 0xF5 and 0xF7: the same %.1f kHz filter' % (bw(0xF5) / 1e3))
print('PASS' if abs(rate(0xF5, 0x83) - 1199.7) < 1 else 'FAIL', 'DRATE_E 5 with MDMCFG3 0x83: %.1f Baud (unused: RSSI only)' % rate(0xF5, 0x83))
print('PASS' if 4 * 14.167 > 56 and 18 < 56.67 / 3 + 1 else 'FAIL', 'a mobile sends one slot of four: an 18 ms dwell is shorter than the 56.67 ms frame, the 60 ms window is not')
EOF
python3 -I tests/probe_pure.py 'const uint8_t* p = vp_cc1101_rssi_preset(); int agc = 0; for(unsigned i = 0; i < VP_CC1101_PRESET_PAIRS; i++) { if(p[2U * i] == 0x1BU && p[2U * i + 1U] == 0x03U) agc++; if(p[2U * i] == 0x1CU && p[2U * i + 1U] == 0x40U) agc++; if(p[2U * i] == 0x23U && p[2U * i + 1U] == 0xE9U) agc++; } CHECK(VP_CC1101_PRESET_PAIRS == 23U && agc == 3);' && echo "PASS the narrow-band AGC and FSCAL3 are in the preset" || echo "FAIL the preset"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_cc1101_constants.py | tail -n 1
```

---

### Q88. One press of the PTT is one alert, centred on the real channel (the transmission tracker)
**Problem**
Pressing the PTT of a handset next to the Flipper produced a burst of alerts (about 20 in 3 seconds, on neighbouring channels) and the
banner sometimes named a neighbour of the channel the handset was on. The owner asked for exactly one alert per transmission,
named on the real channel, in the order TDL, TUL, PMR on the radar, and no separate data band.

**Symptoms & Logs**
```text
ALERT TETRA UL 381387500 Hz, peak -60 dBm      <- CH 56, the real channel
ALERT TETRA UL 381362500 Hz, peak -63 dBm      <- CH 55, the skirt of the 58 kHz filter
ALERT TETRA UL 381412500 Hz, peak -63 dBm      <- CH 57
... (a TDMA burst is one slot in four: every channel drops below its threshold between bursts and confirms again)
```

**Root Cause**
The detector (`core/vp_detect.c`) confirms CHANNELS. A strong handset is seen on the channels next to it (the skirt of the receive
filter, the overload of the front end), and a TETRA carrier is a TDMA burst, so each channel falls under its threshold between
two bursts and confirms again. Nothing above the detector knew that several confirmations were one transmission.

**Code Solution**
```c
// core/vp_txtrack.c (pure): one transmission per band (TETRA uplinks, PMR). A window says "above", "confirmed", "repeat" and its peak.
// New: first confirmation of an idle band; Repeat: the detector re-announced the anchor (a "Still active" line only);
// Moved: a window TX_RECENTER_DB above the centre; the end: the anchor measured quiet AND TX_HANG_MS without a window above a threshold.
// A confirmation within TX_POST_GUARD_MS of an end and TX_GUARD_HZ of its centre is the tail of the same transmission.
if(!window->confirmed || window->repeat) return VpTxNone;
// workers/vp_radio_tx.c: on VpTxNew the confirmed channel and its neighbours (+-1 TETRA channel, +-2 PMR channels) are measured
// again (a whole TDMA frame for TETRA); a neighbour becomes the centre only TX_CENTER_DB above it, past its threshold, never a muted carrier.
// Then ONE radar event, ONE "Alert" line, ONE banner / LED / vibration / siren (tx_alert).
```
The data band (384.000-385.000 MHz, its profile, lane and banner) is gone: its channels are ordinary TETRA uplinks. A held carrier is
one alert (the re-announcements only log "Still active"); a muted carrier ends its transmission (the "Carrier muted" line carries its
duration); when the mode changes, on a reset and when the worker ends, `vp_radio_tx_finish()` closes every live transmission with its
"Activity ended" line, so the totals of the session log add up.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpTxTrack t; vp_tx_reset(&t); const ChannelPick p = {.freq = 381387500UL, .kind = KindUplink, .index = 0U}; const VpTxWindow w = {.above = true, .confirmed = true, .repeat = false, .peak_dbm = -60}; const VpTxSpans sp = {.hang_ticks = TX_HANG_MS, .guard_ticks = TX_POST_GUARD_MS}; CHECK(vp_tx_window(&t, &p, &w, 100U, &sp) == VpTxNew); const VpTxWindow again = {.above = true, .confirmed = true, .repeat = true, .peak_dbm = -60}; CHECK(vp_tx_window(&t, &p, &again, 5100U, &sp) == VpTxRepeat); VpTxSession e; CHECK(vp_tx_finish(&t, VpTxLaneTetra, 6000U, &e) && !vp_tx_finish(&t, VpTxLaneTetra, 6001U, &e));' && echo "PASS: one press, one New; a re-announcement is Repeat; the end is reported once"
python3 -I tests/probe_pure.py 'CHECK(vp_tx_lane(KindUplink, 384012500UL) == VpTxLaneTetra && vp_tx_lane(KindPmr, 446093750UL) == VpTxLanePmr && vp_tx_lane(KindDownlink, 391012500UL) == VpTxLaneCount);' && echo "PASS: 384 MHz is an ordinary TETRA uplink (no data band)"
[ -z "$(grep -rIl 'DATA_BAND\|SignalData\|VpHitData' law_enforcement_sniffer)" ] && echo "PASS: no data band left in the sources"
# [manual] the whole-app proof is the simulator: SIM_SCENARIO="ptt_one_alert pmr_splatter_centre" python3 tests/run_simulation.py asan (a model of the splash of a handset, not a Flipper)
```

**Honest scope**: the de-duplication and the centring are verified against the simulator's model of a handset (`sim_rf_skirt_db_per_khz`,
a TDMA burst of one slot in four); nothing was measured on a Flipper (HARDWARE REQUIRED).

---

### Q90. Every setting is kept, and Auto Scan repeats the full calibration by itself
**Problem**
The owner asked for two things: the full calibration of BACK short, repeated by itself every 30, 60 or 90 mutes (row "Auto Scan",
Off by default), and every setting of the list kept at every change (before, only the language, the session log, the debug trace,
the GPS and the Remember Mode were).

**Symptoms & Logs**
After a restart the radar was back in Hybrid with the Auto threshold, the default sensitivity, the alerts on and the siren at Mid,
whatever had been chosen. A long walk with the radar left the noise floors of the first minutes in use for hours.

**Root Cause**
Mode, threshold, sensitivity, manual level, mute, stealth and siren volume lived only in the shared state (`VineApp`), changed from
three places (the settings rows, the radar's keys, the alert module). A setter in each place would have missed one sooner or later.

**Code Solution**
```c
// platform/vp_state.c: one place mirrors the live fields into prefs (state_lock held); the radio worker calls it once per pass,
// right before it takes the save request, so whoever changed a field needs no setter of its own.
void vp_state_sync_prefs_locked(VineApp* app);
// workers/vp_radio_worker.c: Auto Scan asks for exactly what BACK short asks for, only when the radio is quiet.
static bool worker_auto_scan_due(VineApp* app, AutoScanClock* clock, VpAutoScan period, uint32_t now);
//   due = the period passed (unsigned difference: safe across the 49.7 day tick wrap) && no transmission followed (both tracker lanes)
//         && no alert && no calibration running or asked for; a scan held back runs in the first quiet pass.
//   every calibration (BACK short, the start-up one, an automatic one) restarts the clock; another period restarts it too.
// core/vp_prefs.c: twelve keys; remember_mode is retired (read and dropped), saved_mode is read as mode, a number out of its range
// (sensitivity 0..17, manual_dbm -90..-60) or an unknown word is skipped and counted.
```
Reset Settings takes the mirrors to the defaults before it queues the deletion, so no write follows it. Stealth is applied again at
the start (the backlight goes dark with the notification service). The row is the second of the 22 (the old Remember Mode slot).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "VPS1\nmode=pmr\nthreshold=manual\nsensitivity=3\nmanual_dbm=-85\nmute=on\nstealth=on\nsiren=low\nauto_scan=60\nremember_mode=off\nsensitivity=99\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.accepted == 9U && r.skipped == 1U && p.mode == ModePmr && p.threshold_mode == ThresholdManual && p.sensitivity == 3U && p.manual_dbm == -85 && p.muted && p.stealth && p.siren_level == SirenLow && p.auto_scan == AutoScan60 && vp_auto_scan_period_ms(p.auto_scan) == 3600000U);' && echo "PASS: every key is read, remember_mode is dropped, a value out of its range is skipped"
python3 -I tests/check_source_contracts.py | grep -c "Auto Scan waits for a quiet radio"
```
**Honest scope**: the clock is tested in the simulator by moving the tick forward (`auto_scan`), the persistence by restarting the
app in it (`settings_persist`); the deferral while a transmission or an alert is on is covered by a source contract, not by a run
(a tick jump also ends the transmission it should wait for). HARDWARE REQUIRED for the real 30 / 60 / 90 mutes.

---

### Q91. The custom melody: a .csv of tones on the card plays instead of the built-in siren
**Problem**
The owner wanted his own siren sound without bringing back the removed WAV player: a melody written as a table (frequency, end
frequency, duration, volume) in a .csv on the card, chosen in Settings next to Siren Volume (rows "Custom" On / Off and "Custom
File"), kept in settings.cfg, and obeying every rule the built-in siren obeys (mute, stealth, the volume, a busy speaker, safe mode).

**Symptoms & Logs**
Before: the speaker could only play the whoops of `core/vp_siren.c`; `sound_mode`, `wav_path` and the `custom*` keys of older files
were dropped on purpose. A file the owner writes by hand is untrusted input: a BOM, a CRLF, a stray blank, a decimal point,
a 50 kHz tone, an hour-long step or a missing header must never reach the timer service, which has a 1 KB stack and may not wait,
log or touch the card.

**Root Cause**
There was no data path from the card to the speaker: the frame of a moment was a pure function of time with no table behind it, and
the sound session had no object it could own while the main thread replaces it.

**Code Solution**
```c
// core/vp_melody.c (pure, host tested): a strict grammar, a fixed table, the frame of a moment by halves (no walk through history).
VpMelodyParse vp_melody_parse(const char* text, size_t len, VpMelody* out); // MelodyOk or the error and its line; on an error steps = 0
bool vp_melody_frame(const VpMelody* m, uint32_t t_ms, SirenLevel level, bool preview, SirenFrame* out);
//   limits: 2048 B file, 96 steps, 100..5000 Hz (the speaker HAL: 128 kHz / f into a 16-bit autoreload), 10..5000 ms in whole
//   10 ms frames, volume 0..100 % of Siren Volume, repeat_count 1..10, pause_between_cycles_ms 0..5000, the whole sound <= 10 s.
// platform/vp_melody_store.c (main thread only): sounds/ made at the start, the example written only into a folder without any .csv
// (FSOM_CREATE_NEW: never over a file), one pass over the folder per key (no list in RAM), the file read into a heap buffer after
// vp_heap_allows(), parsed into a new block, published with vp_sound_set_melody() or dropped (one log line says why).
// platform/vp_sound.c: a session takes `session_melody` at its start (Custom On and a valid melody) and never changes it; a new melody
// waits in melody_next until the tick has reaped the session (furi_timer_stop + furi_timer_flush), then the old block is freed.
```
settings.cfg gains `sound_type=builtin|custom` and `custom_file=<base name>`; a path, `..` or another extension is a skipped line, a
file without the keys loads as builtin. Reset Settings goes back to builtin and leaves every .csv on the card.
The Custom File row is a browser: LEFT / RIGHT SHOW a file (`VpMelodyChoice.name`) and play it at once from a second slot of the
sound (`VpMelodySlotAudition`, one cycle, Custom On or Off) or, for an invalid file, `VpSoundError` (400 Hz, 90 - 70 - 90 ms); OK makes
the shown file the one in USE (`active`, custom_file, Custom On) or gives the error beep. A browsing key sets the session's `cut` flag
(the sound of the key before fades out) and replaces whatever of the settings waited; a siren is never cut and never dropped.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'VpMelody m; const char* f = "# repeat_count=2\r\n" MELODY_HEADER "\r\n1500,1900,180,85\r\n0,0,100,0\r\n"; const VpMelodyParse r = vp_melody_parse(f, strlen(f), &m); SirenFrame fr; CHECK(r.error == MelodyOk && m.steps == 2U && m.total_ms == 560U && vp_melody_frame(&m, 0U, SirenHigh, false, &fr) && fr.freq_hz == 1500U && fr.volume_permille == 850U); const char* g = MELODY_HEADER "\n1500,1900,5005,85\n"; CHECK(vp_melody_parse(g, strlen(g), &m).error == MelodyErrDuration && m.steps == 0U);' && echo "PASS: CRLF and a directive read, a single step longer than 5 s refused, nothing kept"
python3 -I tests/check_source_contracts.py | grep -c "the custom melody: heap asked before both blocks"
```
**Honest scope**: the grammar, the limits and the frames are host tests (`tests/test_melody.inc`, ASan + UBSan); the folder, the
example, LEFT / RIGHT, settings.cfg, the preview, the alert, mute, Custom Off, a broken file, a removed file and Reset Settings run in
the simulator (`melody_example_fallback`, `melody_custom`, `melody_missing`, also the release step `custom_sound`): the audition, the
error beep on a bad file, OK on a bad file, leaving the row, OK and the confirmation, browsing with Custom Off. The owner's file
`docs_2_1/melodii_politie/sound_of_da_police.csv` is a host test (29 steps, 2 x 2580 ms + 260 ms). HARDWARE
REQUIRED: the sound itself on the piezo (above about 2.5 kHz the HAL clips loud levels, as it does for the built-in siren).

---

### Q92. A settings.cfg edited by hand was ignored at the start
**Problem**
The owner edited settings.cfg on his phone (a few notes, `mode=TETRA`, `mute=ON`) and the app started with every default, as if the
file were not there; when it saved, it wrote the file back without his lines.

**Symptoms & Logs**
`settings.cfg: 0 accepted, 0 skipped (no VPS1 line: ignored)` or `settings.cfg has an unusable size` in the log of the firmware; the
Settings rows show the defaults; the file on the card is overwritten by the next change with fourteen bare keys.

**Root Cause**
Three causes, each enough alone. (1) `PREFS_FILE_MAX` was 640 B and `storage_read_whole()` refused a larger file WHOLE: a few comment
lines pushed an edited file over it. (2) Editors on Android and Windows write a UTF-8 byte order mark: the first line read `\xEF\xBB\xBFVPS1`,
the magic line was not recognised, and a file without it gave the defaults. (3) The parser compared words byte for byte: `ON`, `Auto`,
`TETRA` and a value followed by `# note` were skipped lines.

**Code Solution**
```c
// platform/vp_storage.c: up to PREFS_FILE_MAX (4096 B) is read; a larger file up to its last whole line, never refused whole
static size_t storage_read_head(Storage* storage, const char* path, char* buffer, size_t cap);
// core/vp_prefs.c vp_prefs_parse(): a BOM skipped; "#" ends the value (no valid value holds one); keys and words in any case (equals()
// lowers the text); the language and the mode matched on a lower-case copy; VPS1 anywhere, in any case; the file is a settings file
// when VPS1 is in it OR one line was understood (header_ok), so a file whose magic line was deleted by hand is still read.
// core/vp_prefs.c vp_prefs_format(): every key, each under a comment with its valid values (PrefsWriter refuses an image that does not
// fit, never cuts it); written as before through settings.cfg.tmp + sync + rename.
```

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py 'VpPrefs p; const char* f = "\xEF\xBB\xBFLanguage = RO # ro\r\nMODE=TETRA\r\nmute=ON\r\n"; const VpPrefsParse r = vp_prefs_parse(f, strlen(f), &p); CHECK(r.header_ok && r.accepted == 3U && p.language == VpLanguageRo && p.mode == ModeMonitorUl && p.muted);' && echo "PASS: a BOM, CRLF, capitals, a comment after a value, no magic line"
MOMENTUM_DIR=$MOM SIM_SCENARIO=prefs_hand_edit python3 tests/run_simulation.py asan   # a 1.6 KB file from a phone, read at the start
```
**Honest scope**: host tests and the simulator; the FAT driver of the Flipper and the editors of the owner's phone are not modelled
beyond their bytes (HARDWARE REQUIRED: one edit on the real card).

---

### Q93. Hundreds of melodies in folders, Clear Reports, the report for an AI, the restart of Reset Settings
**Problem**
Four requests of the owner (2026-12-08): browse sounds/ by folders (13+ folders, 250-500 files) without a flat list; delete the
reports from the settings; a report that an AI can read in the user's language, without the name of the app and of the API, and no
report for a quiet session; Reset Settings that really starts the app again.

**Symptoms & Logs**
Before: the Custom File row walked every file of one flat folder; a report was created at the start of every session (an empty one for
a session without any alert); its first row named "Law Enforcement Sniffer 2.0.0..., Momentum API 87.1"; Reset Settings put the values
back in place and left the app running.

**Root Cause**
The browser knew one folder and base names only (`custom_file` could not name a melody in a folder); the log opened its file with its
first line; Reset had no way to free the heap and run the start-up again from inside the app.

**Code Solution**
```c
// platform/vp_melody_store.c: one folder at a time, ".." < folders < files, by the bytes of the names; one pass per key into a heap
// block of that key (Work), nothing kept: the RAM does not grow with the files. custom_file = a path relative to sounds/
// (vp_melody_path_ok: <= 3 folders, no "..", no leading "/"); VineApp.melody_dir / melody_active outside the copy of the rows.
// platform/vp_csvlog_file.c: armed by the first alert (vp_csvlog_file_arm), before it the lines wait; line 1 CSVLOG_AI_NOTE, line 2
// the English header; vp_csvlog_reports_clear(): one report per pass with the folder closed, stops on a file the card keeps.
// law_enforcement_sniffer.c: restart = vp_state_restart_requested(app) before vp_app_free(); then vp_app_relaunch():
//   vp_storage_remove_prefs(); loader_get_application_launch_path(loader, path); loader_enqueue_launch(loader, path, NULL, ...);
```

**Verification & Debugging Loop**
```bash
MOMENTUM_DIR=$MOM SIM_SCENARIO=melody_folders,clear_reports,reset_settings,auto_calibration,csvlog_session python3 tests/run_simulation.py asan
python3 -I tests/check_source_contracts.py | grep -E "2.2: (Reset Settings ends|Clear Reports deletes|the report is created)"
python3 tests/check_stack_frames.py   # the paths of 96 B live on the heap block of a key, not on the stacks of the settings view
```
**Honest scope**: the loader's queue is modelled in the simulator (the request and its path are checked; the real relaunch is
HARDWARE REQUIRED); a folder pass on a card with 500 files is real-time in the simulator but its duration on the Flipper's SD bus is
not measured (HARDWARE REQUIRED).

---

### Q94. The Police Sound Pack (422 melodies) was refused by the parser
**Problem**
The owner's pack of 422 .csv melodies had to work with the whole project. The first run of the app's own parser and path rules over
the pack accepted 295 files and refused 127.

**Symptoms & Logs**
`check` program over every file (`vp_melody_path_ok` + `vp_melody_parse`): `MelodyErrDirective` for `# category=siren`-style lines,
`MelodyErrDuration` for times such as 55 and 225 ms, `MelodyErrSteps` for Morse phrases of up to 89 steps (the table held 64),
`MelodyErrTooLong` for a repeat_count whose cycles pass 10 s; 8 file names and 1 folder name longer than 31 characters.

**Root Cause**
The 2.1 grammar was written for the files the app itself wrote: every unknown directive was an error, a time had to be a multiple of
the 10 ms frame, the step table was sized for sirens, and the repeat count was all-or-nothing. A real pack, written by hand, breaks
each rule in a way that does not change the sound the author meant.

**Code Solution**
```c
// core/vp_melody.c
static uint32_t frames_rounded(uint32_t ms) { return ((ms + (SIREN_FRAME_MS / 2U)) / SIREN_FRAME_MS) * SIREN_FRAME_MS; }
// parse_directive: only repeat_count and pause_between_cycles_ms are directives, any other "# word=value" is a comment
// parse_row: duration = frames_rounded(field[2]) (55 -> 60), still refused when < 10 ms or > 5000 ms after rounding
// vp_melody_parse: while(total > MELODY_TOTAL_MAX_MS && repeat > 1) repeat--;   one cycle > 10 s: MelodyErrTooLong
// core/vp_melody.h: MELODY_STEPS_MAX 96 (2048 B file limit unchanged)
```

**Verification & Debugging Loop**
```bash
python3 tests/check_melody_files.py     # PASS: all 441 melody files are accepted by the app's parser (422 of the pack)
MOMENTUM_DIR=$MOM SIM_PACK_DIR=$PWD/docs_2_1/Police_Sound_Pack_Complet SIM_SCENARIO=melody_pack,melody_custom python3 tests/run_simulation.py asan
python3 tests/run_logic_tests.py         # the new parser cases of tests/test_melody.inc
```
**Honest scope**: the sound of the pack on the Flipper's piezo was not heard (HARDWARE REQUIRED); 15 files get fewer repeats than
written, because the whole sound is limited to 10 s. A directive spelled wrongly in a file (`# repeat_cout=3`) is now only a comment:
the file is accepted and the repeat is not applied (the log does not say so).

---

### Q95. .fmf (Flipper Music Format) melodies next to the .csv
**Problem**
The owner asked for the Flipper Music Format, the file of the firmware's Music Player, as a second kind of melody. The siren's sound is
a pure function of a table of steps (frequency, duration, volume); a note list had to become that table without a second player.

**Symptoms & Logs**
`Melody song.fmf: bad or missing header (line 0)`, `... frequency out of range (line N)`, `... duration out of range (line N)` (one note
or pause over 5 s) in the firmware log (one line per refused file; the two low beeps in the app). A song longer than the limits is not
refused: `Melody song.fmf: 20 steps, 10000 ms` and `Melody song.fmf: the song is cut after 20 notes`.

**Root Cause**
Nothing to repair: a new input format. The decisions that follow from the speaker and the alert: one note = one step (the same table and
frame function as a .csv, so the preview, the audition and the alert needed no change); the firmware's float maths (powf, ticks)
replaced by 32-bit integers (a table of the 12 notes of octave 4 in 1/100 Hz, shifted by the octave; a length in 1/100 ms, +50 % per
dot as the firmware does; no 64-bit division, so libgcc's __aeabi_uldivmod is not linked); the piezo and the HAL's clip decide the
100..5000 Hz window; the firmware restarts its speaker between notes, so two equal notes get one 10 ms frame of silence taken from the
first. A song is a different thing from a siren table: the Momentum songs run to 18 s and more, so the limits (10 s, 96 steps, 2048 B)
cut it where it stops fitting instead of refusing it (the first version refused it: audit finding A1).

**Code Solution**
```c
// core/vp_melody_fmf.c
VpMelodyParse vp_melody_parse_fmf(const char* text, size_t len, bool truncated, VpMelody* out); // the same VpMelody as vp_melody_parse
// note_hz(): c4_centi[12] = {26163, 27718, ... 49388}; octave >= 4: << (octave - 4), below: rounded >> (4 - octave)
// add_note(): centi = 24000000UL / (bpm * length); per dot centi += centi / 2; rounded to SIREN_FRAME_MS, at least one frame
//   room check BEFORE writing: cycle + duration > MELODY_TOTAL_MAX_MS or steps + (gap ? 2 : 1) > MELODY_STEPS_MAX -> build->full = true
// vp_melody_parse_fmf(): cut = full || part; when cut: repeat = 1 and parse.cut_at = notes kept (the notes after it are not read)
// core/vp_melody.c: vp_melody_name_ok() accepts ".csv" and ".fmf"; vp_melody_name_is_fmf()
// platform/vp_melody_store.c melody_read(): a .fmf over 2048 B is read in part (in_part), a .csv over 2048 B is refused
```

**Verification & Debugging Loop**
```bash
# [manual]
python3 tests/run_logic_tests.py        # tests/test_fmf.inc: A4 = 440 Hz, C6 = 1047 Hz, 4A.. = 1130 ms, cut cases, partial reads, refusals
python3 tests/check_melody_files.py     # the .fmf of docs_2_1/fmf_exemple/ with the parser the app uses
MOMENTUM_DIR=$MOM SIM_SCENARIO=melody_fmf python3 tests/run_simulation.py asan
python3 tests/verify_fap.py <fap>       # image size against the 74,000 B limit (a WARN under 2,000 B of headroom)
MUT_ONLY=fmf- python3 tests/run_mutation_controls.py fast   # 4 rows: dot x2, no silence between equal notes, name not valid, long song refused
```
**Honest scope**: the notes were not heard on a real Flipper (HARDWARE REQUIRED); a single note over 5 s is refused (a step lasts at most
5000 ms); with 96 steps the melody block is about 970 B of heap, not measured on a Flipper.

---

### Q97. Three short OK switch Stealth, and a strong PMR446 transmission ends with a roger beep
**Problem**
Two requests of the owner: (1) three quick OK presses on the radar must switch Stealth without disturbing the mute (OK short) or the
Settings (OK long); (2) a strong PMR446 transmission must be announced by the walkie-talkie "roger beep" (1000 Hz 55 ms, 25 ms silence,
1500 Hz 85 ms), built in, played also with a custom melody, and silent with mute, stealth and the siren volume Off.

**Symptoms & Logs**
Before: OK short only toggled the mute; the siren was TETRA only (`ALERT PMR ...` had LED + vibration and no sound). After, in the serial
log: `Stealth ON` after three presses; `ALERT PMR 446.056250 Hz, peak -65 dBm, ROGER` for a strong PMR peak.

**Root Cause**
Nothing was missing in the structure: the radar key table already separated press types, and the alert decision (`tx_alert`) already
had the full-style / volume-Off / extreme-peak rule for the siren, which was fenced off for PMR by `(pick->kind != KindPmr)`.

**Code Solution**
- `core/vp_keys.c`: `vp_ok_taps_step()` counts short OK in a row (state `VpOkTaps` in the app, under `state_lock`), window
  `OK_TRIPLE_WINDOW_MS` (400 ms) between presses, tick arithmetic wrap-safe; a long OK or another key ends the row. On the third press it
  returns the mute as it was before the first; `ui/vp_view_radar.c` sets it and runs the Stealth action instead of the mute toggle.
- Stealth is saved by the radio worker (`vp_state_sync_prefs_locked` -> `vp_storage_save_prefs`), as every other choice: the key handler
  never writes the card.
- `core/vp_siren.c`: `vp_roger_beep_frame()`; `platform/vp_sound.c`: `VpSoundRoger`, an alert-class sound (mute and volume Off silence it, stealth
  always), 5 ms frame, never replaced by the custom melody; `workers/vp_radio_tx.c`: the fence for PMR is gone, `platform/vp_alert.c`
  requests the sound for a PMR alert with the full style.

**Verification & Debugging Loop**
```bash
# [manual] about 10 minutes: the logic tests, nine simulator scenarios and the mutation rows
python3 tests/run_logic_tests.py        # vp_ok_taps_step (gaps, long OK, other keys, tick wrap), vp_roger_beep_frame (edges 55 / 80 / 165 ms)
MOMENTUM_DIR=$MOM SIM_SCENARIO=ok_triple_stealth,ok_triple_long,roger_pmr,roger_hybrid,roger_custom,roger_below,roger_muted,roger_stealth,roger_off python3 tests/run_simulation.py asan
MUT_ONLY=roger python3 tests/run_mutation_controls.py fast   # and MUT_ONLY=ok-triple
```
A first mutation of the restore of the mute ("the third press leaves the mute toggled once more") turned out to be an equivalent mutant: the
first two presses already toggled it twice, so the stored value equals the live one; the restore only matters if something else changes the
mute inside the 400 ms. The row that matters removes the Stealth action of the third press (caught by `ok_triple_stealth`).

Runnable check of the wiring (a few seconds, no build): the three-tap function and the Roger Beep frame exist and the radar view feeds the taps.
```bash
set -o pipefail
python3 -I - <<'PYEND'
from pathlib import Path
app = Path('law_enforcement_sniffer')
def has(rel, text): return text in (app / rel).read_text(encoding='utf-8')
for rel, text, what in (('core/vp_keys.c', 'vp_ok_taps_step', 'the triple-OK step is in core/vp_keys.c'),
                        ('core/vp_siren.c', 'vp_roger_beep_frame', 'the Roger Beep frame is in core/vp_siren.c'),
                        ('platform/vp_sound.c', 'vp_roger_beep_frame', 'the sound timer renders the Roger Beep')):
    print('PASS' if has(rel, text) else 'FAIL', what)
PYEND
```

---

### Q98. Back swapped (short = recalibration, long = leave) and the double beep of leaving the app
**Problem**
Two requests of the owner: (1) swap the Back key of the radar: short = the full recalibration, long = leave the app (until 2.2 it was the
other way round); (2) leaving with Back long must end with a short double beep.

**Symptoms & Logs**
Before: Back short left the app at once; Back long started the calibration (`Calibration (full) started`). After: Back short logs
`Calibration (full) started`, a second short press while it runs does nothing, Back long leaves also in the middle of a run. A silent exit
before the change; after it the speaker log of the simulator shows acquire, 1800 Hz start, stop, 1800 Hz start, stop, release.

**Root Cause**
No structural problem: the rule "which press is navigation" lives in one pure table (`vp_radar_key`, Q45); the dispatcher navigates on every
unconsumed Back (short or long), so the swap is: Short consumed (action unless busy), Long not consumed. The exit had no sound because
`sound_read_live` silences every sound once `app_running` is false and the sound timer is gone after `vp_sound_deinit`.

**Code Solution**
- `core/vp_keys.c`: Back short -> `RadarActionCalibrateFull` when not busy, consumed; Back long / Press / Release not consumed.
- `core/vp_siren.c`: `vp_exit_beep_frame()` (1800 Hz, 40 ms on, 40 ms off, 40 ms on, volume of the siren level, false from 120 ms);
  `platform/vp_sound.c`: `vp_sound_exit_beep(quiet, level)` plays it blocking on the main thread, after the sound timer is freed, and
  `app/vp_app.c vp_app_free` calls it with `quiet = stealth || muted` read before the workers stop. Not played at volume Off, in the safe
  mode of the siren, or when the speaker is held by another app.

**Verification & Debugging Loop**
```bash
# [manual] about 10 minutes: the logic tests, the simulator scenarios of the keys and of the exit, the mutation rows
python3 tests/run_logic_tests.py        # test_keys (the new table), test_exit_beep (edges 40 / 80 / 120 ms)
MOMENTUM_DIR=$MOM SIM_SCENARIO=back_keys,full_calibration,quit_in_calibration,exit_beep,exit_beep_muted,exit_beep_stealth,exit_beep_off python3 tests/run_simulation.py asan
MUT_ONLY=back- python3 tests/run_mutation_controls.py logic   # and MUT_ONLY=exit-beep
```
If Back short leaves the app, the table returned `consumed = false` for it; if the exit is silent with sound on, `quiet` was read after the
state was cleared, or the speaker was held (`sim_speaker_unavailable` models it).

Runnable check of the contract (a few seconds, no build): the Back table and the exit beep call.
```bash
set -o pipefail
python3 -I - <<'PYEND'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer')
keys = (app / 'core/vp_keys.c').read_text(encoding='utf-8')
branch = keys[keys.index('if(key == VpKeyBack)'):]
branch = branch[:branch.index('return result;')]
print('PASS' if 'RadarActionCalibrateFull' in branch and 'VpPressLong' in branch and 'consumed = false' in branch else 'FAIL', 'Back short recalibrates, Back long is left unconsumed')
appc = (app / 'app/vp_app.c').read_text(encoding='utf-8')
print('PASS' if re.search(r'vp_sound_deinit\(app\);.*?vp_sound_exit_beep\(', appc, flags=re.S) else 'FAIL', 'vp_app_free plays the exit beep after the sound timer is freed')
PYEND
```

---

### Q99. RAM audit: 1,464 B of heap back without touching the radio
**Problem**
The owner asked for more free RAM. The image (.text + .rodata, copied into RAM by the loader) had 1,045 B left under its 74,000 B limit;
the heap the app holds for the whole run is its block `VineApp`, allocated once in `vp_app_alloc`.

**Symptoms & Logs**
`arm-none-eabi-gdb -batch -ex "p sizeof(VineApp)" law_enforcement_sniffer_d.elf` gave 5612; `ptype /o VineApp` showed the big members:
`DetectState uplink_detect[200]` 3,200 B, `FrequencyList freq_list` 804 B, `FreqWatchdog watchdog` 516 B, `DetectState pmr_detect[16]` 256 B.

**Root Cause**
Two representations were wider than their content. An uplink is always a channel of the 200-channel grid (vp_frequency_list_add
admits nothing else), so its frequency carries 8 bits of information in 32. `DetectState` had 3 bytes of padding after `active` and
one after `steady_dbm`. And the uplink save borrowed the 4 KB read buffer although what it writes is at most 2,073 B.

**Code Solution**
- `FrequencyList.uplink` is `uint8_t[MAX_FREQUENCIES]` (grid indices); `vp_frequency_list_at(list, i)` = `vp_channel_frequency(KindUplink,
  index)`; `_Static_assert(CHANNEL_COUNT <= 256)`. The scheduler and the file formatter read through it; `uplink.cfg` keeps Hz.
- `DetectState`: `last_alert_tick`, `steady_since`, then `confirm`, `active : 1`, `baseline_set : 1`, `baseline_dbm`, `steady_dbm`;
  `_Static_assert(sizeof(DetectState) == 12U)`. Only the radio worker writes it, so the shared byte of the two flags has one writer.
- `CONFIG_TEXT_MAX` = 80 + 200 x 10 for the save; `CONFIG_BUFFER_SIZE` (4 KB) stays for reading.
Result: `sizeof(VineApp)` 4148, image 72,787 B (it fell by 168 B: byte loads and fewer padding stores).
- Research (Flipper developer docs, "FAP" and "Apps Assets folder"; firmware `scripts/fbt_tools/fbt_extapps.py`): the `.fapassets`
  section is added with the flags `contents,noload,readonly,data`, so the loader never copies it into RAM; the firmware unpacks it to
  `/ext/apps_assets/<appid>` when the app starts and its signature changed. The two long texts the app only WRITES to the card went
  there: `assets/report/note.txt` (line 1 of a report, `CSVLOG_AI_NOTE` byte for byte, checked by the logic tests) and
  `assets/sounds/custom_melody.csv` (the example melody). `vp_asset_copy()` (platform/vp_datadir.c) copies an asset into an open file in
  128-byte steps; a missing asset gives a report without its note and no example, logged once. `application.fam` gets
  `sources=["*.c", "!assets"]`: the default mask `*.c*` matched `custom_melody.csv` and the linker read it as a script.
  Image 71,143 B (-1,644 B).

Not changed, and why: the radio worker's stack (4,096 B; the static chain measures 1,728 B but the firmware's log and storage calls are
outside the measurement, so 3 KB needs the stack marks S00 .. S12 of a real run first: **HARDWARE REQUIRED**); `FreqWatchdogEntry`
(16 B x 32: packing the mute flag into the frequency would save 128 B for a less readable table).

**Verification & Debugging Loop**
```bash
# [manual] about 5 minutes: the logic tests and the mutation rows of the three changes
python3 tests/run_logic_tests.py
MUT_ONLY=uplink-index-shifted python3 tests/run_mutation_controls.py logic   # and MUT_ONLY=config-text-max-short
```
If a TETRA alert names the wrong uplink, read `vp_frequency_list_at`; if a full list is no longer saved, `CONFIG_TEXT_MAX` became smaller
than the comment line + `VPL3` + 200 lines of 10 bytes.

Runnable check of the assets and of the packed state (a few seconds, no build).
```bash
set -o pipefail
python3 -I - <<'PYEND'
from pathlib import Path
app = Path('law_enforcement_sniffer')
fam = (app / 'application.fam').read_text(encoding='utf-8')
print('PASS' if 'sources=["*.c", "!assets"]' in fam and 'fap_file_assets="assets"' in fam else 'FAIL', 'application.fam: assets are packed, and kept out of the sources')
for rel in ('assets/report/note.txt', 'assets/sounds/custom_melody.csv'):
    print('PASS' if (app / rel).is_file() and (app / rel).stat().st_size > 0 else 'FAIL', rel + ' is shipped')
detect = (app / 'core/vp_detect.h').read_text(encoding='utf-8')
print('PASS' if 'sizeof(DetectState) == 12U' in detect.replace(' ', ' ') or 'sizeof(DetectState)==12U' in detect.replace(' ', '') else 'FAIL', 'DetectState is held at 12 bytes by a static assert')
PYEND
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
grep -q "VpAlertPause alert_pause\[VpTxLaneCount\];" law_enforcement_sniffer/platform/vp_state.h && echo "PASS one set of pauses per band" || echo "FAIL the pauses"
SIM_SCENARIO=bands_apart MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |checks" | tail -n 3
```

---

### Q102. A short press was missed although its channel was on the list
**Problem**
A handset keyed for one second next to the Flipper raised no alert about half of the time.

**Symptoms & Logs**
Nothing in the log: no window saw the channel. A list of 34 uplinks has 31 side by side, as base stations use blocks of channels.

**Root Cause**
The 58 kHz filter hears a strong handset on the channels beside its own, so each press has three chances to be seen. The scan visited the list in
order: the three channels were measured one after the other within 200 ms, then not again for a whole tour of 2 s. Three looks at the same moment
are one look.

**Code Solution**
```c
// core/vp_channels.h: a tour takes three passes over the list, each over the channels of one residue of the grid index;
// the PMR channels are taken in steps of 5
#define UPLINK_PASSES 3U
#define PMR_STRIDE    5U
```
Every channel still gets one window per tour, so a tour takes as long as before. By calculation, for that list and a handset heard on the channels
beside its own, a press of 1 s is caught always instead of 44 % of the time in TETRA mode and 94 % instead of 38 % in HYBRID; the longest time without
a look falls from 2.00 to 0.81 s and from 2.27 to 0.92 s. A weak handset, heard on one channel only, gains nothing and loses nothing.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'FrequencyList l; vp_frequency_list_clear(&l); for(uint32_t i = 0; i < 30U; i++) CHECK(vp_frequency_list_add(&l, UPLINK_MIN + (40U + i) * DOWNLINK_STEP)); Scheduler s; memset(&s, 0, sizeof s); uint32_t seen[30] = {0}; uint32_t last = 0; for(uint32_t n = 0; n < 30U; n++) { ChannelPick p; CHECK(vp_scheduler_next(&s, ModeMonitorUl, &l, &p)); seen[p.index]++; if(n > 0U) CHECK(p.freq > last + DOWNLINK_STEP || p.freq + DOWNLINK_STEP < last); last = p.freq; } for(uint32_t i = 0; i < 30U; i++) CHECK(seen[i] == 1U);' && echo "PASS: one window per channel and tour, never two neighbours in a row"
```

---

### Q103. The alert came half a second after the handset
**Problem**
Between the moment a transmission was confirmed and its light and sound there was a wait that grew with a slow card.

**Symptoms & Logs**
In the simulator, a one-channel list: 463 ms from the carrier to the alert. With a card that takes a second per write: more than 4 s.

**Root Cause**
Before the alert, the app looks for the real channel among the neighbours (Q88). It measured the confirmed channel again although its window had
just been taken, and every neighbour twice, to be sure not to miss the burst of a handset (one slot in four of a 57 ms frame). A window as long as the
frame cannot miss it. Then the "Alert" line went to the session log first, and a full buffer means a write.

**Code Solution**
```c
// workers/vp_radio_tx.c: a second look only when another thread held the window up and a quarter of its samples is missing
if(w.tuned && ((4U * w.samples) < (3U * full)) && !vp_window_above(w.peak_dbm, w.hits, high)) { ... }
// the banner, the lights and the sound first, the line of the log last
tx_alert(app, &center, peak, furi_get_tick());
const bool logged = vp_radio_log_alert(&app->session_log, &center, true, peak, high);
```
Measured in the simulator after the change: 285 ms, and 296 ms with the slow card. A melody the owner is listening to in the settings no longer delays the
siren either: it is cut, and the siren follows within about 0.15 s.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = open('law_enforcement_sniffer/workers/vp_radio_tx.c', encoding='utf-8').read()
f = c[c.index('void vp_radio_tx_window('):]
print('PASS' if f.index('tx_alert(app, &center') < f.index('vp_radio_log_alert(&app->session_log, &center, true') else 'FAIL', 'the alert comes before the line of the log')
EOF
SIM_SCENARIO=alert_latency,alert_before_card MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |  \. |checks" | tail -n 6
```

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
    return result;
}
```
1,335 tunes in the same 1.5 s, and the keys work.

**Verification & Debugging Loop**
```bash
SIM_SCENARIO=no_lock_leaves_time MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |  \. |checks" | tail -n 4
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
SIM_SCENARIO=closed_from_outside MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |checks" | tail -n 3
```

---

### Q106. Work nobody saw: look-ups on the card, a second pass over the folder, a radar copied behind the settings
**Problem**
The app worked, but did a good part of its work twice or for nothing. On a Flipper that is battery, and time the radio waits.

**Symptoms & Logs**
Counted in the simulator, before and after: seven `mkdir` calls for one changed setting, one alert and one report write, now none; two passes over the
folder for each key on "Custom File", now one; 150 locks per second on an idle radar, now 89; the GPS thread woken for each of 960 bytes a second, now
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
SIM_SCENARIO=card_lookups,melody_one_pass,only_the_shown_screen MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |  \. |checks" | tail -n 8
```

---

## Threads, memory, radio and sound

### Q11. Nothing was ever detected (one shared filter for every channel)
**Problem**
The scan never finds a carrier and monitor mode never alerts, although a strong site is nearby.

**Symptoms & Logs**
No crash, no log line: the list stayed empty while a strong TETRA site was next to the device and monitor
mode never alerted.

**Root Cause**
0.1.0 - 0.3.2 fed the window maximum of **every** channel into one exponential filter
(`ema = 0.85*ema + 0.15*max_rssi`) and compared that single value with the threshold. Each channel is visited
once per sweep (200 hops), so a carrier on one channel moves the filter by 15% of the excess for one window
and it has decayed again before the next visit. Simulation (noise -105 dBm, threshold -80 dBm, 8-sample
window maximum, one carrier):

| Mode | Carrier | Detections | Highest filter value |
|---|---|---|---|
| SCAN, 200 channels | -60 / -50 / -40 / -30 dBm | 0 / 0 / 0 / 0 | -96.7 / -95.2 / -93.7 / -92.2 dBm |
| MONITOR, 3 uplinks | -60 / -50 dBm | 0 / 0 | -86.3 / -82.4 dBm |
| MONITOR, 3 uplinks | -40 / -30 dBm | 43 / 88 | -78.6 / -74.6 dBm |

**Code Solution**
The decision is made per channel inside one time window. `vp_radio_measure()` returns the peak and the number of
samples above the threshold; a window counts as "above" only with `hits >= MIN_HITS` (2, which rejects one noise
spike) and a peak over the threshold. Every channel then has its own small state machine (`DetectState`):
```c
bool vp_window_above(int32_t peak_dbm, uint32_t hits, int32_t high_dbm) {
    return (hits >= MIN_HITS) && (peak_dbm > high_dbm);
}
// per channel: hysteresis 3 dB + DETECT_CONFIRM (3) consecutive windows for an uplink / PMR alert,
// DISCOVER_CONFIRM (2) for a downlink; a latched channel is released below threshold - 3 dB.
DetectEvent vp_detect_update(DetectState* state, bool above, bool below_low, uint8_t need,
                                 uint32_t now, uint32_t realert_ticks);
```
Simulation of the per-window rule, 2000 windows per level: carriers at -78 / -70 / -60 dBm detected 100%; -85 /
-95 dBm (below the threshold) 0%; noise only: 0 false detections in 20 000 windows.

**Verification & Debugging Loop**
```bash
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'smoothed_rssi\|0\.85f')" = 0 ] && echo "PASS no shared filter" || echo "FAIL shared filter present"
python3 -I tests/probe_pure.py '
CHECK(vp_window_above(-79, 2, -80) && !vp_window_above(-79, 1, -80) && !vp_window_above(-80, 5, -80));
DetectState s; memset(&s, 0, sizeof s);
CHECK(vp_detect_update(&s, true, false, 3, 100, 5000) == DetectNone);     /* 1st window above */
CHECK(vp_detect_update(&s, true, false, 3, 160, 5000) == DetectNone);     /* 2nd */
CHECK(vp_detect_update(&s, true, false, 3, 220, 5000) == DetectAlert);    /* 3rd: alert, latched */
CHECK(vp_detect_update(&s, true, false, 3, 280, 5000) == DetectNone);     /* still on: no repeat inside 5 s */
CHECK(vp_detect_update(&s, false, false, 3, 340, 5000) == DetectNone && s.active);   /* hysteresis band keeps the latch */
CHECK(vp_detect_update(&s, false, true, 3, 400, 5000) == DetectRelease && !s.active);
CHECK(vp_detect_update(&s, true, false, 3, 460, 5000) == DetectNone);     /* confirmation starts again */
'
python3 -I - <<'EOF'
import random; random.seed(7)
N = -105.0
def noise(): return N + random.uniform(-2, 2)
def ema(nch, dbm, cycles=50, thr=-80.0):            # the old shared filter
    s = -120.0; fired = 0
    for _ in range(cycles):
        for ch in range(nch):
            x = max(noise() for _ in range(8))
            if ch == 0: x = max(x, dbm + random.uniform(-1, 1))
            s = 0.85 * s + 0.15 * x; fired += s > thr
    return fired
def hits(dbm, thr=-80.0, n=16): return sum(max(noise(), dbm + random.uniform(-1, 1)) > thr for _ in range(n))
old = ema(200, -30)
new = sum(hits(-70) >= 2 for _ in range(2000)) / 2000
print('PASS' if old == 0 and new == 1.0 else 'FAIL', 'old filter detections @-30 dBm:', old, '| per-window detection rate @-70 dBm:', new)
EOF
```

---

### Q12. Uplink bursts were missed about half of the time
**Problem**
Short uplink bursts are missed or reported late.

**Symptoms & Logs**
Alerts appeared late or only on long transmissions although the uplink was clearly active.

**Root Cause**
TETRA is TDMA: a frame is 4 slots x 14.167 ms = 56.67 ms and a single-slot user transmits one burst (about
13.6 ms) per frame. A 16 ms window sees the burst only when it happens to overlap. Simulation with random
phase (fraction of windows that overlap the burst by less than 2 ms, i.e. fewer than 2 samples):

| Window | Windows that miss the burst |
|---|---|
| 16 ms | 54.6% |
| 30 ms | 29.6% |
| 45 ms | 3.6% |
| 60 ms | 0% (worst-case overlap 13.6 ms = a whole burst) |

A sample-count loop is not reliable either: `furi_delay_ms(n)` lasts between n-1 and n kernel ticks, so "30
samples x 2 ms" can be anywhere from 30 to 60 ms. The window is therefore measured in ticks. A downlink main
carrier is continuous, so scan keeps 16 ms; the PMR window is 6 ms since 0.8.2 (Q40).

**Code Solution**
```c
#define SCAN_WINDOW_MS    16U
#define PMR_WINDOW_MS     6U      // 16U until 0.8.1 (Q40)
#define MONITOR_WINDOW_MS 60U     // > one TETRA frame (56.67 ms)
const uint32_t window_ticks = furi_ms_to_ticks(window_ms);
const uint32_t started = furi_get_tick();
do { /* sample RSSI, delay 1 ms */ } while(!vp_ticks_elapsed(furi_get_tick(), started, window_ticks));
```
Cost: one revisit of the saved uplinks takes `count x (60 ms + about 3 ms of retune)`: 3 uplinks = 0.19 s, 200
uplinks = about 12.6 s (TECHNICAL_GAPS 3.6). A short transmission between two visits is missed by design.
The 60 ms is a design value from the frame arithmetic, not a measurement on a real network.

**Verification & Debugging Loop**
```bash
grep -q '#define MONITOR_WINDOW_MS 60U' law_enforcement_sniffer/core/vp_config.h && echo "PASS 60 ms uplink window" || echo "FAIL uplink window"
python3 -I tests/probe_pure.py 'CHECK(vp_window_ms_for_kind(KindUplink) == 60U && vp_window_ms_for_kind(KindDownlink) == 16U && vp_window_ms_for_kind(KindPmr) == 6U);'
python3 -I - <<'EOF'
import random; random.seed(1)
P, B = 56.667, 13.6
def overlap(w, phase):
    end = phase + w; tot = 0.0; k = int(phase // P) - 1
    while k * P < end:
        a, b = max(k * P, phase), min(k * P + B, end); tot += max(0, b - a); k += 1
    return tot
res = {}
for w in (16, 60):
    ov = [overlap(w, random.uniform(0, P)) for _ in range(20000)]
    res[w] = (sum(o < 2 for o in ov) / 200, min(ov))
    print('window', w, 'ms: windows with <2 ms of burst = %.1f%%, worst overlap %.1f ms' % res[w])
print('PASS' if 50 < res[16][0] < 60 and res[60][0] == 0.0 and res[60][1] > 13.0 else 'FAIL', '16 ms misses about half, 60 ms none')
EOF
```

---

### Q13. Which threads exist, who owns what, and why there is no storage thread
**Problem**
Which thread owns which resource, and can one thread touch an object that another thread has already freed?

**Symptoms & Logs**
Not an observed crash: found by reading the 0.5.x source against the SDK. A reset (or save) requested near
the moment of exit could end with a thread-flag write into a freed thread object, which shows up as a random
crash, or heap corruption that only a later allocation reveals.

**Root Cause**
0.5.0 / 0.5.1 added a third thread (`VineStorage`) that received save / delete requests from the radio thread
through `furi_thread_flags_set()` and acknowledged them the same way. In `furi/core/thread.c`:
`furi_thread_get_id(thread)` returns the thread object pointer itself (so it is never `NULL` for a stopped
thread, although the header comment says so), and `furi_thread_flags_set()` ends in `xTaskNotifyIndexed` on that
pointer, whose TCB is the first member of the object. On exit the main thread joins and **frees** the radio
thread first, then stops the storage thread. A delete that was still running in the storage thread then
acknowledges to a radio thread that is already gone: a write into freed memory. The window is narrow, the
consequence is undefined behavior.

**Code Solution**
Three worker threads. The radio and the motion worker signal nobody; the only thread-to-thread signaling is **one-way, toward the
buzzer thread** (0.9.0, Q46), and the buzzer thread is the *last* one to be joined, so nothing can signal a thread object that is already freed:
```c
app->radio_thread  = furi_thread_alloc_ex("VineRadio",  4096, vp_radio_worker,  app);  // CC1101 + scheduler + detector + config + report writes
app->motion_thread = furi_thread_alloc_ex("VineMotion", 2048, vp_motion_worker, app);  // I2C sensor only
app->buzzer_thread = furi_thread_alloc_ex("VineBuzzer", 2048, vp_buzzer_worker, app);  // the siren sound only
// teardown (app/vp_app.c): join + free radio, join + free motion, THEN furi_thread_flags_set(buzzer, BuzzerFlagQuit), join + free buzzer
```
* (Up to 0.9.3; since 1.0 the discovery is part of the full calibration only, Q62.) The radio worker writes the config itself, but **only** where an SD stall cannot hurt: in SCAN_DL when a new
  carrier is discovered and at the end of a calibration. Monitoring (the mode that alerts) never touches the
  card.
* Requests from the UI are plain fields under `state_lock` (`calibrate_request`, `reset_requested`) that the
  radio worker consumes in `worker_snapshot()`, so a request cannot be lost or run twice.
* The workers share two locks that are never held together (`state_lock`, `freq_list_lock`). The radio worker raises the siren with
  `furi_thread_flags_set()` on the buzzer thread (`platform/vp_alert.c`), the settings row "Siren volume" does the same for its preview; both
  happen before the buzzer thread is told to quit, and the quit flag is the last thing the main thread does to a worker.

The price: a slow SD write delays the next scan hop by the write time, in a mode that raises no alerts.

**1.1 update.** Two more requests reach the radio worker the same way: `prefs_save_request` (the owner changed the language or the siren tone in the settings: the worker writes `settings.cfg`, Q71) and the siren tone it arms for the buzzer with every siren (`siren_tone_armed`, Q73). The `settings.cfg` write happens in any mode, also while the app monitors: one file of about 40 bytes when the owner changes one of the two rows, which delays the next measurement by the time of the write (not measured on a card); the owner is in the settings list at that moment. The report export of "Export Report Now" (0.9.1) has always been such a write as well.

**Verification & Debugging Loop**
```bash
# 2.0: two threads of the app (the radio worker, the GPS while it runs); the sound is a timer of the firmware (Q84)
grep -q 'furi_thread_alloc_ex("LesRadio", 4096, vp_radio_worker, app)' law_enforcement_sniffer/app/vp_app.c && echo "PASS radio thread" || echo "FAIL radio thread"
grep -q 'furi_thread_alloc_ex("LesGps", GPS_THREAD_STACK, gps_worker, gps)' law_enforcement_sniffer/workers/vp_gps.c && echo "PASS GPS thread" || echo "FAIL GPS thread"
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'furi_thread_alloc_ex(')" = 2 ] && echo "PASS no other thread (no buzzer, no motion)" || echo "FAIL another thread"
[ "$(cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'VineStorage')" = 0 ] && echo "PASS no storage thread" || echo "FAIL storage thread present"
python3 -I - <<'EOF'
import re
from pathlib import Path
files = sorted(Path('law_enforcement_sniffer').rglob('*.[ch]'))
signaling = []
for path in files:
    for number, line in enumerate(path.read_text().splitlines(), 1):
        code = line.strip()
        if 'furi_thread_flags_set' in code and not code.startswith(('*', '//', '/*')):
            signaling.append((str(path), number, code))
print('PASS' if not signaling else 'FAIL', f'2.0: no thread flags at all (the sound is requested through platform/vp_sound.c): {signaling}')
app = Path('law_enforcement_sniffer/app/vp_app.c').read_text()
j = app.index('furi_thread_join(app->radio_thread)')  # the teardown (app_gps_tick stops the GPS too, earlier in the file)
order = [j, app.index('vp_gps_stop(app, app->gps);', j), app.index('vp_sound_deinit(app);', j)]
print('PASS' if order == sorted(order) else 'FAIL', 'the radio worker is joined, then the GPS stops, then the sound: every requester of a sound is gone before it')
EOF
python3 -I tests/check_source_contracts.py | tail -n 1
```
The simulation (Q27) runs every scenario under ThreadSanitizer; `quit_in_calibration` and `storage_failures` are
the ones that stress the exit and the card.

---

### Q14. Start-up and shutdown order (no leaks, no crash on exit)
**Problem**
Start-up and exit have to release GUI, locks, records and threads in an order that neither crashes nor leaks.

**Symptoms & Logs**
A wrong order crashes with `furi_check` (for example "views not removed" in `view_dispatcher_free`) or leaves a
thread running on freed memory.

**Root Cause**
From `view_dispatcher.c`: `view_dispatcher_free()` first removes its viewport from the GUI
(`gui_remove_view_port`), then `furi_check`s that no view is registered any more, then frees the event loop.
So: remove the views, free the dispatcher, **then** close `RECORD_GUI`. Both workers use the locks, the notifier
and the storage, so both have to be gone before any of them is released. The motion worker also turns the
display backlight / the vibration motor through the notifier, so it must end before the notification record
is closed.

**Code Solution**
```c
// app/vp_app.c
void vp_app_free(VineApp* app) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->app_running = false;                                   // both workers watch this flag
    const bool was_stealth = app->stealth;
    furi_mutex_release(app->state_lock);
    furi_thread_join(app->radio_thread);  furi_thread_free(app->radio_thread);    // radio first ...
    furi_thread_join(app->motion_thread); furi_thread_free(app->motion_thread);   // ... then the sensor thread
    if(was_stealth) notification_message(app->notifier, &sequence_display_backlight_on);  // restore the display
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdRadar);      // every registered view, or furi_check
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings);
    view_dispatcher_remove_view(app->view_dispatcher, ViewIdSplash);
    view_dispatcher_free(app->view_dispatcher);                 // detaches from the GUI
    furi_record_close(RECORD_GUI);
    vp_radar_free(app->radar_view);                             // also frees the model
    vp_settings_free(app);
    vp_splash_free(app->splash_view);
    furi_record_close(RECORD_NOTIFICATION);
    furi_mutex_free(app->state_lock);  furi_mutex_free(app->freq_list_lock);
    free(app);
}
```
**1.1 update.** `settings.cfg` is read in `vp_app_alloc()` before the first view is built (Q71), so the settings list is created and the radar draws its first frame in the chosen language; a change of the language or the tone made right before Back is written by the radio worker before it ends, and the join waits for it.

The splash view (0.7.0) is a third registered view: leaving it out of the removal list is exactly the `furi_check` crash described above, and it is one of the negative controls (`splash-view-leak`, Q38). `malloc` and the `furi_*_alloc` functions of this firmware do not return `NULL` (they crash on out-of-memory), so allocation is not wrapped in per-call `NULL` branches (the evidence is in Q31). The radio is left in idle / sleep by the radio worker itself (`vp_radio_stop()`), the sensor in power-down by the motion worker.

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
c = open('law_enforcement_sniffer/app/vp_app.c').read()
f = c[c.index('void vp_app_free'):]; f = f[:f.index('\n}\n')]
order = ['app->app_running = false', 'furi_thread_join(app->radio_thread)', 'furi_thread_free(app->radio_thread)',
         'vp_gps_stop(app, app->gps);', 'vp_sound_deinit(app);', 'sequence_display_backlight_on',
         'view_dispatcher_remove_view(app->view_dispatcher, ViewIdRadar)', 'view_dispatcher_remove_view(app->view_dispatcher, ViewIdSettings)',
         'view_dispatcher_free', 'furi_record_close(RECORD_GUI)',
         'vp_radar_free(app->radar_view)', 'vp_settings_free(app)', 'furi_record_close(RECORD_NOTIFICATION)',
         'furi_mutex_free(app->state_lock)', 'furi_mutex_free(app->freq_list_lock)', '\n    free(app);']
pos = [f.index(x) for x in order]
print('PASS' if pos == sorted(pos) else 'FAIL', 'teardown order')
PYEND
```
Host simulation: every scenario ends with Back and checks `sim_records_open() == 0` (GUI, notification and
storage records all closed) and an exit under 1.5 s; `quit_in_calibration` does it in the middle of a
measurement run; the sensor scenarios check the sleep command and the restored backlight. On the device the CLI
`free` command should show the same heap before and after a start / exit cycle.

---

### Q15. UI stutter on every alert, and alert spam
**Problem**
Every alert freezes the UI for a moment and a continuous carrier produces a notification on every measurement window.

**Symptoms & Logs**
Visible freeze in step with the vibration (0.1.0) and, once detection worked, a notification on every 60 ms
window for as long as an uplink stayed active.

**Root Cause**
`notification_message()` was called while `state_lock` was held, and the draw callback needs the same mutex; the
notification service also runs the whole sequence (vibration, LEDs, delays). Nothing limited how often a
sequence was queued.

**Code Solution**
```c
// workers/vp_radio_worker.c (the siren decision is shortened here, see Q35)
static void
    worker_raise_alert(VineApp* app, const ChannelPick* pick, int32_t peak_dbm, uint32_t now) {
    furi_mutex_acquire(app->state_lock, FuriWaitForever);
    app->alert_active = true;  app->alert_start_tick = now;
    app->alert_frequency = pick->freq;  app->alert_kind = pick->kind;
    const AlertStyle style = vp_alert_style(app->muted, app->stealth);
    const SirenLevel siren_level = app->siren_level;
    furi_mutex_release(app->state_lock);

    bool siren = false;
    if(vp_ticks_elapsed(now, app->last_notify_tick, furi_ms_to_ticks(ALERT_COOLDOWN_MS))) {   // 1.5 s
        app->last_notify_tick = now;
        siren = /* TETRA, full style, volume not Off, extreme peak, 31.3 s pause over */;
        vp_alert_play(app, pick->kind, style, siren);              // outside every lock
    }
}
```
Four ways to avoid spam, in layers: the 3-window confirmation, the latch (one alert per carrier until it drops
below threshold - 3 dB), the 5 s re-announce of a carrier that stays on, and the 1.5 s global notification
cooldown. Styles: TETRA = vibration + red then blue LED, PMR = vibration + green LED, muted = LED only, stealth
= nothing. Each of the four sequences is a separate array of a different length, so they are chosen with `if`
branches (they cannot share one `?:` expression).

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
f = c[c.index('tx_alert(VineApp* app'):]; f = f[:f.index('\n}\n')]
ok = f.index('furi_mutex_release(app->state_lock)') < f.index('vp_alert_play(')
print('PASS' if ok else 'FAIL', 'notification sent after the lock is released')
print('PASS' if c.count('vp_alert_play(app') == 1 else 'FAIL', 'single alert call site')
EOF
grep -q '#define ALERT_COOLDOWN_MS 1500U' law_enforcement_sniffer/core/vp_config.h && echo "PASS cooldown 1.5 s" || echo "FAIL cooldown"
python3 -I tests/probe_pure.py '
CHECK(vp_alert_style(false, false) == AlertStyleFull && vp_alert_style(true, false) == AlertStyleSilent);
CHECK(vp_alert_style(false, true) == AlertStyleNone && vp_alert_style(true, true) == AlertStyleNone);
'
```
**0.9.0 update.** `worker_raise_alert()` now also takes the peak level (`peak_dbm`) and `vp_alert_play()` a fourth argument (`siren`); the lock rule and the cooldown are unchanged. The sound of the siren is played by its own thread (Q46), so the notification sequence only carries the LED and the vibration.

Host simulation: `fresh_start` (first alert with the exact LED / vibration sequence, then exactly one re-alert after about
5 s of continuous carrier), `pmr_hybrid` (green LED sequence, no red LED for PMR), `tick_wrap_alert`.

---

### Q17. A fixed threshold was wrong everywhere: noise-floor calibration
**Problem**
A fixed alert threshold is wrong in most places and in most bands.

**Symptoms & Logs**
Expected behavior of a fixed -80 dBm threshold (reasoned from how RSSI works, not measured on a device): constant
alerts in a noisy place or band, no alerts in a quiet one, a different result per band for the same device.

**Root Cause**
The CC1101 RSSI in dBm is only a relative figure: it depends on antenna, gain setting and band, and the noise
floor differs at 380 MHz (TETRA uplink), 390 MHz (downlink) and 446 MHz (PMR). A threshold has to follow the
local floor. A second, UI-level bug was found by the host simulation: the radar frame appeared for a moment
before the calibration screen and keys were silently ignored, because the screen followed `calibrating`, which
the worker sets a moment *after* the request is queued.

**Code Solution**
```c
// floor per band = median of the window peaks of many channels (carriers occupy few channels)
quick (start-up): DL every 4th (50 ch), UL every 10th (20 ch), PMR all (16 ch)   -> 86 windows, about 2.4 s
full  (UP long, Back short, settings): DL all 200 (+ discovery), UL all 200 (CAL_FULL_UL_STRIDE 1), PMR all
// AUTO threshold = floor + (20 - sensitivity) dB, sensitivity 0..17, default 14 (= +6 dB)
int32_t vp_threshold_high_dbm(ThresholdMode mode, int32_t noise_floor_dbm, uint8_t sensitivity, int32_t manual_dbm);
// MANUAL: -90 ... -60 dBm, default -80 (UP = more sensitive = lower dBm)

snap->calibrating = app->calibrating || (app->calibrate_request != CalibrateNone);   // vp_state_take_snapshot
```
A calibration that is interrupted (Back, or a request replaced) keeps the previous floors: they are copied into the
shared state only when `completed`. Limits: in a place where more than half of the sampled channels carry a
signal, the median rises and the AUTO threshold with it; use MANUAL there. The calibration cannot tell a
permanent carrier from noise.

**Verification & Debugging Loop**
```bash
python3 -I tests/probe_pure.py '
CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 14, 0) == -94);       /* floor + 6 dB */
CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 17, 0) == -97);       /* most sensitive: +3 dB */
CHECK(vp_threshold_high_dbm(ThresholdAuto, -100, 0, 0) == -80);        /* least sensitive: +20 dB */
CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, -75) == -75);
CHECK(vp_threshold_high_dbm(ThresholdManual, -100, 14, -10) == -60);   /* clamped to the manual range */
CHECK(vp_threshold_low_dbm(-94) == -97);                               /* hysteresis 3 dB */
CHECK(vp_calibration_samples(200, 4) == 50 && vp_calibration_samples(200, 10) == 20 && vp_calibration_samples(16, 1) == 16);
int8_t p[5] = {-100, -99, -101, -60, -100};
CHECK(vp_median_dbm(p, 5) == -100);                                    /* one strong carrier does not move the floor */
CHECK(vp_median_dbm(p, 0) == NOISE_FLOOR_DEFAULT);
CHECK(vp_sensitivity_step(17, 1) == 17 && vp_sensitivity_step(0, -1) == 0 && vp_sensitivity_step(14, 1) == 15);
CHECK(vp_manual_threshold_step(-80, 1) == -81 && vp_manual_threshold_step(-60, -1) == -60 && vp_manual_threshold_step(-90, 1) == -90);
'
grep -q 'snap->calibrating = app->calibrating || (app->calibrate_request != CalibrateNone);' law_enforcement_sniffer/platform/vp_state.c && echo "PASS queued request counts as calibrating" || echo "FAIL queued request"
```
**0.9.0 update.** The full run now samples every uplink grid channel (it was every 5th) and the key that starts it is UP long, Back (short since 2.3) or the settings row; the progress bar and the sonar pulses follow the planned number of windows (`core/vp_feedback.c`, Q44), and the calibration thread's frame is the largest on the app's stacks (336 B, TECHNICAL_GAPS 3.9). The AUTO threshold arithmetic and the median are unchanged.

Host simulation: `fresh_start` (CALIBRATING screen first, progress grows, the quick run takes about 2.4 s, then the radar),
`full_calibration` (4 carriers discovered, floors visible in the list, keys ignored meanwhile).

---

### Q18. Radio timing: which waits are needed after a hop
**Problem**
Fixed sleeps in the hop sequence cost time on every channel; which waits does the CC1101 really need?

**Symptoms & Logs**
No error. Earlier versions slept 2 ms after `idle()` and 1 ms after `rx()` "to be safe".

**Root Cause**
`targets/f7/furi_hal/furi_hal_subghz.c`: `furi_hal_subghz_idle()` and `furi_hal_subghz_rx()` poll the CC1101 status
until it reports IDLE / RX; `furi_hal_subghz_set_frequency_and_path()` writes the frequency, runs
`cc1101_calibrate()` and waits for IDLE; the preset enables auto-calibration on idle-to-rx. So the PLL is settled
when `rx()` returns. What remains is the RSSI / AGC settling of the receive path (a few hundred microseconds with
a 58 kHz filter), covered by `RX_SETTLE_MS = 1`. `furi_hal_subghz_load_custom_preset()` calls
`furi_hal_subghz_reset()` itself.

**Code Solution**
```c
// platform/vp_radio.c (0.9.0: every call goes through the radio HAL, which is furi_hal_subghz_* for the internal chip, Q48)
if(!vp_radio_hal_is_frequency_valid(app, freq)) return result;   // Q26
vp_radio_hal_idle(app);
vp_radio_hal_set_frequency(app, freq);          // internal: set_frequency_and_path(); external: FREQ2..0 burst write + SCAL, polled to IDLE
vp_radio_hal_flush_rx(app);
vp_radio_hal_rx(app);                           // internal: rx(); external: SRX, polled until the status byte says RX
furi_delay_ms(RX_SETTLE_MS);
/* then sample vp_radio_hal_get_rssi() every SAMPLE_DELAY_MS (1 ms) until the window is over */
```
One hop costs about 3 ms of overhead plus the window (16 ms scan, so about 4 s per 200-channel sweep). The 1 ms
settle time is a design value, not measured on a device (TECHNICAL_GAPS 3.4).

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
c = open('law_enforcement_sniffer/platform/vp_radio.c').read()
f = c[c.index('WindowResult vp_radio_measure('):]; f = f[:f.index('\n}\n')]
seq = ['vp_radio_hal_is_frequency_valid(app, freq)', 'vp_radio_hal_idle(app)', 'vp_radio_hal_set_frequency(app, freq)',
       'vp_radio_hal_flush_rx(app)', 'vp_radio_hal_rx(app)', 'furi_delay_ms(RX_SETTLE_MS)', 'vp_radio_hal_get_rssi(app)']
pos = [f.index(x) for x in seq]
print('PASS' if pos == sorted(pos) else 'FAIL', 'guard -> idle -> tune -> flush -> rx -> settle -> sample')
h = open('law_enforcement_sniffer/platform/vp_radio_hal.c').read() + open('law_enforcement_sniffer/platform/vp_cc1101_spi.c').read()
internal = ['furi_hal_subghz_idle();', 'furi_hal_subghz_set_frequency_and_path(frequency)', 'furi_hal_subghz_flush_rx();', 'furi_hal_subghz_rx();', 'furi_hal_subghz_get_rssi()']
print('PASS' if all(x in h for x in internal) else 'FAIL', 'the internal chip is driven by the same firmware calls as before')
print('PASS' if 'VP_CC1101_STROBE_SCAL, VpCc1101StateIdle' in h and 'VP_CC1101_STROBE_SRX, VpCc1101StateRx' in h else 'FAIL', 'the external chip: SCAL polled to IDLE, SRX polled to RX (the same waits)')
PYEND
```
Host simulation: the fake CC1101 aborts the run when `set_frequency` / `flush_rx` / `rx` are called in the wrong chip
state, when a frequency outside the CC1101 bands is tuned (the real HAL would `furi_crash()`), when the preset layout or
MDMCFG4 is wrong, and the scenario fails when RSSI is read while the radio is not in RX.

---

### Q21. Why the receive filter is 58 kHz, and what "adjacent-channel skirts" means
**Problem**
With the official 270 kHz receive filter one strong carrier appears on many neighboring grid channels and scan mode would add them all.

**Symptoms & Logs**
Not an error. With the official preset (270.8 kHz filter, about 11 TETRA channels wide) one strong carrier is
visible on many neighboring grid channels, and scan mode would add all of them.

**Root Cause**
Channel spacing is 25 kHz; the RX filter bandwidth is `BW = 26 MHz / (8 x (4 + CHANBW_M) x 2^CHANBW_E)` with
`MDMCFG4 = CHANBW_E[7:6] CHANBW_M[5:4] DRATE_E[3:0]` (CC1101 datasheet, SWRS061). `0x67` -> E=1, M=2 ->
270.8 kHz. `0xF7` -> E=3, M=3 -> 58.0 kHz, the narrowest setting, which still passes a 24.3 kHz TETRA channel plus
the crystal error (about +-4 kHz at 390 MHz) and a 12.5 kHz PMR channel. Deviation and data rate matter only for
demodulation, which is never used here. A narrower filter also lowers the noise floor (about 6.7 dB).

**Code Solution**
`rssi_preset` (since 0.9.0 in `core/vp_cc1101.c`, loaded into the internal chip as an array and written pair by pair, then read back, into an external module: Q48) is the official `subghz_device_cc1101_preset_2fsk_dev47_6khz_async_regs` array
(`lib/subghz/devices/cc1101_configs.c`) with exactly one byte changed (`0x67 -> 0xF7`), in the layout
`{reg, value, ..., 0, 0, PATABLE[8]}` that `furi_hal_subghz_load_custom_preset()` expects (18 register pairs,
terminator, 8 PA bytes = 46 bytes).

Remaining limitation: with a 58 kHz filter the channels at +-25 kHz still see a strong carrier a few dB lower, and
+-50 kHz sometimes above the threshold, so scan mode can add a few extra uplinks around a strong site (the
`neighbour_smear` scenario shows the effect on a model). A "local maximum only" rule was rejected because it would
also discard genuine adjacent carriers of the same site (a missed carrier is worse than an extra list entry).
Lower the sensitivity (DOWN) or clear the list and use a higher threshold to thin it out.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re
s = open('law_enforcement_sniffer/core/vp_cc1101.c').read()
arr = s.split('rssi_preset[VP_CC1101_PRESET_BYTES] = {')[1].split('};')[0]
b = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]{2}', arr)]
i = 0
while b[i]: i += 2
reg = dict(zip(b[0:i:2], b[1:i:2]))
m = reg[0x10]; bw = 26e6 / (8 * (4 + ((m >> 4) & 3)) * 2 ** ((m >> 6) & 3)) / 1e3
print('PASS' if len(b) == 56 and len(b) - (i + 2) == 8 and i // 2 == 23 else 'FAIL', 'preset layout (%d bytes, %d register pairs)' % (len(b), i // 2))
print('PASS' if abs(bw - 58.04) < 0.1 else 'FAIL', 'RX filter %.1f kHz' % bw)
EOF
```

---

### Q29. Power loss or card loss while the uplink list is saved (`storage_common_rename()` is not atomic)
**Problem**
The saved uplink list is one file, replaced on every save. If the battery or the SD card goes away during a save, the
list can disappear and the next start has to rediscover every carrier in a SCAN_DL sweep. Versions up to 0.6.0
claimed that the save "leaves either the old or the new complete file"; that promise was not true for this firmware.

**Symptoms & Logs**
After the cut the folder holds a complete `uplink.cfg.tmp` and no `uplink.cfg`:
```
/ext/apps_data/law_enforcement_sniffer/uplink.cfg.tmp        <- VPL3 header + every uplink, complete
```
0.6.0 ignored that file: `v0.6.0 start: 0 uplinks loaded, mode SCAN_DL`, and the first discovery wrote a new
`uplink.cfg` over the old tmp file, so the list was gone for good. 0.6.1 and later log instead (CLI `log`, shown with the current version):
```
Config: 3 accepted, 0 skipped
uplink.cfg unusable: recovered 3 uplinks from uplink.cfg.tmp (moved back to uplink.cfg)
v0.9.0 start: 3 uplinks loaded, mode MONITOR_UL
```
A failed save logs `Discovery added N uplinks, config NOT saved` and, when it is the only copy,
`Rename failed: uplink.cfg.tmp is kept as the only copy`.

**Root Cause**
`storage_common_rename()` in `applications/services/storage/storage_external_api.c` (Momentum `d3f89df`) does:
```c
if(storage_file_exists(storage, new_path)) {
    storage_common_remove(storage, new_path);     // <- the old uplink.cfg is deleted here ...
}
... S_API_MESSAGE(StorageCommandCommonRename) ... // <- ... and only now is the new name given
```
`storage_common_rename_safe()` refuses to replace (`FSE_EXIST`), so it cannot be used for an overwrite either. The
save is therefore four steps, and only one of them is dangerous:

| Power is cut during | `uplink.cfg` | `uplink.cfg.tmp` | 0.6.0 starts with | 0.6.1 starts with |
|---|---|---|---|---|
| 1. write of the tmp file | old, complete | partial | old list | old list (tmp ignored, removed by the next save) |
| 2. `sync` / close | old, complete | complete | old list | old list |
| 3. between "delete old" and "rename" | **absent** | complete | **empty list** | the tmp list, moved back (`recovered N uplinks`) |
| 4. after the rename | new, complete | absent | new list | new list |

A `.bak` copy (as one audit suggested) was not added: it needs `uplink.cfg -> uplink.cfg.bak` and then
`uplink.cfg.tmp -> uplink.cfg`, two renames with a window each, and a rule for "which of three files is newest". With
the tmp file alone there is one window and one rule: *uplink.cfg missing or unusable and uplink.cfg.tmp complete means
that the tmp file is the newest complete list*. Not covered (stated in `TECHNICAL_GAPS.md` 3.7): a damaged FAT file
system; and a second cut while the recovery rename itself failed and a later save truncates the kept tmp file.

**Code Solution**
The code lives in `platform/vp_storage.c` (0.9.0 layout; earlier versions had it in one file). Since 1.1 the transaction is one
function for both files of the app, `uplink.cfg` and `settings.cfg`; the log names the full path of the temporary file.
```c
// storage_replace_file(): tmp is written, synced and closed completely before any rename.
const bool ok = written && (storage_common_rename(storage, temp_path, full_path) == FSE_OK);
if(!ok) {
    if(written && !storage_common_exists(storage, full_path)) {
        FURI_LOG_W(TAG, "Rename failed: %s is kept as the only copy", temp_path);   // the only complete copy stays
    } else {
        storage_simply_remove(storage, temp_path);   // incomplete, or redundant next to a good file
    }
}
// vp_storage_save_config(): ok = storage_replace_file(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH, buffer, length);
// vp_storage_load_config(): uplink.cfg wins; tmp is a fallback, moved back by a plain rename (no rewrite)
bool ok = storage_load_file(storage, CONFIG_FULL_PATH, buffer, list);
if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH)) {
    ok = storage_load_file(storage, CONFIG_TEMP_PATH, buffer, list);
    if(ok) { /* rename tmp -> cfg, log "recovered N uplinks" */ } else { /* log "not usable either" */ }
}
// worker_reset_list() (the "Clear uplink list" row of the settings; LEFT long does nothing since 0.9.0) removes BOTH files,
// so a deleted list cannot come back.
```

**Verification & Debugging Loop**
```bash
# [manual] record of the version it was written for: it reads worker_reset_list, which no longer exists (1.2); blocks 2-4 of this entry still run the recovery scenarios and the mutation
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
def body(sig):
    i = c.index(sig); return c[i:c.index('\n}\n', i)]
load, save, replace = body('bool vp_storage_load_config('), body('bool vp_storage_save_config('), body('static bool storage_replace_file(')
reset = body('static void worker_reset_list(')
for label, good in [
    ('uplink.cfg is read before uplink.cfg.tmp', load.index('CONFIG_FULL_PATH') < load.index('CONFIG_TEMP_PATH')),
    ('tmp is tried only when uplink.cfg is unusable', 'if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH))' in load),
    ('recovery is a rename, not a rewrite', 'storage_common_rename(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH)' in load and 'vp_storage_save_config' not in load),
    ('tmp is kept only as the only copy', 'written && !storage_common_exists(storage, full_path)' in replace and 'storage_replace_file(storage, CONFIG_TEMP_PATH, CONFIG_FULL_PATH, buffer, length)' in save),
    ('the save comment does not promise atomicity', 'NOT atomic' in c and 'leaves either the old or the new complete file' not in c),
    ('reset removes both files', 'CONFIG_FULL_PATH' in reset and 'CONFIG_TEMP_PATH' in reset)]:
    print('PASS' if good else 'FAIL', label)
EOF
```
```bash
# the firmware really deletes the destination first (needs a Momentum checkout)
M="${MOM:-/root/Momentum-Firmware}"; F="$M/applications/services/storage/storage_external_api.c"
[ -f "$F" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
python3 -I - "$F" <<'EOF'
import re, sys
t = open(sys.argv[1]).read()
def fn(name):
    i = t.index('FS_Error ' + name + '('); return t[i:t.index('\n}\n', i)]
rename, safe = fn('storage_common_rename'), fn('storage_common_rename_safe')
print('PASS' if re.search(r'storage_file_exists\(storage, new_path\)\)\s*\{\s*storage_common_remove\(storage, new_path\)', rename) else 'FAIL',
      'storage_common_rename deletes an existing destination first (not atomic)')
print('PASS' if 'FSE_EXIST' in safe else 'FAIL', 'storage_common_rename_safe refuses to replace an existing file')
EOF
```
```bash
# the whole app against a fake card that models the delete-then-rename window (about 10 s per scenario)
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
for s in power_cut_recovery stale_tmp_ignored both_unusable rename_cut_restart storage_failures; do
  out=$(SIM_SCENARIO=$s MOMENTUM_DIR="$M" python3 -I tests/run_simulation.py asan 2>&1 | tail -n 2 | head -n 1)
  case "$out" in *" 0 failures") echo "PASS $s: $out";; *) echo "FAIL $s: $out";; esac
done
```
```bash
# mutation control: with the fallback switched off the recovery scenario MUST fail
M="${MOM:-/root/Momentum-Firmware}"
[ -d "$M/lib/u8g2" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
W="$(mktemp -d)"; cp -r law_enforcement_sniffer tests "$W"/
python3 -I - "$W/law_enforcement_sniffer/platform/vp_storage.c" <<'EOF'
import sys
p = sys.argv[1]; c = open(p).read()
old = 'if(!ok && storage_common_exists(storage, CONFIG_TEMP_PATH)) {'
assert c.count(old) == 1
open(p, 'w').write(c.replace(old, 'if(false && storage_common_exists(storage, CONFIG_TEMP_PATH)) {'))
EOF
if SIM_SCENARIO=power_cut_recovery MOMENTUM_DIR="$M" python3 -I "$W/tests/run_simulation.py" asan >"$W/out.txt" 2>&1
then echo "FAIL the mutant (recovery disabled) was not caught"; else echo "PASS the mutant (recovery disabled) is caught"; fi
rm -rf "$W"
```
```bash
# [manual] on the device, after copying uplink.cfg to uplink.cfg.tmp and deleting uplink.cfg (qFlipper / SD reader)
# start the app, open the CLI `log`: expected "recovered N uplinks from uplink.cfg.tmp (moved back to uplink.cfg)"
# and the folder holds uplink.cfg again, no uplink.cfg.tmp.
```
Debugging loop: if "recovered" never appears, check in this order: (1) `ls /ext/apps_data/law_enforcement_sniffer/` (a tmp file
without the `VPL3` line or larger than 4 KB is "not usable either"); (2) the first line of the CLI log after start
(`Config: N accepted, M skipped` shows how the tmp file was parsed); (3) `SIM_SCENARIO=both_unusable` reproduces
the unusable case on the host.

---

### Q30. Does the CC1101 really receive the 380-385 MHz uplink band? (specified range versus HAL range)
**Problem**
The requirement fixes the uplink at downlink minus 10 MHz, i.e. 380.0125-384.9875 MHz. The CC1101 data sheet specifies
the chip for 300-348 / 387-464 / 779-928 MHz, so the whole uplink band sits **below the specified 387 MHz edge**, while
the firmware's frequency check lets it through without a word.

**Symptoms & Logs**
Nothing fails. `furi_hal_subghz_is_frequency_valid()` returns `true`, the tune succeeds, RSSI is read. What a user
could see on a unit where the band does not work well (hypothetical, not observed, no device test exists): MONITOR_UL
never alerts although a terminal transmits nearby; the RSSI of every uplink stays flat at the noise floor. The app
now says so at every start (CLI `log`; the text of 1.1, with the owner's result):
```
Uplink band 380-385 MHz is below the CC1101's specified range (387-464 MHz): the HAL accepts it; reception at 381 MHz is confirmed on the author's Flipper (Momentum, internal CC1101), not guaranteed on another unit or module
```

**Root Cause**
Three different statements in three places, easily mixed up:

| Source | Range | Meaning |
|---|---|---|
| CC1101 data sheet (Texas Instruments) | 300-348 / 387-464 / 779-928 MHz | where the synthesizer and the chip are specified |
| `furi_hal_subghz_is_frequency_valid()` (Momentum `furi_hal_subghz.c`) | 281-361 / 378-481 / 749-962 MHz | "YARD Stick One extended range ... at your own risk, the PLL may not lock" |
| `furi_hal_subghz_check_tx()` default range | 299.999-350.000 / 386.999-467.750 / 778.999-928.000 MHz | even Momentum's own transmit rules call anything below 386.999 MHz "outside default range" |

On top of that `furi_hal_subghz_set_frequency_and_path()` selects `FuriHalSubGhzPath433` for 377.999-481 MHz: the
board's 433 MHz RF path is used for 380 MHz. How much loss that path adds at 380 MHz is not documented in the sources
available here. The downlink grid (390.0125-394.9875 MHz) and PMR446 (446.00625-446.19375 MHz) are inside the
specified range. This cannot be fixed in software: either the chip locks and receives with lower sensitivity, or it
does not.

**Code Solution**
No code can widen the range, so the app does three honest things: it logs the warning above at every start; it states
the limit in the header ("Honest limits") and next to the constants; and `README.md` / `TECHNICAL_GAPS.md` 2.2 / the
device checklist ask for a field test. The downlink sweep (SCAN_DL up to 0.9.3, the full calibration since 1.0) and PMR do not depend on the uplink band, so they stay useful
even if the test fails.
```c
// RF caveat: the CC1101 is specified for 300-348 / 387-464 / 779-928 MHz. The downlink ... uplink 380-385 MHz is below
// 387 MHz. Momentum's HAL accepts it (extended range 378-481 MHz, "the PLL may not lock"),
// so MONITOR_UL / HYBRID reception there is not guaranteed by the data sheet. The author confirmed
// reception at 381 MHz on his Flipper (Momentum, internal CC1101); other units and modules are not measured.
FURI_LOG_W(
    TAG,
    "Uplink band 380-385 MHz is below the CC1101's specified range (387-464 MHz): the HAL accepts it; reception at "
    "381 MHz is confirmed on the author's Flipper (Momentum, internal CC1101), not guaranteed on another unit or module");
```
**1.1 update (the audit of 2026-11-13).** The owner states that his Flipper (Momentum, internal CC1101) receives at 381 MHz, and his
reports of 2026-11-12 show real levels in the band (the hump of Q61). The start log, the log of the uplink pass of the calibration and
section 5 of the report say so now; they still say that another unit or module is not guaranteed, because that is what the data sheet
and the HAL say. The audit also proposed +5 dB on every RSSI of 380-385 MHz, for the loss of the 433 MHz matching network: it was not
adopted. No measurement gives the number, and an offset moves every AUTO threshold, the resting levels and the siren level of the band
by the same amount; the comparison of item 16 of the checklist is the measurement that could justify one (AUDIT_REPORT.md).
Field test (only with equipment you are licensed to operate, receive only on the Flipper): put a known source
inside 380-385 MHz (your own terminal, a signal generator) and a comparable one near 391-394 MHz, and compare the
RSSI shown by the app at the same distance. A big drop or no response at 380-385 MHz means that unit cannot be used
for MONITOR_UL.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
dl = [390012500 + i * 25000 for i in range(200)]
ul = [f - 10000000 for f in dl]
print('PASS' if all(f < 387000000 for f in ul) else 'FAIL', 'every one of the 200 uplink channels is below the specified 387 MHz edge')
print('PASS' if all(387000000 <= f <= 464000000 for f in dl) else 'FAIL', 'every downlink channel is inside the specified range')
print('PASS' if all(378000000 <= f <= 481000000 for f in ul) else 'FAIL', 'every uplink channel is inside the HAL range (no furi_crash)')
entry = open('law_enforcement_sniffer/law_enforcement_sniffer.c').read()
print('PASS' if "the uplink band 380-385 MHz is below the CC1101's specified 387 MHz" in entry else 'FAIL', 'the limit of the uplink band is written in the header of the entry point (2.1: no start-up log line any more)')
print('PASS' if 'the author received 381 MHz on his Flipper' in entry and 'other units are not guaranteed' in entry else 'FAIL', "the owner's 381 MHz result is in the note (1.1)")
EOF
```
```bash
# what the firmware itself says (needs a Momentum checkout)
M="${MOM:-/root/Momentum-Firmware}"; F="$M/targets/f7/furi_hal/furi_hal_subghz.c"
[ -f "$F" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -q 'value >= 378000000 && value <= 481000000' "$F" && echo "PASS HAL accepts 378-481 MHz" || echo "FAIL HAL range changed"
grep -q 'PLL may not lock' "$F" && echo "PASS HAL says the PLL may not lock" || echo "FAIL HAL comment changed"
grep -q 'value >= 386999938 && value <= 467750000' "$F" && echo "PASS default (specified) range starts at 387 MHz" || echo "FAIL default range changed"
grep -q 'FuriHalSubGhzPath433' "$F" && echo "PASS 433 MHz RF path serves 378-481 MHz" || echo "FAIL path selection changed"
```
```bash
# [manual] device test of the uplink band, see TECHNICAL_GAPS.md section 7, item "uplink band"
# expected: RSSI at 380-385 MHz reacts to a known source at a level comparable to 391-394 MHz; otherwise record the unit as "UL not usable"
```
Debugging loop: no alert in MONITOR_UL but alerts in PMR or a discovery by the full calibration means the band, not the code (the
logic is covered by 126 simulation scenarios); lower the AUTO margin only after the noise floors in the settings list
(Noise UL) look plausible, because a flat UL floor of about -110 dBm with no reaction to a nearby transmitter is the
signature of a chip that is not receiving there.

---

### Q31. Why `malloc()` results are not checked for NULL
**Problem**
An audit asked for a NULL check after every `malloc()` ("production-ready code never trusts the allocator"). The app
has six `malloc()` calls: the `VineApp` block, the `VpReport` (the scan-report records), the 4 KB config buffer in
`vp_storage_save_config()` and the same buffer in `vp_storage_load_config()`, the one block that holds the row buffer
and the write buffer of the report export (`vp_report_storage.c`) and the `AboutLayout` of the About screen. Is a check
missing?

**Symptoms & Logs**
Nothing to observe in normal use. On an exhausted heap the Flipper does not continue with a NULL pointer: it stops
with a Furi crash whose message is `out of memory` (a request of size 0 stops with `malloc(0)`).

**Root Cause**
In this firmware `malloc()` is a one-line wrapper around FreeRTOS' `pvPortMalloc()`, and that function ends with
(Momentum `d3f89df`, `furi/core/memmgr_heap.c`):
```c
furi_check(pvReturn, xWantedSize ? "out of memory" : "malloc(0)");
pvReturn = memset(pvReturn, 0, xToWipe);
return pvReturn;
```
`configUSE_MALLOC_FAILED_HOOK` is 0 (`targets/f7/inc/FreeRTOSConfig.h`). A NULL branch after `malloc()` is thus
unreachable code: it cannot be tested, it suggests a recovery that does not exist and it hides where the real failure
mode is handled (the crash message). All six sizes are non-zero (`sizeof` of a type or a non-zero constant).

**Code Solution**
No NULL branches; instead the premise is written down where the allocations are (`platform/vp_storage.c`, with a
one-line pointer at the other call sites), and a contract fails when a seventh `malloc()` appears without a decision:
```c
// Memory: Furi's malloc() never returns NULL. pvPortMalloc() ends in furi_check(ptr, "out of memory")
// (furi/core/memmgr_heap.c) and the block comes back zeroed, so an exhausted heap is a controlled crash with
// that message, not a NULL dereference. The malloc() calls below (and the one for VineApp) therefore carry no
// NULL check on purpose.
```
If a future change needs graceful degradation (for example a large optional buffer), the right tool is a check of the
free heap before the allocation (`memmgr_get_free_heap()`), not a NULL test. The two larger blocks, the report
(about 20 KB) and the About layout (about 4 KB), are allocated once, so the free heap would be read at that moment only.

**Verification & Debugging Loop**
```bash
python3 -I - <<'KBPY'
import glob, re
c = ''.join(open(p, encoding='utf-8').read() for p in sorted(glob.glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
calls = re.findall(r'=\s*malloc\(', c)
print('PASS' if len(calls) == 13 else 'FAIL', 'exactly thirteen malloc() calls (found %d; 2.2 added the Clear Reports batch and the in-part .fmf read): a new one needs a decision' % len(calls))
print('PASS' if "never returns NULL" in c and 'out of memory' in c else 'FAIL', 'the allocation note is in the source')
KBPY
python3 -I tests/check_source_contracts.py | tail -n 1
```
```bash
# the firmware's own allocator (needs a Momentum checkout)
M="${MOM:-/root/Momentum-Firmware}"; F="$M/furi/core/memmgr_heap.c"
[ -f "$F" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -q 'furi_check(pvReturn, xWantedSize ? "out of memory" : "malloc(0)")' "$F" && echo "PASS pvPortMalloc crashes instead of returning NULL" || echo "FAIL allocator changed: re-check Q31"
grep -q 'define configUSE_MALLOC_FAILED_HOOK *0' "$M/targets/f7/inc/FreeRTOSConfig.h" && echo "PASS no malloc-failed hook" || echo "FAIL hook configuration changed"
```
Debugging loop: if a future firmware makes `malloc()` return NULL, the second block prints FAIL and the NULL
question has to be reopened for the six calls; the first block keeps the number of call sites from growing silently.

---

### Q34. Who may touch which field of `VineApp` after the split (the thread-safety map)
**Problem**
Four threads (the dispatcher thread that runs the GUI callbacks, `VineRadio`, `VineMotion` and, since 0.8.x, the siren thread `VineBuzzer`) share one `VineApp`; the GUI service thread also runs the draw callbacks. After the split the code that touches a field is in different files, so the rule "who may read and write what" has to be written down and checkable, or a later edit introduces a data race that no compiler reports.

**Symptoms & Logs**
A race shows up only under ThreadSanitizer or as a rare torn read on the device:
```
WARNING: ThreadSanitizer: data race (pid=...)
  Write of size 4 at 0x... by thread T2:
    #0 vp_... workers/vp_radio_worker.c:...
  Previous read of size 4 at 0x... by main thread:
    #0 ... ui/vp_view_radar.c:...
```
The simulation of this project runs every scenario under TSan for exactly this reason (Q27).

**Root Cause**
Each field has one of four access classes; the class is written next to the field in `platform/vp_state.h`:

| Class | Fields | Rule |
|---|---|---|
| shared, `state_lock` | `app_running`, `muted`, `stealth`, `shake_enabled`, `siren_level`, `mode`, thresholds, noise floors, `calibrate_*`, `current_*`, `alert_*`, the report flags and export state (`export_*`, `report_has_data`), `about_scroll` / `about_max_scroll`, sensor state, `active_radio`, `ext_chip_version` | every read and write between `furi_mutex_acquire(app->state_lock, ...)` and `release`; screens read a copy (`UiSnapshot`) |
| uplink list, `freq_list_lock` | `freq_list` | written by the radio worker (and by main before the worker starts); every access under `freq_list_lock`; the two locks are never held at the same time |
| radio-worker private | `scheduler`, `uplink_detect[]`, `pmr_detect[]`, `last_notify_tick`, `last_siren_tick`, `siren_played`, `report` (the observation records), `session_start_tick`, `report_published` | touched by `VineRadio` only: no lock, no sharing (the other threads see the report only through the flags above) |
| dispatcher-thread only | `splash_active`, `export_row_shown`, `antenna_row_shown`; `splash_start_tick` is written once before the GUI is attached and is read-only afterwards | input callback and tick callback run on the same thread |

The siren fields belong to the third class on purpose: the decision is taken in the radio worker, in the same function that records the start tick, so there is no second writer and nothing to lock. `notification_message()` is always called outside `state_lock` (the notification service can take a while and the draw callback needs the same mutex, Q15).

**Code Solution**
```c
// vp_state_take_snapshot(): one lock at a time, copied, released, then drawn from the copy
furi_mutex_acquire(app->state_lock, FuriWaitForever);
snap->mode = app->mode;  snap->muted = app->muted;  /* ... */
furi_mutex_release(app->state_lock);
furi_mutex_acquire(app->freq_list_lock, FuriWaitForever);
snap->uplink_count = app->freq_list.count;
furi_mutex_release(app->freq_list_lock);
```
New shared fields are added to the `state_lock` block and to `UiSnapshot`, never as a bare global in a module.

**0.9.0 update.** The two radio fields `active_radio` and `ext_chip_version` are written once by the radio worker when it starts (`platform/vp_radio_hal.c`, under `state_lock`; since 1.1 a second time at a failover, by the same thread under the same lock, Q66) and read through `UiSnapshot.antenna`; `ext_lost_ms` (1.1) is written and read by the radio worker only (the export runs there); the "Antena" row is read-only, so no key handler writes them. The one data race ThreadSanitizer reported during the 0.9.0 work was in the test model, not in the app: the fault controls of the simulated external module (`so_stuck_high`, `dead_after`, `die_after_rssi`, and the access counter) were plain integers written by the scenario thread while the radio worker read them. They are `_Atomic` now (`tests/sim/sim.h`, `tests/sim/sim_ext_radio.inc`) and the three scenarios that change them while the worker runs (`ext_dies_mid_window`, `ext_dies_mid_run`, `ext_bus_stuck_mid_run`) finish with `0 failures` under TSan.

**1.1 update.** New fields and their class: `prefs` (the language and the siren tone) and `prefs_save_request` are shared under `state_lock` (written by the dispatcher thread from the settings list, the request consumed by the radio worker, which writes `settings.cfg`, Q71); `siren_tone_armed` is shared under `state_lock` (written by the radio worker with every siren, read by the buzzer thread, Q73); `last_siren_cooldown_ms` is radio-worker private (the pause of the siren that played); `calibrating_full` is shared (the calibration screen says which calibration runs). Every screen reads the language from `UiSnapshot.language`, taken with the rest of the snapshot.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'PYEND'
import re
from pathlib import Path
state = Path('law_enforcement_sniffer/platform/vp_state.h').read_text()
worker = Path('law_enforcement_sniffer/workers/vp_radio_worker.c').read_text()
private = state[state.index('radio worker private state'):state.index('shared state, protected by state_lock')]
for name in ('last_notify_tick', 'last_siren_tick', 'siren_played'):
    others = [str(p) for p in Path('law_enforcement_sniffer').rglob('*.c') if p.name not in ('vp_radio_worker.c', 'vp_radio_tx.c') and re.search(r'app->%s\b' % name, p.read_text())]
    print('PASS' if name in private and not others else 'FAIL', name, 'is worker-private; used elsewhere:', others)
txsrc = Path('law_enforcement_sniffer/workers/vp_radio_tx.c').read_text()
start = txsrc.index('tx_alert(VineApp* app')
body = txsrc[start:txsrc.index('\n}\n', start)]
print('PASS' if body.index('furi_mutex_release(app->state_lock)') < body.index('vp_alert_play(') else 'FAIL', 'the notification is queued after state_lock is released')
print('PASS' if not re.search(r'^(static\s+)?(bool|int|uint\w+|float)\s+\w+\s*(=|;)', ''.join(p.read_text() for p in Path('law_enforcement_sniffer').rglob('*.c')), flags=re.M) else 'FAIL', 'no mutable file-level variable in any module')
PYEND
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py tsan | tail -n 2
```
The TSan run takes a few minutes (it runs in real time, Q27) and must end with `0 failures` and `exit code 0`. A TSan report names both accesses; the fix is to move the field into the right class above, not to add a lock around the single access.

---

### Q36. The 30 seconds of silence after the siren: counted from the sound, not from the call, and not through `ALERT_COOLDOWN_MS`
**Problem**
After a siren there must be 30 s without the buzzer, counted strictly from the moment the sound has stopped, while `notification_message()` returns immediately.

**Symptoms & Logs**
The literal specification (`ALERT_COOLDOWN_MS = 1200U + 30000U = 31200U`, used by the existing notification gate) produces two wrong behaviors that are visible in the log:
```
12:00:00 ALERT TETRA UL 381012500 Hz, peak -88 dBm              <- normal detection, LED + vibration
12:00:04 (an extremely close terminal, peak -60 dBm, is NOT announced: the gate is closed until 12:00:31)
```
* one gate of 31.2 s for everything silences the LED and the vibration for 31 s as well, so an ordinary detection hides the extreme one that follows it;
* the 31.2 s start when the call is made, not when the sound stops: if the notification thread starts the sequence late, the silence is shorter than 30 s.

**Root Cause**
SDK facts (`applications/services/notification/notification_app_api.c`): `notification_message()` puts the sequence into a queue of 8 messages and returns at once (it waits only when the queue is full); the notification thread plays the sequence afterwards. So "the time of the call" is the earliest possible start of the sound, and `start + 1200 ms` is the earliest possible end. The app cannot observe the end of the sound (`notification_message_block()` would wait for it, but it blocks the radio worker for 1.2 s, Q37), so the pause is computed: `SIREN_COOLDOWN_MS = ALERT_SEQUENCE_MS (1200) + SIREN_END_SLACK_MS (100) + ALERT_PAUSE_MS (30000) = 31300 ms`. The 100 ms slack is a margin for the wake-up latency of the notification thread, not a measurement; the app queues at most one sequence per 1.5 s and the siren lasts 1.2 s, so the queue is normally empty when the siren is queued and the latency is a scheduling delay of the order of milliseconds.

Two independent clocks result: the LED / vibration alert keeps its own 1500 ms gate (`ALERT_COOLDOWN_MS`), the siren has `SIREN_COOLDOWN_MS` and is only ever played inside the first gate, so it is never queued behind another sequence.

**Code Solution**
```c
#define ALERT_COOLDOWN_MS  1500U                                   // LED / vibration: one per 1.5 s
#define ALERT_SEQUENCE_MS  1200U
#define ALERT_PAUSE_MS     30000U
#define SIREN_END_SLACK_MS 100U
#define SIREN_COOLDOWN_MS  (ALERT_SEQUENCE_MS + SIREN_END_SLACK_MS + ALERT_PAUSE_MS)
_Static_assert(SIREN_COOLDOWN_MS >= (ALERT_SEQUENCE_MS + ALERT_PAUSE_MS), "The pause must start after the sound has ended");

bool vp_siren_due(bool extreme, bool played_before, uint32_t now, uint32_t last_start, uint32_t cooldown_ticks) {
    if(!extreme) return false;
    if(!played_before) return true;                       // the first siren is never held back (tick 0 is not "recent")
    return vp_ticks_elapsed(now, last_start, cooldown_ticks);   // wrap-safe: (uint32_t)(now - last_start) >= cooldown
}
```
While the siren pause runs, an extreme signal still gets the normal LED + vibration alert every 1.5 s; only the buzzer is held back. The tick counter is 32 bit; `vp_ticks_elapsed()` subtracts before it compares, so the 49.7-day wrap is harmless (scenario `tick_wrap_alert`).

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I tests/probe_pure.py 'const uint32_t c = 31300U; CHECK(vp_siren_due(true, false, 0U, 0U, c)); CHECK(!vp_siren_due(true, true, c - 1U, 0U, c)); CHECK(vp_siren_due(true, true, c, 0U, c)); CHECK(!vp_siren_due(false, true, c * 2U, 0U, c)); CHECK(vp_siren_due(true, true, 10U, 0xFFFFFFFFU - (c - 11U), c)); CHECK(!vp_siren_due(true, true, 9U, 0xFFFFFFFFU - (c - 11U), c)); CHECK(SIREN_COOLDOWN_MS == 31300U); CHECK(ALERT_COOLDOWN_MS == 1500U);'
python3 -I tests/check_source_contracts.py | tail -n 1
SIM_SCENARIO=siren_extreme MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan | grep -E "^== |checks|exit code" | tail -n 3
```
`siren_extreme` keeps a -60 dBm carrier on the air and moves the simulated tick counter: it wraps between the first siren and the first re-alert, and later the clock jumps 22 s forward. It requires the first siren, then LED + vibration only (no second buzzer) at the 5 s re-alert and 22 s later, still inside the pause, and a second siren only afterwards, with at least `ALERT_PAUSE_MS` of silence after the end of the sound; the recorded gap is in TECHNICAL_GAPS 3.11. The mutation control that shortens the cooldown must make the static assertion or a logic check fail (Q38).


**1.1 update.** The pause follows the tone that played (Q73): `vp_siren_tone_cooldown_ms()` is the length of that sound + `SIREN_END_SLACK_MS` + `ALERT_PAUSE_MS`, 31,300 ms for the classic siren (unchanged) and 10,112 + 100 + 30,000 = 40,212 ms for the organ theme; the radio worker keeps the value of the siren it started (`last_siren_cooldown_ms`) and compares the next one against it, so 30 s of silence follow the end of either sound.

**0.9.0 update.** The pause is still counted from the end of the sound (`SIREN_COOLDOWN_MS` = 1,200 + 100 + 30,000 ms = 31,300 ms), but the sound now ends on its own thread: the radio worker computes the end from the start tick and never waits for the buzzer (Q46); the notification sequence only carries the lights and the vibration (Q37).

---

### Q40. Faster PMR446 detection: why the window shrinks to 6 ms and the tour stays per channel (no wideband measurement)
**Problem**
Finding out whether there is activity on the 16 PMR446 channels takes one tour: 16 x (window + settle + hop overhead), about
304 ms with the 16 ms window of 0.8.1. A transmission shorter than the time between two visits of its channel is reported late
or missed, and a carrier that is on only part of the time (DMR Tier I, TDMA) is hard to confirm. Two ways to be faster were
weighed: (a) one wideband measurement on 446.100 MHz with a 203 kHz (`MDMCFG4 = 0x87`) or 271 kHz (`0x67`) filter, so that no
hop is needed; (b) the same per-channel tour with a shorter window.

**Symptoms & Logs**
* The tour, from the constants: `RX_SETTLE_MS` 1 ms + window 16 ms + about 2 ms (idle, PLL calibration, flush, SPI) = about 19 ms
  per channel, x 16 = 304 ms (Q12 puts the hop overhead at about 3 ms; it is an estimate, not measured on a device).
* In the model below, a DMR-like carrier (60 ms frame, one burst of 27.5 ms) is confirmed only after 1.44 s on average with
  16 ms windows, and in 90 % of the 3 s transmissions; an FM carrier after 191 ms.
* Simulation, PMR mode: `PMR mode: 166 channel visits in 1200 ms (138 per second)`. With 16 ms windows the same scenario gives
  `69 channel visits in 1200 ms (57 per second)` and the check `>= 100` fails (mutation control `pmr-window-visits`).

**Root Cause**
1. *Wideband costs sensitivity by physics.* The CC1101 reports the power in its whole channel filter (DN505 / datasheet
   SWRS061: `BW = 26 MHz / (8 x (4 + CHANBW_M) x 2^CHANBW_E)`): `0xF7` = 58.0 kHz, `0x87` = 203.1 kHz, `0x67` = 270.8 kHz. A 12.5 kHz
   carrier inside the filter gives the same power, the noise grows by 10 log10(BW / 58.0) = **+5.4 dB** (0x87) or **+6.7 dB**
   (0x67): free-space range x 0.53 / x 0.46, with a path-loss exponent of 3.5 about x 0.70 / x 0.65. In addition: the information
   "one or two channels, not all of them" is lost (a broadband interferer looks like a PMR user); the edge channels (Ch 1 and 16,
   +-93.75 kHz from 446.100) sit near the -3 dB point of a 203 kHz filter and the datasheet gives no filter shape, so how much they
   lose is unknown; the per-channel median that makes the noise floor robust against one talking user (`worker_calibrate`) no
   longer exists (the single floor would be contaminated); and HYBRID mode would have to switch the filter between 58 kHz (TETRA)
   and wide (PMR): both exported ways to write registers (`furi_hal_subghz_load_custom_preset`, `furi_hal_subghz_load_registers`)
   start with `furi_hal_subghz_reset()`, the cost of that was not measured.
2. *The 4-group variant* (4 channels per 58 kHz filter, centers 446.025 / .075 / .125 / .175 MHz, so the outer channels sit
   +-18.75 kHz from the center) was dropped for the same reason: the filter shape is not in the datasheet, the attenuation figures
   quoted for it (-1.25 dB, -1.9 dB with +-10 ppm of the crystal, which is +-4.46 kHz at 446 MHz) could not be verified, a strong
   channel hides a weak one in its group, and the screen would show the group center instead of the channel.
3. *The tour is dominated by the window* (16 of 19 ms per channel), and PMR analog FM is a continuous carrier, so a window of
   6 samples is enough for `MIN_HITS = 2`. `RX_SETTLE_MS` stays 1 ms: DN505's response times (RX entry to the first valid
   RSSI) are quoted in the request as 0.6 - 0.76 ms at 2.4 kBaud (CC2500 examples) and are recalled the same way here; the document was not
   re-read in this work. They depend on the filter bandwidth and data rate; this preset runs at
   about 4.8 kBaud (`MDMCFG3 = 0x83`, `DRATE_E = 7`).
4. *The confirmation chain decides the TDMA case.* `DETECT_CONFIRM` = 3 consecutive windows, each at least 2 hits; any window with
   fewer hits breaks the chain. With 16 ms windows three windows take about 57 ms, longer than a 27.5 ms burst, so the chain only
   completes when a window happens to be cut short; with 6 ms windows three windows take about 27 ms and fit into a burst. The
   model (random start of the transmission, random TDMA phase, 4000 trials per row, 3 s transmissions, hop overhead 3 ms):

| Window | Signal | Alert latency, mean | median | 95 % | Alert within 3 s |
|---|---|---|---|---|---|
| 16 ms | FM, continuous | 191 ms | 192 ms | 329 ms | 100 % |
| 6 ms | FM, continuous | 91 ms | 92 ms | 157 ms | 100 % |
| 16 ms | DMR-like TDMA | 1440 ms | 1345 ms | 2807 ms | 90 % |
| 6 ms | DMR-like TDMA | 409 ms | 296 ms | 904 ms | 100 % |

   A tour of 16 x (6 + 3) ms = 144 ms (instead of 304 ms) is a 2.1 x gain for FM, about 3.5 x for TDMA. The first window of a
   transmission is evaluated after 9 ms, but the alert needs the confirmation: about 90 ms on average for FM, not 16 ms.
5. *Sensitivity is not free either.* Six samples instead of 16 make "at least 2 hits" harder for a signal near the threshold.
   Gaussian model (independent samples, 1 false alarm per hour as the design point; sigma = per-sample noise of the RSSI):

| sigma | same threshold: 50 % point | equal false-alarm rate: 50 % point | false alarms per hour at the old threshold |
|---|---|---|---|
| 1.0 dB | 0.73 dB worse | 0.36 dB worse | 0.005 (was 1) |
| 1.5 dB | 1.10 dB worse | 0.54 dB worse | 0.005 (was 1) |
| 2.0 dB | 1.47 dB worse | 0.72 dB worse | 0.005 (was 1) |

   So the change is not "0 dB": with unchanged thresholds a marginal signal needs about 1 dB more, and false alarms from noise fall
   by a factor of about 200, which can be spent by raising the sensitivity again (UP / DOWN);
   at equal false-alarm rate the loss is 0.4 - 0.7 dB. The calibration of the PMR floor uses the same window, so floor and
   detection use the same statistic (the peak of 6 samples). Real RSSI noise is not Gaussian; check on the device.
   Not verified: the hop overhead (3 ms), the real number of samples per window (`furi_delay_ms(1)` can return early, so at
   least 6), the real behavior of DMR radios (burst length, slot use), the filter edge, false alarms in a real environment.

**Code Solution**
```c
// core/vp_config.h
#define SCAN_WINDOW_MS    16U
#define PMR_WINDOW_MS     6U      // was 16U (0.8.1)
#define MONITOR_WINDOW_MS 60U
#define SAMPLE_DELAY_MS   1U
#define RX_SETTLE_MS      1U      // unchanged: DN505 0.6 - 0.76 ms (as quoted, not re-read)
_Static_assert(PMR_WINDOW_MS >= (2U * MIN_HITS * SAMPLE_DELAY_MS), "PMR window must hold at least 2 x MIN_HITS samples");
_Static_assert(PMR_WINDOW_MS <= SCAN_WINDOW_MS, "PMR carriers are continuous: the PMR window must not be longer than the scan window");
```
The bounds are written with the constants they depend on, not with 4 and 16, so that changing `MIN_HITS` or `SAMPLE_DELAY_MS`
moves the lower bound with it. The upper bound keeps the PMR window from drifting above the generic scan window; a deliberate
longer window (for slower TDMA) needs the assert and this entry changed together.

**Verification & Debugging Loop**
```bash
grep -q '#define PMR_WINDOW_MS     6U' law_enforcement_sniffer/core/vp_config.h && echo "PASS PMR window 6 ms" || echo "FAIL PMR window"
grep -q 'PMR_WINDOW_MS >= (2U \* MIN_HITS \* SAMPLE_DELAY_MS)' law_enforcement_sniffer/core/vp_config.h && echo "PASS lower bound tied to MIN_HITS" || echo "FAIL lower bound"
grep -q '#define RX_SETTLE_MS      1U' law_enforcement_sniffer/core/vp_config.h && echo "PASS settle 1 ms" || echo "FAIL settle"
python3 -I tests/probe_pure.py 'CHECK(vp_window_ms_for_kind(KindPmr) == 6U && vp_window_ms_for_kind(KindDownlink) == 16U && vp_window_ms_for_kind(KindUplink) == 60U);'
python3 -I - <<'EOF'
import math
bw = lambda e, m: 26e6 / (8 * (4 + m) * 2 ** e)
f7, h87, h67 = bw(3, 3), bw(2, 0), bw(1, 2)          # MDMCFG4 high nibble: E = bits 7:6, M = bits 5:4 (0xF7 = 0xF5 since 2.0, Q87)
d87, d67 = 10 * math.log10(h87 / f7), 10 * math.log10(h67 / f7)
print('BW 0xF7 %.1f kHz, 0x87 %.1f kHz, 0x67 %.1f kHz; noise +%.1f dB / +%.1f dB' % (f7 / 1e3, h87 / 1e3, h67 / 1e3, d87, d67))
ok = abs(f7 - 58036) < 5 and abs(h87 - 203125) < 5 and abs(h67 - 270833) < 5 and abs(d87 - 5.44) < 0.02 and abs(d67 - 6.69) < 0.02
print('PASS' if ok else 'FAIL', 'filter bandwidths and the noise penalty of a wideband measurement')
EOF
python3 -I - <<'EOF'
import random, statistics
def trial(w, o, kind, rng, need=3, dur=3000.0):
    sig = rng.randrange(16); start = rng.uniform(0, 16 * (w + o)); phase = rng.uniform(0, 60.0)
    on = lambda t: t >= start and t < start + dur and (kind == 'fm' or ((t - phase) % 60.0) < 27.5)
    t = 0.0; ch = 0; confirm = 0
    while t < start + dur + 5000:
        while True:
            hits = sum(on(t + o + k) for k in range(w)) if ch == sig else 0
            t += o + w
            above = hits >= 2
            confirm = confirm + 1 if above else 0
            if above and confirm >= need: return t - start
            if not (above and confirm < need): break
        ch = (ch + 1) % 16
    return None
def run(w, kind, n=4000):
    rng = random.Random(1); r = [trial(w, 3, kind, rng) for _ in range(n)]
    ok = [x for x in r if x is not None and x <= 3000]
    return len(ok) / n, statistics.mean(ok)
fm16, fm6, td16, td6 = run(16, 'fm'), run(6, 'fm'), run(16, 'tdma'), run(6, 'tdma')
for name, v in (('FM 16 ms', fm16), ('FM 6 ms', fm6), ('TDMA 16 ms', td16), ('TDMA 6 ms', td6)):
    print('%-10s alert within 3 s: %5.1f %%, mean latency %5.0f ms' % (name, v[0] * 100, v[1]))
print('PASS' if fm6[1] < 0.6 * fm16[1] and td6[0] > 0.99 and td6[1] < 0.5 * td16[1] and td16[0] < 0.97 else 'FAIL', 'the 6 ms window is faster for FM and confirms TDMA far better')
EOF
python3 -I - <<'EOF'
from statistics import NormalDist
N = NormalDist()
ge2 = lambda n, p: 1 - (1 - p) ** n - n * p * (1 - p) ** (n - 1)
def bis(f, lo, hi):
    for _ in range(80):
        mid = (lo + hi) / 2
        lo, hi = (lo, mid) if f(mid) > 0 else (mid, hi)
    return (lo + hi) / 2
def thr(n, w):                                   # threshold (in sigma) for 1 false alarm per hour, 3-window chain
    visits = 3.6e6 / (w + 3); pw = (1.0 / visits) ** (1 / 3)
    return N.inv_cdf(1 - bis(lambda q: ge2(n, q) - pw, 1e-9, 0.5))
def p50(n, t): return bis(lambda L: ge2(n, N.cdf(L - t)) ** 3 - 0.5, -5, 15)
t16, t6 = thr(16, 16), thr(6, 6)
same = (p50(6, t16) - p50(16, t16)); equal = (p50(6, t6) - p50(16, t16))
fa = (3.6e6 / 9) * ge2(6, N.cdf(-t16)) ** 3
print('sigma-normalized loss: same threshold %.2f sigma, equal false alarms %.2f sigma, false alarms/h at the old threshold %.3f' % (same, equal, fa))
print('PASS' if 0.4 < same < 0.9 and 0.15 < equal < 0.6 and fa < 0.02 else 'FAIL', 'about 1 dB (sigma 1.5 dB) worse at the same threshold, about 0.5 dB at equal false alarms')
EOF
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
   (`SONAR_PULSE_MS` = 50 ms); it never sleeps in the worker and never uses `notification_message_block()` (a source contract forbids it, Q15).
4. *Time.* By calculation about 1.7 s for a quick run and 16 s for a full one, plus the confirmations: the 200 uplink windows of 60 ms dominate.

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
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/*.c -o "$d/p" && "$d/p"
```
Host simulation: `full_calibration`, `quit_in_calibration`, `sonar_startup`, `sonar_policy`. If the bar jumps back, a phase was published with a
`done` smaller than the one before; if the pulses delay the sampling, a sleep or a blocking notification crept into
`workers/vp_calibration.c`.

---

### Q48. Two radios behind one HAL: detect the AIO / E07 module, prove the reset, never let a lost chip look like a measurement
**Problem**
The Flipper Zero AIO board (V1.4) carries an Ebyte E07 CC1101 module with its own antenna, wired to the GPIO header. The app must use that module when it is present and the Flipper's internal CC1101 otherwise, without a setting, without removing any existing logic, and with the same measurement loop. The firmware's `furi_hal_subghz_*` calls are bound to the internal chip (they use the internal SPI handle),
so the external chip needs its own driver for exactly the calls the measurement loop makes. The hard parts: (1) the chip-select pin of the module is not known for certain (the photos of the board do not show it; the request says PC3 for CS and PB2 for GDO0, which is the "SpiExtra" wiring of Momentum, while the standard external bus uses PA4); (2) a missing module reads zeros or ones, not an error;
(3) a module that another program left configured must be proven reset; (4) a module that disappears mid-run reads raw 0, which decodes as -74 dBm, a believable level that would raise alerts.

**Symptoms & Logs**
```
External CC1101 answered on CS=PA4 (pin 4): VERSION 14            # or CS=PC3 (pin 7)
External CC1101: GDO0 on PB2 seen (EXTI ok)                      # or: NOT seen (RSSI works without it)
Radio: external CC1101                                            # or: Radio: internal CC1101 (no external module answered)
...
External CC1101: SRES not accepted
External CC1101: no valid VERSION after the reset (read 00)
External CC1101: the reset did not take effect (IOCFG0 reads 12, expected 3F)
External CC1101: register 10 reads 67, written F7
External CC1101: RSSI read failed (no further access errors are logged)     # one line, however long the module stays away
External CC1101 released, 4127 failed accesses                              # at the exit
```
The settings list shows the read-only row `Antena: Interna / Externa` (ASCII: the screen font has no "ă"), and the header of every Markdown report carries the antenna (`Internă` or `Externă`). The state structure of this app is `VineApp` (the request called it `VpState`): it carries `VpRadioSource active_radio` and `uint8_t ext_chip_version`, both written once under `state_lock` after the detection.

**Root Cause**
1. *Numbers in core, bytes in platform.* `core/vp_cc1101.c` (pure) knows every address, header, status decoding, the preset and the frequency word (Q49); `platform/vp_radio_hal.c` only moves bytes. The HAL exposes `vp_radio_hal_init / deinit / is_frequency_valid / idle / set_frequency / flush_rx / rx / get_rssi`; each call branches on `active_radio` (one decision at the start; up to 1.0 **no switching while the app ran**, since 1.1 one failover to the internal chip when the module is lost for good, Q66).
   The internal path is exactly what it was: `furi_hal_subghz_*` with the same 46-byte preset. Everything that is not a radio call (scheduler, detector, report) is unchanged.
2. *A probe that cannot hurt.* `wiring_at(0)` = CS on PA4 (`furi_hal_spi_bus_handle_external`); `wiring_at(1)` = CS on PC3 (`..._external_extra`) with PA4 held high so another SPI device on the bus is not selected. The first probe is a **read of the VERSION status register** only (with the burst bit, Q49): `0x14` or `0x04` is a CC1101, `0x00` / `0xFF` (an empty or stuck bus) and everything else is not, and nothing is written to a bus that did not answer.
   PA4 is probed first because on some E07 modules PC3 also switches the amplifier: PC3 is never driven unless it is the chip select of a module that already answered (control `hal-pc3-driven`). Every access waits at most `READY_TIMEOUT_US` (5 ms) for the chip to pull SO low (crystal running); a bus transfer that never completes is bounded by the HAL's own 250 ms timeout. Since 1.1 these SPI primitives live in `platform/vp_cc1101_spi.c`, and the 5 V of pin 1 is switched on before the probe (Q65).
3. *The reset is proven, not assumed.* After SRES the VERSION must still read valid **and** IOCFG0 must read `0x3F` (the reset value; after a program has configured the chip it is almost never that). A module that ignores SRES while it holds a foreign configuration is refused (scenarios `ext_foreign_config`, `ext_sres_ignored`). Then the 18 register pairs of the preset are written and **read back**, PATABLE is written in burst, and IOCFG2 goes high-Z (up to 1.0) or, since 1.1, to a constant 1: GDO2 high, the receive level of the firmware's driver (Q65).
4. *GDO0 is checked, not required.* IOCFG0 is set to "constant 0", PB2 is bound to its EXTI line (rising), IOCFG0 is switched to "constant 1" through the inversion bit, and the edge must arrive within 2 ms; then IOCFG0 returns to high-Z, the callback is removed and PB2 goes back to analog (no callback stays bound; control `hal-exti-left-bound`).
   The result is logged and does not decide anything: RSSI is read over SPI, so a module whose GDO0 is not wired to PB2 still measures (`ext_no_gdo0`). The chip ends in IDLE.
5. *Lost chip = no measurement, not -74 dBm.* `vp_radio_hal_get_rssi()` returns the value only when the last `rx()` succeeded **and** the status byte of the RSSI read itself says RX; a chip that went away answers zeros, whose status says IDLE. Otherwise it returns `RSSI_NONE_DBM` (-127, "not measured"), which the radio layer, the detector, the calibration and the report treat as no data, and `ext_failed()` logs one line.
   The next successful `rx()` makes the module the radio again: the app resumes by itself when the module comes back within 5 s; since 1.1 a module silent for longer is replaced by the internal chip (Q66). A failure at start (any step above) powers the module down, gives the pins back and uses the internal chip.
6. *Threads and shutdown.* Only the radio worker touches `hal` (the EXTI callback only increments a volatile counter during the self-test). At the exit the external chip goes to IDLE and then SPWD (power-down is accepted in IDLE only), the SPI bus is deinitialized (CS back to analog) and PA4 is released if it was held; the internal chip is idled and put to sleep as before.
7. *Honesty about the hardware.* None of this has run on a real AIO board. The only real data points are the datasheet, the firmware sources and the user's statement of PC3 / PB2; both wirings are probed because the photos cannot settle it. A persistent GDO0 binding (not just a self-test) is a candidate for 0.9.1.

**Code Solution**
```c
// platform/vp_radio_hal.c: the order of the probe, and what a lost chip returns
static Wiring wiring_at(size_t index) {
    if(index == 0U) return (Wiring){&furi_hal_spi_bus_handle_external, NULL, "CS=PA4 (pin 4)"};   // PC3 left alone
    return (Wiring){&furi_hal_spi_bus_handle_external_extra, &gpio_ext_pa4, "CS=PC3 (pin 7)"};     // PA4 held high
}

float vp_radio_hal_get_rssi(VineApp* app) {
    if(!is_external(app)) return furi_hal_subghz_get_rssi();
    if(!hal.rx_ready) return RSSI_NONE_DBM;
    uint8_t raw = 0U, status = 0U;
    // A chip that went away answers with zeros: the status byte then says "IDLE", never "RX".
    if(!vp_cc1101_spi_read(hal.spi, vp_cc1101_header_read_status(VP_CC1101_STATUS_RSSI), &raw, &status) ||
       (vp_cc1101_status_state(status) != VpCc1101StateRx)) {
        ext_failed("RSSI read");
        return RSSI_NONE_DBM;
    }
    ext_alive(); // 1.1: an RX status is a proof of life (Q66)
    return vp_cc1101_rssi_dbm(raw);
}
```

**Verification & Debugging Loop**
The host simulation models the module as a chip with the protocol rules of the CC1101 and of the firmware (Q50): a violation aborts the run, so a scenario that passes also proves that the app speaks the protocol. The block runs the module on each wiring, the empty header and a foreign chip on the bus (about 15 s each), and then compares the numbers of the driver with the firmware's own headers.
```bash
set -o pipefail
for s in ext_pa4 ext_pc3 ext_absent ext_wrong_version; do
  out=$(SIM_SCENARIO=$s MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { echo "FAIL $s"; printf '%s\n' "$out" | tail -n 6; exit 1; }
  printf '%s\n' "$out" | grep -E ' 0 failures$' | sed "s/^/$s: /"
done
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_cc1101_constants.py | tail -n 1
```
When the module is not found on the device, read the log in this order: since 1.1 the line `External module: 5 V on the GPIO header ...` (Q65), then the `answered on CS=...` line (no line = nothing answered on either wiring: check power, the SPI wires and the CS pin of your board), then `no valid VERSION` / `reset did not take effect` (a module that answers but is not a clean CC1101 or whose reset line is held), then `register .. reads ..` (a bus that corrupts data: shorten the wires). The remaining ones are the self-test of GDO0 and the one-line error of a lost module.

---

### Q52. The crash breadcrumb: what "the last run died inside X" can and cannot say
**Problem**
A BusFault restarts the Flipper and leaves nothing behind that the app can read: no register, no log of the dead run, no message. Without a record the same fault repeats at every start, and the owner has only a device that restarts. The app needs a way to learn, at the next start, which risky operation was running when the previous run ended, and to keep that operation switched off until the owner decides otherwise.

**Symptoms & Logs**
* After a crash, in the log (CLI `log`) at the next start:
  `The previous run did not finish (in flight: radio probe); crash #1` and, when a feature is switched off, `Safe mode, switched off: radio probe (delete /ext/apps_data/law_enforcement_sniffer/lastrun.txt to re-enable)`. A later clean run says `Safe mode from an earlier crash, switched off: ...`.
* The probes say what they skipped: `RADIO: the external CC1101 probe is skipped (safe mode after a crash)`, `MOTION: the I2C probe is skipped (safe mode after a crash)`, `BUZZER: the siren sound is off (safe mode after a crash)`; the report row says `Failed` with the text `Off after a crash`.
* Section 7 of every report: `Rulări anterioare întrerupte`, `Operațiile în curs la ultima întrerupere`, `Funcții dezactivate (mod sigur)`.
* The file: `/ext/apps_data/law_enforcement_sniffer/lastrun.txt`, one line, for example `VP1 a=00 q=02 l=03 c=1`.

**Root Cause**
1. *A write-ahead record of risk.* `platform/vp_diag.c` rewrites the one-line file whenever the set of "operations in flight" changes: `vp_diag_enter(op)` before the operation, `vp_diag_leave(op)` after it. The operations are the ones that touch hardware or the card: `01` start, `02` probe of the external CC1101, `04` probe of the accelerometer, `08` siren, `10` report export, `20` exit. A clean exit clears `a`.
2. *The decision is pure code.* `core/vp_safemode.c` parses and formats the line (strictly: another version, a missing newline, a bit outside the six, a count above 99, trailing text: all ignored, never guessed) and decides: a non-empty `a` at the start is a crash; it becomes `l`, the quarantinable operations (`02`, `04`, `08`, `10`) join `q`, the counter grows (saturating at 99) and `a` starts empty. A crash in the start or in the exit is recorded and switches nothing off: there is nothing to switch off.
3. *Switched off means.* The internal CC1101 is used and the GPIO header is not touched (`02`); no motion thread work, hence no shake gesture (`04`); no siren sound, the LEDs and the vibration still alert (`08`); no report is written (`10`).
4. *The file is a leaf.* One private mutex serializes the writes (it is held across the short, best-effort write, nothing else is acquired under it, it is never taken while `state_lock` or `freq_list_lock` is held); every storage error is ignored, because the diagnostics must never be the reason for a failure.
5. *What it cannot do.* It covers six operations; a crash in a draw callback, the GUI thread, an input callback or the notification service is not located by it. A power loss, a pulled battery or a reset by qFlipper during an operation looks like a crash and switches the feature off (a false positive: delete the file). It tells **where** the run ended, never **why**: only the registers of the fault do (Q57).

**Code Solution**
```c
// workers/vp_radio_worker.c: the riskiest step of the start-up is a recorded operation
static void worker_start_radio(VineApp* app) {
    const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && !vp_diag_quarantined(VpOpRadioProbe);
    if(probe) vp_diag_enter(VpOpRadioProbe);
    vp_radio_hal_init(app, probe);
    if(probe) vp_diag_leave(VpOpRadioProbe);
}

// core/vp_safemode.c: what the start of a run makes of what the previous run left
VpBreadcrumb vp_breadcrumb_recover(VpBreadcrumb previous);   // active != 0 -> last_crash = active, quarantine |= active & VP_OP_QUARANTINABLE, crashes++
```

**Verification & Debugging Loop**
The block runs the pure logic: a run that dies inside the radio probe writes `VP1 a=03 q=00 l=00 c=0`, the next start records crash #1 in (start, radio probe) and switches off the radio probe, a clean end changes nothing, a crash in the start switches nothing off, the counter saturates, and ten kinds of garbage are ignored. The simulation scenarios `diag_clean_run`, `diag_crash_radio_probe`, `diag_crash_motion_probe`, `diag_crash_siren`, `diag_crash_export`, `diag_crash_boot_exit`, `diag_garbage`, `diag_saturation`, `diag_live_export` and `diag_live_siren` write a breadcrumb as a dead run would have left it, start the whole app and check the log, the screen, the speaker, the SPI / I2C calls and the file after the exit
(`MOMENTUM_DIR=... SIM_SCENARIO=diag_crash_export python3 tests/run_simulation.py asan`).
To switch the features on again after a repair or a false positive, delete the file: `storage remove /ext/apps_data/law_enforcement_sniffer/lastrun.txt` in the CLI, or use the file manager of the Flipper or qFlipper.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q52-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_safemode.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    char line[VP_BREADCRUMB_LINE_MAX];
    /* a run that enters the start and the probe of the external CC1101 and dies inside it */
    VpBreadcrumb run = {0};
    run = vp_breadcrumb_enter(run, VpOpBoot);
    run = vp_breadcrumb_enter(run, VpOpRadioProbe);
    CHECK(vp_breadcrumb_format(&run, line, sizeof line) > 0 && !strcmp(line, "VP1 a=03 q=00 l=00 c=0\n"));
    printf("on the card: %s", line);
    /* the next start reads the line, finds a non-empty `a`, records the crash and switches the probe off (the start itself cannot be) */
    VpBreadcrumb read = {0};
    CHECK(vp_breadcrumb_parse(line, strlen(line), &read));
    VpBreadcrumb next = vp_breadcrumb_recover(read);
    CHECK(next.active == 0 && next.last_crash == 0x03 && next.quarantine == VpOpRadioProbe && next.crashes == 1);
    CHECK(vp_quarantined(&next, VpOpRadioProbe) && !vp_quarantined(&next, VpOpSiren) && !vp_quarantined(&next, VpOpBoot));
    char ops[64]; vp_ops_text(next.last_crash, ops, sizeof ops);
    CHECK(!strcmp(ops, "start, radio probe"));
    char off[64]; vp_ops_text(next.quarantine, off, sizeof off);
    printf("recovered: crash #%u in (%s), switched off: %s\n", (unsigned)next.crashes, ops, off);
    /* a clean end leaves nothing in flight, so the next start changes nothing */
    VpBreadcrumb clean = vp_breadcrumb_leave(vp_breadcrumb_leave(run, VpOpRadioProbe), VpOpBoot);
    CHECK(clean.active == 0 && vp_breadcrumb_recover(clean).crashes == 0);
    /* a crash in the start or in the exit is recorded but nothing can be switched off */
    VpBreadcrumb boot = {0}; boot.active = VpOpBoot;
    VpBreadcrumb after_boot = vp_breadcrumb_recover(boot);
    CHECK(after_boot.crashes == 1 && after_boot.quarantine == 0 && after_boot.last_crash == VpOpBoot);
    /* the counter saturates instead of wrapping */
    VpBreadcrumb many = {0, 0, 0, VP_CRASH_COUNT_MAX}; many.active = VpOpSiren;
    CHECK(vp_breadcrumb_recover(many).crashes == VP_CRASH_COUNT_MAX);
    /* the parser is strict: anything that is not exactly this version's line is ignored, never guessed */
    static const char* const garbage[] = {
        "", "VP1", "VP1 a=03 q=00 l=00 c=0", "VP2 a=03 q=00 l=00 c=0\n", "VP1 a=0x q=00 l=00 c=0\n", "VP1 a=03 q=00 l=00 c=100\n",
        "VP1 a=40 q=00 l=00 c=0\n", "VP1 a=03 q=00 l=00 c=0\nextra\n", "VP1 a=03 q=00 l=00 c=\n", "\xFF\xFE\xFD",
    };
    for(size_t i = 0; i < sizeof garbage / sizeof garbage[0]; i++) {
        VpBreadcrumb out = {7, 7, 7, 7};
        CHECK(!vp_breadcrumb_parse(garbage[i], strlen(garbage[i]), &out) && out.active == 7 && out.crashes == 7);
    }
    /* a capacity that is too small writes nothing */
    CHECK(vp_breadcrumb_format(&run, line, 8U) == 0);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: crash recorded, quarantine decided, clean end changes nothing, garbage ignored\n", n);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_safemode.c law_enforcement_sniffer/core/vp_util.c -o "$d/p" && "$d/p"
```

---

### Q53. A BusFault at start-up: what the log of the dead run can still say (staged lines and stack watermarks)
**Problem**
The Flipper restarts at a BusFault. Whatever the app held in RAM is lost; the only thing that survives is what already reached the serial / CLI log. An unstructured log ("Radio: internal CC1101") says that something worked, not **how far** the start got, so a crash between two lines cannot be placed. A second question hides behind the first: was the stack of a thread almost used up when it died? A function with a small frame does not prove that a whole call chain is small, and the reviewed Momentum build has `configCHECK_FOR_STACK_OVERFLOW 0`, so the kernel would not name an overflow.

**Symptoms & Logs**
Run `log` in the CLI over USB before starting the app and keep the output until the reboot. A start that reached the dispatcher looks like this (the numbers are a plausible example; only a device can supply real ones):
```
BOOT 00: entry
STACK main entry: free watermark=3920 B
BOOT 01: before the application is allocated
BOOT A: allocating VineApp
...
BOOT W: buzzer thread allocated
RADIO 00: worker entry
STACK radio entry: free watermark=3700 B
RADIO: before the external SPI probe
Radio: internal CC1101 (no external module answered)
RADIO 01: the radio is decided
```
**The last `BOOT` / `RADIO` / `MOTION` line that appears is the last stage that completed: the fault is in the code that follows it.** `STACK <place>: free watermark=N B` is the least free stack the current thread has had so far.

**Root Cause**
1. *Nothing else survives.* A BusFault is not a Furi crash with a message: it is a hardware exception, and the restart is immediate. The log line must be written **before** the risky step, not after it.
2. *Stages are cheap and ordered.* `VP_BOOT(stage, text)` in `platform/vp_diag.h` is one call of `vp_diag_stage()`: a `FURI_LOG_I` and, since 0.9.2, a flushed line of the run trace on the card (Q59: with no cable connected the serial log is lost, the trace is not). `app/vp_app.c` marks the 23 steps of `vp_app_alloc()` and `vp_app_run()` with `A` ... `W` (the uplink list, the report, the notification service, the four views, the dispatcher, the GUI record, the three threads); `law_enforcement_sniffer.c` marks `00`, `01`, `99`, `100`, `101`; the workers mark `RADIO 00 / 01`, `MOTION 00 / 01` and the HAL says `RADIO: before the external SPI probe` before the first SPI access.
3. *A watermark is a measurement, not an estimate.* `vp_diag_log_stack(place)` (a macro in 0.9.1) prints `furi_thread_get_stack_space()` of the current thread: the minimum free stack the thread has had since it started. It is logged at the entry of every thread and around the probes, and section 7 of every report repeats the two numbers that matter (radio worker, main thread). The static check of Q56 predicts a chain; the watermark says what actually happened.
4. *An allocation failure is not a BusFault.* Momentum's allocator ends a failed allocation in `furi_check(pvReturn, "out of memory")` (`furi/core/memmgr_heap.c`, audit VP-AUD-008): a crash **with that text**. The heap numbers of section 7 (`Heap liber la export`, `Heap liber minim de la pornire`, `Cel mai mare bloc liber`) show how much room is left.
5. *What the lines cannot say.* They place the crash between two lines of the start-up; they say nothing about a crash later, in a draw callback or in the GUI thread, and nothing about its cause. The cause is in the registers (Q57).

**Code Solution**
```c
// platform/vp_diag.h
#define VP_BOOT(stage, text) vp_diag_stage("BOOT " stage ": " text) // serial log + the run trace on the card (0.9.2)
void vp_diag_log_stack(const char* place); // "STACK <place>: free watermark=N B", from furi_thread_get_stack_space() of the current thread

// app/vp_app.c: the line is written BEFORE the step it names
VP_BOOT("T", "before radio thread allocation");
app->radio_thread = furi_thread_alloc_ex("VineRadio", 4096, vp_radio_worker, app);
VP_BOOT("U", "radio thread allocated");
```

**Verification & Debugging Loop**
The first part of the block checks the source: the 23 stages are consecutive letters in file order, the entry point has its five stages, every worker logs its watermark at the entry, and the HAL says what it is about to do before the first SPI access. The second part runs the simulation scenario in which the previous run died inside the probe of the external CC1101: the probe is skipped, the internal radio measures and the crash is recorded.
When a crash is reported, send **the last twenty lines of the log, the content of `lastrun.txt` and the file `*.md` of the previous successful run** (section 7 has the numbers). Compare the last stage with the list above, then go to Q57 for the registers.
```bash
set -o pipefail
python3 -I - <<'EOF'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer/app/vp_app.c').read_text()
stages = re.findall(r'VP_BOOT\("([A-Z])", "([^"]+)"\)', app)
letters = [s for s, _ in stages]
ok = letters == list('ABCDEFGHIJKLOPQRSTUV')   # 2.0: N (the splash view) is gone; 2.1: M (the frequency editor) too; the codes are B<letter> (Q86)
print('PASS' if ok else 'FAIL', f'vp_app.c: {len(letters)} BOOT stages {letters[0]}..{letters[-1]}, in file order: {ok}')
entry = Path('law_enforcement_sniffer/law_enforcement_sniffer.c').read_text()
ids = re.findall(r'VP_BOOT\("(\d+)"', entry)
ok = ids == ['00', '01', '99', '100', '101']
print('PASS' if ok else 'FAIL', f'law_enforcement_sniffer.c: stages {ids}')
for path, entry_fn in (('law_enforcement_sniffer/workers/vp_radio_worker.c', 'vp_radio_worker'),):   # 2.0: the only worker of the start
    text = Path(path).read_text()
    body = text[text.index('int32_t ' + entry_fn + '(void*'):]
    ok = 'VP_STACK("S10"' in body[:900]
    print('PASS' if ok else 'FAIL', f'{entry_fn}: logs its stack watermark at the entry (S10)')
hal = Path('law_enforcement_sniffer/platform/vp_radio_hal.c').read_text()
ok = 'VP_STAGE("RPE", "before the external SPI probe")' in hal
print('PASS' if ok else 'FAIL', 'vp_radio_hal.c: a line before the first SPI access of the probe')
EOF
# the simulation: the previous run died inside the probe of the external CC1101 -> the probe is skipped, the internal radio measures, the crash is recorded
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" SIM_SCENARIO=diag_crash_radio_probe python3 -I tests/run_simulation.py asan 2>&1 | tail -n 4
```

---

### Q54. Two build switches for the riskiest probes, and a build in which they are really gone
**Problem**
The two pieces of code that touch hardware the app does not own are the probe of an external CC1101 on the GPIO header (SPI bus handle, GPIO setup of PA4 / PC3 / PB2, an EXTI binding for the GDO0 self-test) and the probe of an accelerometer on the external I2C bus. Both run at every start. For the hardware bisection of a BusFault (Q57, README 9.4) the tester must be able to take **one** of them out of the start-up with **one** change and without touching anything else, and the build in which they are out must be tested like any other.

**Symptoms & Logs**
* With `VP_ENABLE_EXTERNAL_CC1101_PROBE 0`: `RADIO: the external CC1101 probe is skipped (switched off at build time)` and `Radio: internal CC1101 (no external module answered)`; the pins PA4, PB2, PC3 stay analog (as the firmware left them) and no SPI bus handle is initialized.
* With `VP_ENABLE_MOTION_PROBE 0`: `MOTION: the I2C probe is switched off at build time`, `MOTION 01: probe done, sensor not found`; the I2C bus is never acquired by the app and the status row shows `ACC:-`.
* A value other than 0 or 1: the build stops with `The probe switches are 0 or 1`.

**Root Cause**
1. *One switch per risk, a default that keeps the behaviour.* Both are `#ifndef` / `#define ... 1` in `core/vp_config.h`; the shipped build is unchanged.
2. *A constant condition, not `#if`.* The probe code is compiled and type-checked in **every** build: `const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && probe_external;`. With `#if` the disabled variant would be code that nobody compiles, and the first build that enables it would fail on an old mistake. The compiler removes the dead branch.
3. *One more reason to skip, the same path.* The switch and the safe mode of Q52 both reach the same `probe` boolean, so the code that runs with the probe off is the code that already ran in the safe-mode tests.
4. *The off build is a test target.* `tests/run_simulation.py noprobe` compiles the whole app with both switches at 0 and runs the scenario `probes_off`, which fails if a single SPI, GPIO or I2C call of the probes happens (the fake HAL aborts on an unexpected access).
5. *A guard against a typo.* `_Static_assert` accepts only 0 and 1, so `=2` or an empty value can never be read as "on" by accident.

**Code Solution**
```c
// core/vp_config.h
#ifndef VP_ENABLE_EXTERNAL_CC1101_PROBE
#define VP_ENABLE_EXTERNAL_CC1101_PROBE 1 // 0 = never probe the external CC1101 on the GPIO header: the internal radio is used
#endif
_Static_assert((VP_ENABLE_EXTERNAL_CC1101_PROBE == 0 || VP_ENABLE_EXTERNAL_CC1101_PROBE == 1) &&
               (VP_ENABLE_MOTION_PROBE == 0 || VP_ENABLE_MOTION_PROBE == 1), "The probe switches are 0 or 1");

// platform/vp_radio_hal.c: a constant condition; the loop runs only when the probe is on
const bool probe = (VP_ENABLE_EXTERNAL_CC1101_PROBE != 0) && probe_external;
for(size_t index = 0; probe && (index < WIRING_COUNT) && !external; index++) { /* ext_try(...) */ }
```
To use a switch on the device: change the `#define` line in `core/vp_config.h`, rebuild with `./fbt fap_law_enforcement_sniffer`, keep the debug ELF of that build, and write the setting down with the result of the round (README 9.4).

**Verification & Debugging Loop**
The block compiles `core/vp_config.h` with each switch at 0 and 1 (it must compile) and at 2 (it must be refused), then runs the whole simulation with both probes compiled out. If `probes_off` fails, the failing line names the HAL call that still happened; the usual cause is a new call that was placed before the `probe` condition.
```bash
set -o pipefail
for flag in VP_ENABLE_EXTERNAL_CC1101_PROBE; do
    for value in 0 1; do
        if echo '#include "core/vp_config.h"' | gcc -std=gnu2x -fsyntax-only -I law_enforcement_sniffer -D$flag=$value -x c - 2>/dev/null; then
            echo "PASS $flag=$value compiles"
        else
            echo "FAIL $flag=$value does not compile"
        fi
    done
    # only 0 and 1 are meaningful: anything else is refused by a _Static_assert, never silently read as "on"
    if echo '#include "core/vp_config.h"' | gcc -std=gnu2x -fsyntax-only -I law_enforcement_sniffer -D$flag=2 -x c - 2>/dev/null; then
        echo "FAIL $flag=2 was accepted"
    else
        echo "PASS $flag=2 is refused at compile time"
    fi
done
# the whole application with the probe compiled out: the scenario proves that no SPI or GPIO access of the probe happens
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py noprobe 2>&1 | tail -n 4
```

---

### Q59. The app crashes at start-up and nothing is on the card: the run trace ("flight recorder")
**Problem**
The owner's 0.9.1 crashed at start-up on the device. The staged `BOOT` lines of 0.9.1 go to the Furi log, which is the USB serial port and nothing else; the firmware's crash screen shows only the name of the fault (`furi_crash` prints the registers to the serial port too, and keeps one pointer in the RTC); the breadcrumb `lastrun.txt` says *which of six operations* was in flight ("01 = the start", as a whole). With no cable and no terminal connected nothing readable was left: the question "where did it die?" had no answer, and the right question for the author was "why did the app not write something to the card?". It should have: a BusFault resets the MCU and the RAM is lost, so the card is the only place that survives. (The cause of that crash was then found by reading the firmware: Q60. The trace stays in the app: it is what makes the next crash readable, and its heap and stack numbers are the first measurements of the app on a device.)

**Symptoms & Logs**
After a crash and a reboot, `/ext/apps_data/law_enforcement_sniffer/` holds a file `trace.txt` (the run that died left it there: it exists only while a run is in progress). **Its last line is the last point the app reached.** An example of what such a file looks like (the numbers are an illustration of the format, not a measurement: no real crash trace exists yet):
```
[11 ms, heap 118344 B] Vine Politia PRO 0.9.2: run trace. The LAST line is the last point this run reached.
[13 ms, heap 118344 B] BOOT 00: entry
[14 ms, heap 118344 B] STACK main entry: free watermark=3920 B
[15 ms, heap 118344 B] BOOT 01: before the application is allocated
...
[402 ms, heap 97616 B] RADIO 00: worker entry
[409 ms, heap 97616 B] RADIO P1: before the SPI bus handle init
[411 ms, heap 97616 B] RADIO P3: before the first SPI read (VERSION)
[413 ms, heap 97616 B] RADIO P4: the first SPI read is over
[415 ms, heap 97616 B] RADIO P5: before the reset strobe
```
Here the fault is in the reset strobe of the external CC1101 or just after it. After the next start of the app that file is `crash_trace.txt`, and the second line of the new `trace.txt` says `The previous run did not end cleanly: its trace is in crash_trace.txt`. A run that ends cleanly leaves `last_trace.txt` and no `trace.txt`; its last line is `END: the run ended cleanly`.
Three cases: (a) the last line is inside a probe (`RADIO P1` ... `P9`, `MOTION P1` / `P2`): build with the matching switch of Q54 at `0`, and if the app starts, the probe is the fault; (b) the last line is a `BOOT` stage: the fault is in the code between that line and the next stage; (c) **no `trace.txt` and no `crash_trace.txt` at all**: the app never reached its first line (the firmware stopped while loading the `.fap`, or the crash is inside the first calls of `vp_diag_open()`): check the firmware against API 87.1.

**Root Cause**
1. *RAM does not survive a BusFault; a flushed file does.* A line that is only written (`storage_file_write`) may sit in a buffer of the file system; the app therefore calls `storage_file_sync` after **every** line, and the line is written **before** the step it names (the probe steps `RADIO P1` ... `P9` and `MOTION P1` / `P2` come before the SPI / GPIO / I2C call they announce: a crash inside the call leaves the line before it as the last one).
2. *The name of the file is the crash detector.* `trace.txt` exists only while a run is in progress. A clean end renames it to `last_trace.txt`; a `trace.txt` found at the next start is therefore the trace of a run that died, and is renamed to `crash_trace.txt` **before** the new trace is opened (otherwise the new run would truncate it). Nothing has to be written at the moment of the crash, which is the one moment the app cannot write anything. `crash_trace.txt` is not deleted by a clean run, so the evidence survives the owner starting the app again before he has read it.
3. *The trace starts as early as the app can.* `vp_diag_open()` is the first call of `vine_app_main` (in 0.9.1 the breadcrumb was opened in stage D of the allocation, after four stages that could not be seen).
4. *The trace is never the reason for a failure.* A write or a sync that fails switches it off for the rest of the run and removes `trace.txt` (a failed trace must not look like a crash at the next start); if the card refuses the rename at the end of a clean run the file is removed for the same reason. The file stops at 400 lines (the last one says `trace full`), so a run that goes on for days cannot fill the card.
5. *One line is one line.* `core/vp_trace.c` formats `[<tick> ms, heap <free> B] <text>\n` into a fixed buffer of 160 bytes: a control character in the text becomes `?`, a text that is too long is cut and ends with `~`. The module is pure (layer 0) and is tested on the host with every byte value.
6. *What it cannot say.* **Where**, not **why**: the registers of Q57 say why. A crash after the last line in the GUI thread or in a firmware service is located only as far as the last line. A power loss or a reset by qFlipper looks like a crash. The time of the sync after each line on a real card is not measured.

**Code Solution**
```c
// platform/vp_diag.c: one line, written and flushed before the caller goes on; a failure ends the trace, never the run
static void trace_line(const char* text) {
    if(diag.trace_file == NULL) return;
    char line[VP_TRACE_LINE_MAX];
    const size_t length =
        vp_trace_next_line(&diag.trace, furi_get_tick(), (uint32_t)memmgr_get_free_heap(), text, line, sizeof(line));
    if(length == 0U) return; // the trace is full
    if(storage_file_write(diag.trace_file, line, length) != length || !storage_file_sync(diag.trace_file)) {
        FURI_LOG_W(TAG, "Trace: a write failed, the trace is off for the rest of this run");
        trace_off(true);
    }
}

// a trace.txt that is still there belongs to a run that never closed it: keep it as crash_trace.txt, then open the new one
if(storage_common_exists(storage, TRACE_PATH)) {
    kept = (storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH) == FSE_OK);
}
// ... storage_file_open(file, TRACE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)

// law_enforcement_sniffer.c: the first call of the entry point
vp_diag_open();
VP_BOOT("00", "entry");
```

**Verification & Debugging Loop**
The first part compiles `core/vp_trace.c` with a small program (the exact line, a control character, a long text, the limit of 400 lines) under ASan + UBSan. The second part checks the order of the calls in the source: the line is written and then synced, the dead run's trace is renamed before the new one is opened, the clean end writes `END` before the rename, and the diagnostics are the first call of the entry point. The third part runs the simulation scenario that puts back the trace of a running app as a crash leaves it (`trace_crash_run`: `crash_trace.txt` is identical, a second crash replaces it, a clean run keeps it); `trace_clean_run`, `trace_unwritable` and `trace_rename_fails` cover the other lives of the files. When a crash is reported: send `crash_trace.txt`, `lastrun.txt` and, if there is one, the serial log (Q53, Q57); compare the last line with the stage list of Q53.
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q59-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_trace.h"
static int bad = 0, n = 0;
#define CHECK(c) do { n++; if(!(c)) { bad++; printf("FAIL: %s\n", #c); } } while(0)
int main(void) {
    char line[VP_TRACE_LINE_MAX];
    VpTrace trace = {0};
    /* the line the app writes before a stage, as it is on the card */
    size_t length = vp_trace_next_line(&trace, 415U, 97616U, "RADIO P5: before the reset strobe", line, sizeof line);
    CHECK(length > 0U && !strcmp(line, "[415 ms, heap 97616 B] RADIO P5: before the reset strobe\n"));
    printf("on the card: %s", line);
    /* a stage text with a line break is still ONE line */
    length = vp_trace_next_line(&trace, 1U, 2U, "a\nb", line, sizeof line);
    CHECK(length > 0U && !strcmp(line, "[1 ms, heap 2 B] a?b\n"));
    /* a text that does not fit is cut and marked, and the line still fits the buffer */
    char text[400];
    memset(text, 'x', sizeof text - 1U);
    text[sizeof text - 1U] = '\0';
    length = vp_trace_next_line(&trace, 3U, 4U, text, line, sizeof line);
    CHECK(length == strlen(line) && length < VP_TRACE_LINE_MAX && line[length - 2U] == '~' && line[length - 1U] == '\n');
    /* the file stops at VP_TRACE_MAX_LINES: the last line says so, then no more lines */
    VpTrace limited = {0};
    unsigned produced = 0U;
    int notice = 0;
    for(unsigned i = 0; i < VP_TRACE_MAX_LINES + 10U; i++) {
        if(vp_trace_next_line(&limited, i, i, "stage", line, sizeof line) > 0U) {
            produced++;
            if(strstr(line, "trace full: no more lines are written") != NULL) notice++;
        }
    }
    CHECK(produced == VP_TRACE_MAX_LINES && notice == 1);
    if(bad) { printf("FAIL %d of %d checks\n", bad, n); return 1; }
    printf("PASS %d checks: exact line, one line per call, cut marker, limit of %u lines\n", n, VP_TRACE_MAX_LINES);
    return 0;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_trace.c -o "$d/p" && "$d/p"
python3 -I - <<'EOF'
from pathlib import Path
def body(text, signature):
    start = text.index(signature)
    depth = 0
    for i in range(text.index('{', start), len(text)):
        depth += (text[i] == '{') - (text[i] == '}')
        if depth == 0:
            return text[start:i + 1]
diag = Path('law_enforcement_sniffer/platform/vp_diag.c').read_text()
fn = body(diag, 'static void trace_line(')
ok = fn.index('storage_file_write(') < fn.index('storage_file_sync(') and 'trace_off(true)' in fn
print('PASS' if ok else 'FAIL', 'trace_line: every line is written, then synced; a failure switches the trace off and removes the file')
fn = body(diag, 'static bool trace_begin(')
ok = fn.index('storage_common_rename(storage, TRACE_PATH, CRASH_TRACE_PATH)') < fn.index('TRACE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS')
print('PASS' if ok else 'FAIL', 'trace_begin: the trace of a dead run is renamed to crash_trace.txt before the new trace is opened')
fn = body(diag, 'static void trace_end(')
ok = fn.index('trace_line(last_line)') < fn.index('storage_common_rename(diag.trace_storage, TRACE_PATH, LAST_TRACE_PATH)') < fn.index('storage_simply_remove(diag.trace_storage, TRACE_PATH)') and 'trace_end("END")' in diag
print('PASS' if ok else 'FAIL', 'trace_end: the END line, then the rename to last_trace.txt, and the file is removed when the rename fails')
entry = Path('law_enforcement_sniffer/law_enforcement_sniffer.c').read_text()
fn = body(entry, 'int32_t law_enforcement_sniffer_app(')
ok = fn.index('vp_diag_open();') < fn.index('VP_BOOT("00"') < fn.index('vp_app_alloc(')
print('PASS' if ok else 'FAIL', 'law_enforcement_sniffer_app: the diagnostics are the first call, before the first stage and before anything is allocated')
hal = Path('law_enforcement_sniffer/platform/vp_radio_hal.c').read_text()
fn = body(hal, 'static bool ext_try(')
ok = fn.index('VP_STAGE("RP1"') < fn.index('furi_hal_spi_bus_handle_init(') and fn.index('VP_STAGE("RP3"') < fn.index('vp_cc1101_spi_read(') < fn.index('VP_STAGE("RP4"')
print('PASS' if ok else 'FAIL', 'ext_try: the stage line comes before the hardware access it announces')
EOF
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" SIM_SCENARIO=trace_crash_run python3 -I tests/run_simulation.py asan 2>&1 | tail -n 4
```

---

### Q61. "TETRA uplink" alerts that never stop on a group of adjacent channels: a source that is always there
**Problem**
The owner's reports of 2026-11-12 (internal antenna, 98 s of monitoring) show 17 adjacent uplink channels, 381.2375 - 381.6375 MHz, with "eveniment confirmat" and 4 to 10 confirmed events each, while no handset was known to be transmitting. He suspected a false positive. He was right.

**Symptoms & Logs**
Rows of section 2.1 of the report (`VinePolitia_2026-11-12_124410.md`), columns min / mean / max dBm, samples, above the threshold, events:
```
| TETRA uplink | 381.237500 | ... | -98 | -97 | -95 | slab | 23 | 21 |  9 | ... | eveniment confirmat |
| TETRA uplink | 381.437500 | ... | -89 | -88 | -87 | slab | 21 | 20 | 10 | ... | eveniment confirmat |
| TETRA uplink | 381.637500 | ... | -101 | -98 | -94 | slab | 21 |  8 |  4 | ... | eveniment confirmat |
| TETRA uplink | 381.662500 | ... | -103 | -100 | -96 | foarte slab | 19 | 0 | 0 | ... | fără depășire |
```
The band floor was about -105 dBm and the AUTO threshold about -97 dBm. The levels form one hump about 400 kHz wide with its top at 381.4375 MHz, and every channel of it holds its level within 2 - 4 dB from the first window to the last.

**Root Cause**
1. *One threshold for the whole band.* AUTO = median floor of the band + margin. The median is the right estimate for the band (most channels are quiet), but a channel that carries a signal that is always there is above that number for ever.
2. *The confirmation cannot help.* Three consecutive windows over the threshold confirm a handset and a steady source alike; the re-alert every 5 s of a latched channel turned a source that never changes into a stream of events.
3. *What tells them apart is change.* A handset comes up, transmits in bursts and goes; the hump held its level for the whole session on 17 channels. The detector had no notion of what is normal for one channel.
What the hump is (a spur of the Flipper itself, a nearby device, a real wideband source) is not known from the data.

**Code Solution**
```c
// core/vp_detect.c: the threshold of one channel (AUTO only)
int32_t vp_channel_threshold_dbm(const DetectState* state, ThresholdMode mode, int32_t band_high_dbm) {
    if((state == NULL) || (mode == ThresholdManual) || !state->baseline_set) return band_high_dbm;
    const int32_t own = (int32_t)state->baseline_dbm + BASELINE_MARGIN_DB;           // resting level + 6 dB
    return (own > band_high_dbm) ? own : band_high_dbm;
}
// vp_baseline_update(): first window = the level (unless > band threshold + 12 dB); inside the margin: 1 dB per window towards
// the window; a level held within 3 dB for 20 s is adopted; never above BASELINE_MAX_DBM (-75 dBm: under the siren threshold).

// workers/vp_radio_worker.c: every window of a monitored channel is judged against its own threshold, then teaches it
const int32_t high = vp_channel_threshold_dbm(resting, snap->threshold_mode, band_high);
const WindowResult window = vp_radio_measure(app, pick->freq, profile.window_ms, high);
vp_baseline_update(resting, window.peak_dbm, band_high, furi_get_tick(), adopt_ticks);
```
`resting` is NULL for the downlink scan: a base station is a carrier that never changes, and it is exactly what the scan must find.

**Verification & Debugging Loop**
The program below replays, window by window, the levels the owner's Flipper measured at the centre (381.4375 MHz) and at the edge (381.6125 MHz) of the hump, then a handset 15 dB over the centre. With the band threshold alone (the rule of 0.9.2) the hump alerts; with the channel's own level it does not, and the handset does. The `MUT_ONLY` line puts the rule of 0.9.2 back in a copy and checks that the logic tests catch it. On the device: monitor where the reports were made, export the report; the rows of the hump must keep their RSSI values and lose "eveniment confirmat".
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q61-XXXXXX); trap 'rm -rf "$d"' EXIT
cat > "$d/p.c" <<'CEOF'
#include <stdio.h>
#include <string.h>
#include "core/vp_detect.h"
static unsigned run(DetectState* st, const int8_t* peaks, size_t n, int32_t band, int own, uint32_t* now) {
    unsigned alerts = 0U;
    for(size_t i = 0; i < n; i++) {
        const int32_t high = own ? vp_channel_threshold_dbm(st, ThresholdAuto, band) : band;
        if(own) vp_baseline_update(st, peaks[i], band, *now, 20000U);
        if(vp_detect_update(st, vp_window_above(peaks[i], MIN_HITS, high), peaks[i] < vp_threshold_low_dbm(high), DETECT_CONFIRM, *now, 5000U) == DetectAlert) alerts++;
        *now += 4500U;
    }
    return alerts;
}
int main(void) {
    static const int8_t centre[] = {-89, -88, -88, -87, -89, -88, -88, -89, -87, -88, -88, -89, -88, -87, -88, -89, -88, -88, -87, -88, -89};
    static const int8_t edge[] = {-98, -96, -100, -94, -97, -92, -99, -95, -93, -98, -96, -94, -100, -97, -92, -95, -96, -99, -93, -96, -94};
    static const int8_t handset[] = {-73, -72, -73, -74};
    const int32_t band = -97;
    uint32_t now = 1000U;
    DetectState st;
    int bad = 0;
    memset(&st, 0, sizeof st); const unsigned old_centre = run(&st, centre, sizeof centre, band, 0, &now);
    memset(&st, 0, sizeof st); const unsigned old_edge = run(&st, edge, sizeof edge, band, 0, &now);
    memset(&st, 0, sizeof st); const unsigned new_centre = run(&st, centre, sizeof centre, band, 1, &now);
    const unsigned new_handset = run(&st, handset, sizeof handset, band, 1, &now);
    memset(&st, 0, sizeof st); const unsigned new_edge = run(&st, edge, sizeof edge, band, 1, &now);
    printf("band threshold only (0.9.2): centre %u alerts, edge %u alerts\n", old_centre, old_edge);
    printf("own resting level (0.9.3):   centre %u alerts, edge %u alerts, handset over the centre %u alert(s)\n", new_centre, new_edge, new_handset);
    if(old_centre == 0U) { printf("FAIL: the replay does not reproduce the alerts of the device\n"); bad = 1; }
    if(new_centre != 0U || new_edge != 0U) { printf("FAIL: the hump still alerts\n"); bad = 1; }
    if(new_handset != 1U) { printf("FAIL: a handset over the hump must alert once\n"); bad = 1; }
    if(!bad) printf("PASS: the hump of 2026-11-12 is quiet, a handset over it is reported\n");
    return bad;
}
CEOF
gcc -std=gnu2x -Wall -Wextra -Werror -fsanitize=address,undefined -I law_enforcement_sniffer "$d/p.c" law_enforcement_sniffer/core/vp_detect.c law_enforcement_sniffer/core/vp_util.c -o "$d/p" && "$d/p"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" MUT_ONLY=baseline-ignored python3 -I tests/run_mutation_controls.py fast | tail -n 2
```

---

### Q63. A start on a card without a usable uplink list discovers the stations by itself
**Problem**
1.0 as first built started in HYBRID without a saved list and watched the PMR channels only: the TETRA stations were found only when the owner pressed BACK long. The owner (2026-11-12, 22:49): at the first start, when the file with the uplink channels is not there, the calibration and the scan should run by themselves; when the file is there, there is no point.

**Symptoms & Logs**
Before: `v1.0.0 start: 0 uplinks loaded, mode HYBRID`, `Calibration (quick) started: N progress units`, then `UL:0` and only PMR channels on the radar until BACK long. After: `v1.0.0 start: 0 uplinks loaded, mode HYBRID, no usable uplink list: full calibration (discovery)`, `Calibration (full) started: N progress units`, the progress bar to 100 % with the sonar, `Discovery added N uplinks, config saved` near a site, then `Mode: HYBRID` with `UL:N`. With a list: `v1.0.0 start: N uplinks loaded, mode HYBRID, quick calibration` and no discovery.

**Root Cause**
`vp_app_alloc()` queued the same start-up request in every case, `app->calibrate_request = CalibrateQuick;`. The quick calibration measures the noise floors only (every 4th downlink, every 10th uplink, all 16 PMR channels); the discovery belongs to the full calibration (`vp_calibration_run(app, &params, true)` calls `calibration_discover()`). With SCAN_DL removed in the same release (Q62), nothing else could find a station without a key.

**Code Solution**
```c
// app/vp_app.c, vp_app_alloc(): the list is loaded before the radio thread exists, so the choice needs no lock and no new state
const bool loaded = vp_storage_load_config(&app->freq_list);
const bool have_list = loaded && (app->freq_list.count > 0U);
// ...
// The noise floor is measured before alerting; without a list the discovery comes with it (nothing to watch otherwise).
app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;
```
"Usable" is the test the start already made: a missing file, a file without an uplink, and `uplink.cfg` and `uplink.cfg.tmp` both unreadable all give `have_list == false` (a recovered `uplink.cfg.tmp` is a list). The full calibration is the one of BACK long, unchanged: the 200 downlinks, the re-measurement of every candidate, the uplink of each confirmed carrier added and the list saved once at the end (only when something was added), then the 200 uplinks and the 16 PMR channels for the noise floors. While it runs the keys behave as in every calibration: BACK short leaves the app at once, the others wait for its end. A discovery that finds nothing writes nothing, so the next start looks again.

**Verification & Debugging Loop**
`fresh_start`: no file and two carriers on the downlink grid; the start-up calibration must be the full one (the log), last about 16 s (8 to 40 s accepted), save exactly the two uplinks and leave the radar in HYBRID with `UL:2`, with no key pressed. `existing_list`: a saved list; the start-up run must be the quick one and no discovery may run. The mutation rows `start-no-auto-discovery` and `start-discovery-with-list` put each wrong choice back and must be caught by these two scenarios (they run in `tests/run_mutation_controls.py sim`, one step of `tests/run_release_checks.py`). On the device: TECHNICAL_GAPS checklist item 37.
```bash
set -o pipefail
out=$(SIM_SCENARIO=fresh_start,existing_list MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the start-up discovery scenarios"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (fresh_start|existing_list)|start-up calibration with discovery took|   -> |scenarios, "
grep -c "app->calibrate_request = have_list ? CalibrateQuick : CalibrateFull;" law_enforcement_sniffer/app/vp_app.c
```

---

### Q65. The external module gets the 5 V of the header, and GDO2 the firmware's receive level
**Problem**
Two things that the firmware's own Sub-GHz app does for an external CC1101 and 1.0 did not: it switches on the 5 V of pin 1 of the GPIO header (OTG) before it looks for the module, and its driver drives the module's GDO2 high while receiving. The owner's rule of 2026-11-17: switch the 5 V on only when neither a request to the power service nor the rail itself has it on, and switch it off only when the app switched it on. The trace of 0.9.2 from the owner's Flipper (2026-11-12) says that neither wiring answered the probe; whether a module was fitted and how it was powered then is not known.

**Symptoms & Logs**
1.0 with a module that is fed from pin 1: `RADIO: before the external SPI probe`, the probe lines `RADIO P1` ... `P4` for PA4 and again for PC3, then `Radio: internal CC1101 (no external module answered)` and `Antena` = `Interna`; nothing says that the header had no power. 1.1: `RADIO P0: before the 5 V of the GPIO header is switched on`, `External module: 5 V on the GPIO header switched on for the probe` (or `was already on`), then the probe; when nothing answers the 5 V is off again before `Radio: internal CC1101 ...`.

**Root Cause**
Pin 1 of the header carries 5 V only while the boost converter runs in OTG mode, which the firmware switches on when an app or the owner asks for it (`power_enable_otg()`, the GPIO app's "5V on GPIO"). Many CC1101 boards take their supply from that pin through their own 3.3 V regulator. The firmware's Sub-GHz app knows it: `subghz_txrx_radio_device_is_external_connected()` switches the 5 V on before `subghz_devices_is_connect()` and off again when it had been off, and keeps it on while it uses the module. 1.0 probed without it, so such a module had no supply and could not answer. GDO2: the firmware's `cc1101_ext` driver writes `IOCFG2 = HW | INV` (a constant 1) before RX and high impedance in IDLE and sleep, and its comment names the line `!TX/RX`; 1.0 left it in high impedance while receiving, an undefined level for a module that switches its RF path or an amplifier with it.

**Code Solution**
```c
// platform/vp_radio_hal.c
static void ext_power_on(void) {
    Power* power = furi_record_open(RECORD_POWER);
    // Foreign: asked of the power service by the owner or another app, or switched on in the charger by a program that called
    // the HAL directly. core/vp_cc1101.c: vp_power_switch_is_ours(requested, rail_on) = !requested && !rail_on
    hal.power_ours = vp_power_switch_is_ours(power_is_otg_enabled(power), furi_hal_power_is_otg_enabled());
    if(hal.power_ours) power_enable_otg(power, true);
    furi_record_close(RECORD_POWER);
    if(hal.power_ours) furi_delay_ms(EXT_POWER_SETTLE_MS); // the boost converter and the regulator of the module ramp up
    FURI_LOG_I(TAG, "External module: 5 V on the GPIO header %s", hal.power_ours ? "switched on for the probe" : "was already on");
}
static void ext_power_off(void) {
    if(!hal.power_ours) return; // a 5 V that the owner or another app switched on stays on
    Power* power = furi_record_open(RECORD_POWER);
    power_enable_otg(power, false);
    furi_record_close(RECORD_POWER);
    hal.power_ours = false;
}
// vp_radio_hal_init(): "RADIO P0", ext_power_on(), the probe; nothing answered: ext_power_off(), then the internal chip.
// vp_radio_hal_deinit() and vp_radio_hal_fail_over() (Q66): ext_power_off() after the pins are given back.
// ext_bring_up(): GDO2 = constant 1, the receive level of the firmware's driver
vp_cc1101_spi_write_reg(spi, VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV)
// ext_power_down(): IDLE, then IOCFG2 = high impedance, then SPWD
```
Two questions decide whose 5 V it is: `power_is_otg_enabled()` returns what was asked of the power service (the owner's "5V on GPIO", another app), and `furi_hal_power_is_otg_enabled()` reads the charger's OTG output itself, which a program may have switched on through the HAL without telling the service (the first version of 1.1 asked the service only, so such a rail would have been counted as off, "switched on" again and switched off at the exit under that program). Only when both say no does the app switch it, through the service, and only then does it switch it off. `power_enable_otg()` returns when the power service has done it (an API lock). The 50 ms of `EXT_POWER_SETTLE_MS` are a design value, not a measurement. The SPI primitives moved to `platform/vp_cc1101_spi.c` in the same release, because the HAL would have passed 400 lines; nothing in them changed but a comment about the ready wait (the firmware waits up to 250 ms for a chip to be ready, this app 5 ms).

**Verification & Debugging Loop**
The simulator has a power service (`sim_otg_on` and counters of every switch), and a modelled module with `needs_5v` answers only while the 5 V is on. `ext_needs_5v`: found, the 5 V stays on while it measures, GDO2 high, the 5 V off after Back. `ext_power_already_on` runs twice, with the service's request on and with the rail on without a request: either way the 5 V stays on and is never switched. `ext_absent`: on once, off once. The logic test of `vp_power_switch_is_ours()` covers the four cases. The mutation rows `hal-no-5v`, `hal-5v-left-on-absent`, `hal-5v-left-on-exit`, `hal-5v-foreign-switched-off`, `hal-5v-rail-ignored`, `hal-gdo2-floating` and `hal-gdo2-floating-static` put each mistake back and must be caught. On the device: TECHNICAL_GAPS checklist item 39.
```bash
# [manual] record of the version it was written for: the 5 V of the header is shared with the GPS since 2.0 (platform/vp_power.c); held by the scenarios ext_needs_5v, ext_power_already_on, gps_shares_5v
set -o pipefail
out=$(SIM_SCENARIO=ext_needs_5v,ext_power_already_on,ext_absent MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the 5 V scenarios"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (ext_needs_5v|ext_power_already_on|ext_absent)|   -> |scenarios, "
grep -q "hal.power_ours = vp_power_switch_is_ours(power_is_otg_enabled(power), furi_hal_power_is_otg_enabled());" law_enforcement_sniffer/platform/vp_radio_hal.c && grep -q "if(hal.power_ours) power_enable_otg(power, true);" law_enforcement_sniffer/platform/vp_radio_hal.c && echo "PASS the 5 V is switched on only when neither the service nor the rail has it on" || echo "FAIL the 5 V switch-on"
python3 -I tests/probe_pure.py 'CHECK(vp_power_switch_is_ours(false, false)); CHECK(!vp_power_switch_is_ours(true, false)); CHECK(!vp_power_switch_is_ours(false, true)); CHECK(!vp_power_switch_is_ours(true, true));' && echo "PASS the rule of the owner (four cases)" || echo "FAIL the rule of the 5 V"
grep -q "VP_CC1101_REG_IOCFG2, VP_CC1101_IOCFG_HW0 | VP_CC1101_IOCFG_INV" law_enforcement_sniffer/platform/vp_radio_hal.c && echo "PASS GDO2 is driven high in receive" || echo "FAIL GDO2"
M="${MOM:-/root/Momentum-Firmware}"; T="$M/applications/main/subghz/helpers/subghz_txrx.c"; D="$M/applications/drivers/subghz/cc1101_ext/cc1101_ext.c"
[ -f "$T" ] && [ -f "$D" ] || { echo "SKIP (no Momentum checkout at $M)"; exit 0; }
grep -A 8 'subghz_txrx_radio_device_is_external_connected(SubGhzTxRx\* instance' "$T" | grep -q 'subghz_txrx_radio_device_power_on(instance);' && echo "PASS the firmware's Sub-GHz app switches the 5 V on before it looks for the module" || echo "FAIL the firmware no longer powers the module for the check"
grep -q 'Go GDO2 (!TX/RX) to high (RX state)' "$D" && echo "PASS the firmware's driver drives GDO2 high in RX" || echo "FAIL the firmware's GDO2 handling changed"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=ext_needs_5v,ext_power_already_on,gps_shares_5v MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the 5 V of the header, shared by the module and the GPS"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the 5 V of the header, shared by the module and the GPS"
```

---

### Q66. A module lost for good is replaced by the internal chip, and an IDLE answer is no proof of life
**Problem**
Task 3 of the audit of 2026-11-13: when the external module loses its contact on the road, 1.0 logged one error line and then measured nothing ("no measurement", -127 dBm) until the module answered again, for the rest of the run if it never did. The audit asked for a switch to the internal chip after 5 SPI errors in a row.

**Symptoms & Logs**
1.0, module pulled: `External CC1101: RX failed (no further access errors are logged)`, then silence; the radar shows -127 dBm on every channel and no alert ever comes. The first simulation run of the 1.1 failover showed a second problem: in `ext_lost_fails_over` the check "the failover must come after EXT_LOST_MS" failed with no failover at all 9.5 s after the module went silent: a module that answers zeros (as a module without power does) was never declared lost. 1.1, module pulled for good: after about 5 s `External CC1101 lost: N accesses in a row failed, none worked for 5000 ms or more; the internal CC1101 measures from now on` (N is at least 5), the trace line `RADIO 02: the external CC1101 was lost, the internal one measures from now on`, `Calibration (quick) started`, the row "Antena" reads `Interna`, alerts come from the internal chip.

**Root Cause**
Two separate causes. (1) The design of 0.9.0 chose the radio once, at the start, with no switching while the app ran (Q48). (2) The rule "how do I know the module is alive" must use an answer that a dead module cannot give. A CC1101 answers every access with its status byte; a module without power holds SO at 0 V, so every byte reads 0x00, and 0x00 is a valid status: "chip ready, state IDLE". An `idle()` that waits for IDLE therefore succeeds on a dead module, and a rule that counts it as a sign of life resets the failure counter at every channel: the loss is never declared. The audit's rule (5 errors in a row, nothing else) has the opposite problem: a contact that flickers for a moment on the road would drop a module that works.

**Code Solution**
```c
// core/vp_cc1101.c: pure, wrap-safe, tested at both boundaries and across the tick wrap
bool vp_cc1101_link_lost(uint32_t failed_in_row, uint32_t min_failures, uint32_t now_tick, uint32_t last_ok_tick, uint32_t lost_ticks) {
    return (failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks);
}
// platform/vp_radio_hal.c: only an answer that a live chip alone can give is a proof of life
//   rx(): the status reached RX -> ext_alive();  get_rssi(): the status says RX -> ext_alive();  idle(): a success proves nothing
bool vp_radio_hal_fail_over(VineApp* app) {
    if((app->active_radio != VpRadioExternal) || (hal.spi == NULL)) return false;
    const uint32_t now = furi_get_tick();
    if(!vp_cc1101_link_lost(hal.failed_in_row, EXT_LOST_MIN_FAILURES, now, hal.last_ok_tick, furi_ms_to_ticks(EXT_LOST_MS))) return false;
    FURI_LOG_E(TAG, "External CC1101 lost: ...");
    const Wiring wiring = {hal.spi, hal.other_cs, ""};
    wiring_release(&wiring); // no power-down strobe: the chip does not answer
    ext_power_off();         // Q65
    memset(&hal, 0, sizeof(hal));
    publish_radio(app, VpRadioInternal, app->ext_chip_version);
    internal_bring_up();
    return true;
}
// workers/vp_radio_worker.c: asked first in every pass; the internal chip gets its own floors before it alerts
static bool worker_fail_over(VineApp* app) {
    if(!vp_radio_hal_fail_over(app)) return false;
    const uint32_t elapsed = furi_get_tick() - app->session_start_tick;
    app->ext_lost_ms = (elapsed != 0U) ? elapsed : 1U; // 0 means "never"
    vp_diag_stage("RADIO 02: the external CC1101 was lost, the internal one measures from now on");
    worker_requeue_calibration(app, CalibrateQuick);
    return true;
}
```
`EXT_LOST_MIN_FAILURES` = 5 and `EXT_LOST_MS` = 5000 are design values (`core/vp_config.h`). The report of a session with a failover carries one more line, right after the antenna line: `- **Modul extern pierdut:** după HH:MM:SS de sesiune nu a mai răspuns; de atunci a măsurat radioul intern, cu alt nivel de zgomot (nivelurile de dinainte și de după nu se compară)`. The antenna line names the internal chip, the one that measured last. The failover happens once per run; the module is probed again at the next start. The HAL logs two error lines at most: the first failed access and the loss.

**Verification & Debugging Loop**
`ext_lost_fails_over`: a module that needs the 5 V is killed (it reads zeros); no failover before `EXT_LOST_MS - 1500` ms, the failover within 3 s after `EXT_LOST_MS`, a quick calibration, the pins and the 5 V given back, the internal chip alerts, the row and the report (checked again by `tests/check_report_md.py`, independently) say so, the trace has `RADIO 02`. `ext_dies_mid_run` (2.8 s of silence) and `ext_bus_flapping` (a loose wire) must keep the module. The mutation rows `failover-*` (never, IDLE as a proof of life, the first failure, the clock only, no wrap safety, no calibration, the 5 V left on, the time not recorded) and `report-lost-line-*` must be caught. On the device: checklist item 40.
```bash
set -o pipefail
out=$(SIM_SCENARIO=ext_lost_fails_over,ext_dies_mid_run,ext_bus_flapping MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: the failover scenarios"; exit 1; }
printf '%s\n' "$out" | grep -E "^== (ext_lost_fails_over|ext_dies_mid_run|ext_bus_flapping)|   -> |scenarios, "
python3 -I - <<'EOF'
import re
hal = open('law_enforcement_sniffer/platform/vp_radio_hal.c', encoding='utf-8').read()
def body(sig):
    start = hal.index(sig); depth = 0
    for i in range(hal.index('{', start), len(hal)):
        depth += {'{': 1, '}': -1}.get(hal[i], 0)
        if depth == 0:
            return hal[start:i + 1]
idle, rx, rssi = body('void vp_radio_hal_idle('), body('void vp_radio_hal_rx('), body('float vp_radio_hal_get_rssi(')
print('PASS' if 'ext_alive()' not in idle and 'ext_alive()' in rx and 'ext_alive()' in rssi else 'FAIL', 'only an RX status proves the module alive (an IDLE answer can come from a module without power)')
lost = open('law_enforcement_sniffer/core/vp_cc1101.c', encoding='utf-8').read()
print('PASS' if '(failed_in_row >= min_failures) && ((uint32_t)(now_tick - last_ok_tick) >= lost_ticks)' in lost else 'FAIL', 'the loss needs both the failures and the time, wrap-safe')
EOF
```

---

### Q67. Safe mode is cleared from the settings, and the record of the running operations stays
**Problem**
Task 6 of the audit of 2026-11-13: after a crash the switched-off features stayed off until the owner deleted `lastrun.txt` with the file manager or the CLI; in the field that means leaving the app.

**Symptoms & Logs**
`The previous run did not finish (in flight: radio probe)`, `Safe mode, switched off: radio probe, siren` at start, `RADIO: the external CC1101 probe is skipped (safe mode after a crash)`, a silent siren with `the siren sound is off (safe mode after a crash)`. 1.1: the settings row "Safe mode" reads `On`; OK on it: `Off`, the trace line `SAFE MODE: cleared from the settings (lastrun.txt rewritten)`, and `lastrun.txt` reads `VP1 a=00 q=00 l=00 c=0` while nothing risky runs.

**Root Cause**
There was no way to clear the quarantine from inside the app, by design up to 1.0 (one screen less that could crash, TECHNICAL_GAPS 3.18). The audit's patch deletes `lastrun.txt`; that also drops the bits of the operations that are running now (`a=`), so a crash later in the same run would no longer be recorded.

**Code Solution**
```c
// core/vp_safemode.c: pure; the running operations stay
VpBreadcrumb vp_breadcrumb_cleared(VpBreadcrumb crumb) {
    crumb.quarantine = 0U;
    crumb.last_crash = 0U;
    crumb.crashes = 0U;
    return crumb;
}
// platform/vp_diag.c: under the leaf mutex, one write, one trace line
void vp_diag_clear_safe_mode(void) {
    if(!diag.open) return;
    furi_mutex_acquire(diag.lock, FuriWaitForever);
    diag.crumb = vp_breadcrumb_cleared(diag.crumb);
    diag_write(&diag.crumb);
    trace_line("SAFE MODE: cleared from the settings (lastrun.txt rewritten)");
    furi_mutex_release(diag.lock);
}
// ui/vp_view_settings.c: a row with one value; settings_sync() shows On / Off, OK clears it (after state_lock is released)
if(clear_safe_mode && vp_diag_safe_mode()) {
    vp_diag_clear_safe_mode();
    settings_set_row_text(app, SettingsItemSafeMode, "Off");
}
```
The siren and the export ask `vp_diag_quarantined()` each time they run, so they work again at once; the two probes run once per start, so they come back at the next start. The write happens on the main thread, inside the enter callback of the list (whose model lock the list holds): one line of about 24 bytes, the same kind of write the "Debug trace" row makes; the diagnostics mutex stays a leaf.

**Verification & Debugging Loop**
`safe_mode_reset`: a breadcrumb `VP1 a=00 q=0A l=08 c=2` (the probe and the siren off); the probe is skipped; the row reads `On` (`Da` on the Romanian screens since 1.1); OK makes it `Off` and the file `VP1 a=00 q=00 l=00 c=0` at once, with the trace line; OK on `Off` does nothing; an extreme carrier sounds the siren again in the same run; the next start probes the module. The logic test checks `vp_breadcrumb_cleared()` (`tests/test_safemode.inc`); the mutation rows `safe-mode-row-does-nothing` and `safe-mode-clear-keeps-quarantine` must be caught. On the device: checklist item 41.
```bash
# [manual] record of the version it was written for: the table of the settings rows and the texts moved in 2.0 (core/vp_settings_rows.c, the language packs); held by the scenario safe_mode_reset (it passes in this block)
set -o pipefail
out=$(SIM_SCENARIO=safe_mode_reset MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL: safe_mode_reset"; exit 1; }
printf '%s\n' "$out" | grep -E "^== safe_mode_reset|   -> |scenarios, "
grep -q '\[SettingsItemSafeMode\] = {1, NULL}' law_enforcement_sniffer/ui/vp_view_settings.c && grep -q '\[VpStrRowSafeMode\] = {"Mod sigur", "Safe Mode"}' law_enforcement_sniffer/core/vp_lang.c && echo "PASS the Safe mode row (one value, OK clears it; Mod sigur / Safe Mode since 1.1)" || echo "FAIL the Safe mode row"
grep -A 5 'VpBreadcrumb vp_breadcrumb_cleared(VpBreadcrumb crumb)' law_enforcement_sniffer/core/vp_safemode.c | grep -q 'crumb.active' && echo "FAIL the clear touches the running operations" || echo "PASS the running operations are kept"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(SIM_SCENARIO=safe_mode_reset MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL safe mode cleared from the settings (scenario safe_mode_reset)"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS safe mode cleared from the settings (scenario safe_mode_reset)"
```

---

### Q79. A channel the PLL did not lock on is never measured (both chips, the fallback core)
**Problem**
Below 387 MHz the CC1101's PLL may not lock. A free-running VCO receives whatever frequency it lands on: an RSSI read there is a
level of another frequency, often a strong one, i.e. a false alert.

**Symptoms & Logs**
`CC1101: no PLL lock at 381012500 Hz with either VCO core (1 so far)` (1st, 2nd, 4th, 8th … time), at the exit
`Radio released, N tunes without a PLL lock`. With the internal chip's registers out of reach:
`Internal CC1101: no register access, no lock check` (once).

**Root Cause**
The firmware calibrates in `furi_hal_subghz_set_frequency()` and never reads the result. With MCSM0.FS_AUTOCAL = 01 (the
firmware's presets) the chip even calibrated a second time on SRX, so the calibration that a check would read was not the one
it received with. FSCAL1 = 0x3F after a calibration means no lock (SWRS061 "VCO", errata SWRZ020).

**Code Solution**
```c
// core/vp_cc1101.c: MCSM0 0x18 -> 0x08 (no calibration on IDLE -> RX)
// platform/vp_radio_hal.c, vp_radio_hal_set_frequency(): TI's core first, the other one when it did not lock
bool high = vp_cc1101_vco_high(frequency);
for(uint32_t core = 0U; core < 2U; core++, high = !high) {
    const bool selected = !hal.int_blind && vco_select(spi, high);
    VpCc1101Lock lock = VpCc1101LockFailed;
    if(!external) {
        real = furi_hal_subghz_set_frequency_and_path(frequency);           // FREQ, SCAL, RF path (the firmware)
        if(selected) lock = vp_cc1101_spi_calibrate(spi, 0U);              // FSCAL1 of that calibration
        if(lock == VpCc1101LockFailed) { /* log once */ hal.int_blind = true; return real; }
    } else {
        if(selected && vp_cc1101_spi_write_burst(spi, VP_CC1101_REG_FREQ2, regs, sizeof(regs)))
            lock = vp_cc1101_spi_calibrate(spi, EXT_PLL_CAL_TRIES);       // up to 3 SCAL + FSCAL1
        if(lock == VpCc1101LockFailed) { ext_failed("tune"); return 0U; }
    }
    if(lock == VpCc1101LockOk) return real;
}
hal.unlocked++; /* logged at powers of two */ return 0U;                    // the window is not measured
```
The internal chip is reached over `furi_hal_spi_bus_handle_subghz` (exported, the firmware's own handle) between two
`furi_hal_subghz_*` calls on the radio worker thread, the only thread that uses the radio: the bus mutex of
`furi_hal_spi_acquire` is never held twice.

**Verification & Debugging Loop**
```bash
python3 -I tests/check_source_contracts.py | grep -c "every tune (2.0)"   # 1: the order VCO -> tune -> FSCAL1 -> fallback
MOMENTUM_DIR=$MOM python3 -I tests/check_firmware_facts.py | tail -1      # set_frequency calibrates and waits for IDLE in one acquire
# simulator: vco_bands_internal, vco_fallback_internal (high core never locks: PMR falls back and alerts),
# vco_internal_blind (one SPI attempt, logged once), vco_bands_external, ext_pll_retry, ext_pll_no_lock, ext_pll_lost_mid_activity
```

---

### Q80. The GPS gives everything back when it cannot work (locked row, busy USART, a silent module)
**Problem**
A GPS that runs without a module costs a 1 KB thread stack, a 512 B stream buffer, the USART (which another program or the
expansion service may need) and part of the 5 V of the header, for nothing.

**Symptoms & Logs**
`GPS: it could not start: switched off` (busy USART, or the heap guard said no),
`GPS: no $GP / $GN sentence within 3 s: switched off`, then
`GPS: stopped, the USART and the expansion service given back`; settings.cfg gets `gps=off`.

**Root Cause**
Up to the first 2.0 builds a start was kept until the owner switched it off: a busy USART showed "Busy", a missing module "--".

**Code Solution**
```c
// app/vp_app.c, main thread
const bool safe_mode = vp_diag_safe_mode();                 // its own lock: never under state_lock
const bool wanted = app->prefs.gps && app->dev_board && app->app_running && !safe_mode;
const bool mute = app->gps_started && !heard &&
                  ((app->gps == NULL) || vp_ticks_elapsed(furi_get_tick(), app->gps_start_tick, furi_ms_to_ticks(GPS_NMEA_WAIT_MS)));
if(app->gps_started && (!wanted || (moves != app->gps_moves_seen) || mute)) {
    vp_gps_stop(app, app->gps);                             // IRQ, thread join + free, USART, expansion, buffer, 5 V
    app->gps = NULL; app->gps_started = false;
    if(mute) vp_state_set_gps(app, false);                  // saved: no new attempt by itself
}
// workers/vp_gps.c: only "$GP" / "$GN" sentences with a right checksum count as heard (vp_nmea_gnss_talker)
```
The row is locked (`gps_locked = !dev_board || safe mode`): Off, no keys, the note under it.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -1   # the locked row, the talker rule (GP, GN yes; GL, GA, BD, P no)
# simulator: gps_locked (no board, 14 languages), gps_silent_off (no sentence / $GL only: off after ~3 s, heap back to its value),
# gps_busy, gps_safe_mode, gps, gps_shares_5v
```

---

### Q81. The session log streams to the card without holding a file open
**Problem**
A log that keeps its file open loses the file system when the card is pulled; a log that writes every line wears the card and
blocks the radio worker.

**Symptoms & Logs**
`CSV log: N lines written, M lost` at the end of a session; the Settings row shows "SD!" by the CSV Log switch after a failed write.

**Root Cause**
Lines wait in RAM (`CSVLOG_BUFFER`, 1,024 B, on the heap only while the log is On) and go to the card when the buffer is nearly full,
after `CSVLOG_FLUSH_MS` (5 s) or at the end. One write = open, append, close. The first write creates the file (UTF-8 BOM, header in
the language of that moment) under a name no other file has; a write cut short is cut back to the last whole line.

**Code Solution**
`platform/vp_csvlog_file.c` (`vp_csvlog_file_flush`, `csvlog_open`), `core/vp_csvlog.c` (`vp_csvlog_line`), `workers/vp_radio_log.c`.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -1   # test_csvlog.inc: the lines, the BOM, the header, the names
# simulator: the csvlog_* scenarios (pulled card, full card, a cut write cut back, names that exist)
```

---

### Q84. The siren without a thread: a timer of the firmware's timer service, reaped by the main tick
**Problem**
The thread `LesBuzzer` held 2 KB of stack for the whole run to play a sound a few times an hour. Request B asked for the sound in
`app_tick_callback` with `furi_get_tick()`, keeping the classic tone and the organ tone exactly as they are.

**Symptoms & Logs**
The main tick runs every `UI_TICK_MS` (100 ms); the classic whoops need a frame every 10 ms, the organ theme every 5 ms (its
22 ms grace notes and 8 ms gates). Rendering in the tick would play one frame in ten: the tones would not be the same.

**Root Cause**
Firmware facts (read in `furi/core/timer.c`, `targets/f7/furi_hal/furi_hal_speaker.c`, `targets/f7/inc/FreeRTOSConfig.h`, and
checked by `tests/check_firmware_facts.py`): a FuriTimer callback runs in the Timer Service task (1 KB stack, priority 2);
`furi_timer_stop()` only queues a command, `furi_timer_flush()` waits until the service has run a function queued behind it;
every speaker call `furi_check`s that the caller is the thread that acquired the speaker. So the whole sound — acquire, frames,
release — must happen in the timer service, without waiting (every timer of the system shares it) and without logging (1 KB).

**Code Solution**
```c
// platform/vp_sound.c
static void sound_timer_callback(void* context) {              // every frame of the session, in the timer service
    VineApp* app = context; VpSound* sound = &app->sound;
    if(sound_flag(&sound->done)) return;                         // the tick stops the timer
    if(!sound->held) {
        if(!furi_hal_speaker_acquire(0U)) { sound->busy = true; sound_set_flag(&sound->done); return; } // never waits
        sound->held = true; sound->started = furi_get_tick();
    }
    if(sound->fading) sound_fade_frame(sound);                   // SIREN_RELEASE_MS in SIREN_FRAME_MS steps, then release
    else if(sound->kind == VpSoundConfirm) sound_confirm_frame(app, sound);
    else sound_tone_frame(app, sound);                           // the whoops, a melody or the error beep (2.0: vp_siren_tone_frame)
}
static void sound_reap(VpSound* sound) {                         // the main tick, once `done` is set
    furi_timer_stop(sound->timer);
    furi_timer_flush();                                          // no callback of this session runs any more
    if(sound->kind != VpSoundConfirm) vp_diag_leave(VpOpSiren);
    sound->active = false;
}
```
`vp_sound_request()` starts a sound at once from the thread that asks (the siren from the radio worker, at the moment of its
lights) and records the operation; a request while a sound plays waits (one per kind, the siren before the preview). The
callback reads mute / stealth / the volume with `furi_mutex_acquire(state_lock, 0)` and keeps the values of the frame before
when the lock is busy. The exit sets `quit`: a playing sound fades out, `vp_sound_deinit()` waits for it (at most 500 ms).

**Verification & Debugging Loop**
```bash
set -o pipefail
grep -c "LesBuzzer\|furi_thread_alloc_ex(\"LesBuzzer" law_enforcement_sniffer/app/vp_app.c | grep -qx 0 && echo "PASS no buzzer thread" || echo "FAIL a buzzer thread"
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_firmware_facts.py | tail -n 1
python3 -I tests/check_source_contracts.py | tail -n 1
# [manual] the simulation of the sounds (several minutes): siren_extreme siren_organ siren_mute_mid siren_quit_mid siren_busy siren_volume
# SIM_SCENARIO=siren_extreme,siren_organ,siren_mute_mid MOMENTUM_DIR=$MOM python3 -I tests/run_simulation.py asan | tail -n 3
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I tests/check_source_contracts.py | tail -n 1 | grep -q "^PASS: all source-contract checks" && echo "PASS the source contracts" || echo "FAIL the source contracts"
out=$(SIM_SCENARIO=siren_volume,siren_mute_mid MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/run_simulation.py asan 2>&1) || { printf '%s\n' "$out" | tail -n 12; echo "FAIL the siren timer: volume and mute in the middle of a sound"; exit 1; }
printf '%s\n' "$out" | grep -E "scenarios, " && echo "PASS the siren timer: volume and mute in the middle of a sound"
```

---

## Build, tests and tools

### Q22. A function exists in the headers but the app cannot use it ("not exported")
**Problem**
A function that exists in the headers fails at link or load time because the firmware does not export it to apps.

**Symptoms & Logs**
Compiles, then fails to link or load with an unresolved-symbol error. In 0.3.2: `furi_hal_subghz_init()`,
`fminf()`, `fmaxf()`.

**Root Cause**
Apps may only call symbols listed with status `+` in `targets/f7/api_symbols.csv`:
```
Function,-,furi_hal_subghz_init,void,
Function,-,fminf,float,"float, float"
Function,-,fmaxf,float,"float, float"
Function,+,furi_hal_subghz_idle,void,
```
`-` means present in the firmware but not exported to external apps. The HAL is already initialized at boot, so
`furi_hal_subghz_init()` was both unavailable and unnecessary. (An external audit text called the "not exported" claim for
`furi_hal_subghz_init` unverified; in the reviewed commit the table says `-`, so the claim stands, TECHNICAL_GAPS section 6.)

**Code Solution**
```c
return (uint8_t)vp_clamp_i32((int32_t)current + direction, SENSITIVITY_MIN, SENSITIVITY_MAX);   // instead of fminf / fmaxf
```
Every other call is checked by `tests/check_api_symbols.py` (functions called as `name(` and variables referenced as
`&name` for the `message_*`, `sequence_*` and `furi_hal_*` families, minus what the file defines itself; `FURI_LOG_*`
and `UNUSED` are macros).

**Verification & Debugging Loop**
```bash
MOM="${MOM:-/root/Momentum-Firmware}"
MOMENTUM_DIR="$MOM" python3 -I tests/check_api_symbols.py --self-test      # the checker flags furi_hal_subghz_init and fminf
MOMENTUM_DIR="$MOM" python3 -I tests/check_api_symbols.py                  # the app only uses exported (+) symbols
```
If a new call shows up as `NOT EXPORTED`, replace it with a local helper; if it shows `unknown`, the name is not in
the table at all (typo, or a symbol that does not exist in this SDK version).

---

### Q23. `-Werror` flags of fbt: double promotion, unused statics, 32-bit formats
**Problem**
fbt's `-Werror` flags reject float promotion, unused static functions and wrong 32-bit `printf` formats.

**Symptoms & Logs**
```
error: implicit conversion from 'float' to 'double' when passing argument to function [-Werror=double-promotion]
error: 'foo' defined but not used [-Werror=unused-function]
error: format '%u' expects argument of type 'unsigned int', but argument 3 has type 'uint32_t' {aka 'long unsigned int'} [-Werror=format=]
```

**Root Cause**
`site_scons/cc.scons` compiles with `-Wall -Wextra -Werror -Wno-error=deprecated-declarations -Wredundant-decls
-Wdouble-promotion -Wundef` (external apps add `-Wno-strict-prototypes`, `-std=gnu2x`). The Cortex-M4F has a
single-precision FPU only, so passing a `float` to a `printf`-style `%f` promotes it to `double` (software). Every
RSSI value is therefore converted to an integer before it is printed. A `static` function that nothing calls is an
error under `-Wall`, so a helper that only the tests call has to be an exported function of `core/`, declared in its header and
used by the app too (the architecture check demands a user for every export, Q32). On this target `uint32_t` / `int32_t` are `long` types: `%lu` / `%ld`.

**Code Solution**
```c
int32_t vp_rssi_to_dbm(float rssi) {               // NaN and out-of-range handled before the cast
    if(!(rssi > (float)RSSI_MIN_DBM)) return RSSI_MIN_DBM;
    if(rssi >= (float)RSSI_MAX_DBM) return RSSI_MAX_DBM;
    return (int32_t)(rssi - 0.5f);
}
snprintf(line, sizeof(line), "RSSI %ld   THR %ld dBm", snap->rssi_dbm, high);     // int32_t -> %ld
```
Float literals carry the `f` suffix; there is no `%f`, no `double`, no `fminf` / `fmaxf` / `roundf`.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import re
c = ''.join(open(p).read() for p in sorted(__import__('glob').glob('law_enforcement_sniffer/**/*.[ch]', recursive=True)))
print('PASS' if not re.search(r'%[-0-9.]*[feEgG]\b', c) and '(double)' not in c else 'FAIL', 'no floating point formatting, no double cast')
s = re.sub(r'/\*.*?\*/', '', c, flags=re.S); s = re.sub(r'//[^\n]*', '', s)
names = set(re.findall(r'^static\s+(?:const\s+)?[\w\s\*]*?\b(\w+)\s*\([^;{]*\)\s*\{', s, flags=re.M))
names |= set(re.findall(r'^static\s+[\w\s\*]+\n\s*(\w+)\s*\(', s, flags=re.M))
names = {n for n in names if not n.startswith('__')}  # 2.0: `static __attribute__((...))` is not a function name
unused = sorted(n for n in names if len(re.findall(r'\b%s\b' % re.escape(n), s)) < 2)
print('PASS' if names and not unused else 'FAIL', '%d static functions, none unused (%s)' % (len(names), ', '.join(unused)))
EOF
```
The compiler is the real judge: `./fbt fap_law_enforcement_sniffer` (Q25). On a failure, the first `error:` line is the one to
fix.

---

### Q24. The whole file fails with unrelated errors after a `*/` inside the header comment
**Problem**
A `*/` inside a block comment ends it early and the rest of the comment is parsed as C.

**Symptoms & Logs**
A flood of syntax errors that starts inside the header comment, although the first code line looks fine; the exact text
depends on the compiler, because the rest of the comment is parsed as C.

**Root Cause**
C block comments do not nest and end at the first `*/`. The build instructions in the header comment contained the
path `build/f7-firmware-*/.extapps/...`; the characters `*/` in `firmware-*/` closed the comment in the middle of the
sentence, and the rest of the text was parsed as code. It was found while the header was being written, by compiling the file on the host, before the file reached a device or a build
server.

**Code Solution**
```c
 * Build:  copy the whole law_enforcement_sniffer/ folder (it holds application.fam, icon.png, images/ and
 *         every source file) into applications_user/ of the Momentum tree, then
 *         ./fbt fap_law_enforcement_sniffer        (result: build/f7-firmware-<variant>/.extapps/law_enforcement_sniffer.fap)
 */
```
The variant is written as `<variant>`, never as a glob. Every one of the source files must keep each block comment closed exactly once, by the `*/` that was meant to close it.

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
from pathlib import Path

def problems(text):
    """Walks C text with the states code / block comment / line comment / string / char; reports every
    `*/` met outside a comment (a comment that was closed early) and every unterminated comment."""
    i, n, state, found = 0, len(text), 'code', []
    while i < n:
        two = text[i:i + 2]
        if state == 'code':
            if two == '/*': state = 'block'; i += 2; continue
            if two == '//': state = 'line'; i += 2; continue
            if text[i] == '"': state = 'str'
            elif text[i] == "'": state = 'chr'
            elif two == '*/': found.append('stray */ at offset %d' % i)
        elif state == 'block':
            if two == '*/': state = 'code'; i += 2; continue
        elif state == 'line':
            if text[i] == '\n': state = 'code'
        else:
            if text[i] == '\\': i += 2; continue
            if text[i] == ('"' if state == 'str' else "'"): state = 'code'
        i += 1
    if state == 'block': found.append('unterminated block comment')
    return found

early = '/* build/f7-firmware-*/.extapps/x.fap */\nint x;\n'      # the original defect
print('PASS' if problems(early) and not problems('/* build/f7-firmware-<variant>/ */\nint x;\n') else 'FAIL', 'the scanner reports the early close and accepts the fix')
files = sorted(Path('law_enforcement_sniffer').rglob('*.[ch]'))
bad = {str(p): problems(p.read_text()) for p in files if problems(p.read_text())}
print('PASS' if not bad else 'FAIL', '%d source files, no comment closed early or left open %s' % (len(files), bad or ''))
PYEND
```
Same trap for any path or glob (`*/`, `**/`) written inside a block comment: use `//` lines or write `<variant>`.

---

### Q25. How to read a failed build, and how this release was built and checked
**Problem**
scons reports only that a target failed; how to find the cause, and how can anyone check that this release really builds?

**Symptoms & Logs**
```
scons: *** [build/f7-firmware-C/.extapps/law_enforcement_sniffer/....o] Error 1
```
The summary line says that a target failed, not why; the compiler message is printed above it.

**Root Cause**
scons prints one summary line per failed target; the compiler message that explains it was printed
above that line, and a different error can end in the same summary line. Reading only the last line hides the cause.

**Code Solution**
```bash
cd /root/Momentum-Firmware
cp -r /path/to/law_enforcement_sniffer applications_user/        # the whole app folder (Q39)
./fbt fap_law_enforcement_sniffer 2>&1 | tee build.log
grep -n "error" build.log | head -20        # the first error is the real one
```
Fix the first error, rebuild, and confirm that exact line is gone; a different error can produce the same summary
line. Default output: `build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap`.

How this release was checked. First, in a sandbox without the ARM toolchain: the real Momentum headers at the
pinned commit with stub libc headers for newlib-like type sizes, fbt's warning flags, once with clang
(`--target=arm-none-eabi -mcpu=cortex-m4 -mfloat-abi=hard`, syntax-only) and once with the GCC frontend (`-m32`,
`-O0` and a full `-Os` pass with `-Wstack-usage`, `-Wformat-overflow`, `-Wmaybe-uninitialized`): zero diagnostics.
The same kind of setup reproduced the two `-Werror=sign-compare` errors of 0.3.2 (Q6), which is the control that
shows it is not blind. Then, once an ARM compiler could be fetched, the real build: `./fbt fap_law_enforcement_sniffer` against
Momentum `d3f89df` (API 87.1) with arm-none-eabi-gcc 12.3.1 ran to the end, exit 0, no warning from this app: v0.6.1 gave a `.fap` of 23,796 B (release) and 32,700 B
(`DEBUG=1 COMPACT=0`); v0.8.0 (34 modules, placeholder splash, siren) gave 32,324 B (release) and 37,392 B (`DEBUG=1 COMPACT=0`), v0.8.1 (the supplied splash and icon) gave 32,236 B (release) and 37,308 B, v0.8.2 (PMR window 6 ms) gave 32,244 B (release) and 37,316 B, 1.0.0 (76 source files) gave 93,352 B (release) and 109,580 B, and this release, 1.1.0 (86 source files: the two languages, the organ tone, the build stamp), gives 113,984 B (release) and 130,808 B (`DEBUG=1 COMPACT=0`) (up to 1.0 this sentence gave the size of the current build to v0.9.0, a slip of an older template),
`APPCHK` ok (fbt also prints two warnings about the manifests of *other* apps, `Invalid appid '.cli_gui'` and `'.f0_mtp'`,
which are noise, Q1; the growth is analyzed in Q32). The icon conversion needs a `heatshrink` tool on `PATH`. The printed compile line was `-std=gnu2x -Wall -Wextra -Werror
-Wno-error=deprecated-declarations -Wredundant-decls -Wdouble-promotion -Wundef ... -Os`. fbt rejected GCC 13.3.1
outright ("Toolchain version is not supported", it accepts 12.3.x and 13.2.x), so if you point `FBT_NOENV=1` at a
newer system GCC expect that message, not a source error. The sandbox deviations (hand-fetched submodules, helper
tools, no official toolchain binary) are in `TECHNICAL_GAPS.md` section 8.2. What remains unproven is the run on a
device.

**Verification & Debugging Loop**
```bash
# [manual] on your Pi, after a successful ./fbt fap_law_enforcement_sniffer
ls -l build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap
# copy it to the Flipper (SD card): /ext/apps/Sub-GHz/law_enforcement_sniffer.fap, then start it and check, in this order:
#  1. the splash picture with "v1.1.0." and the build stamp, and a progress bar, for at most 3 s (a key after 0.3 s skips it),
#     then the radar screen with the title "VINE POLITIA PRO", in Romanian at the first start ("Mod: Hibrid")   (Q3, Q17, Q74)
#  2. keys react (OK long = settings, Back short = full recalibration since 2.3), Back long returns to the Apps menu with a double beep   (Q4, Q5, Q45)
#  3. CLI `log` shows "v1.1.0.<stamp> start: N uplinks loaded", "Preferences: language ro, siren tone classic (defaults)", the
#     "Siren: ..." line, the "Radio: ..." line (the antenna in use, Q50), the band caveat of 380-385 MHz (Q30) and the noise floors
#  4. BACK short (full calibration, 1.0; 2.3): the frequency changes and a strong site adds "Discovery added N uplinks, config saved"
#  5. restart: the app opens in HYBRID with the same UL count (1.0: every start is HYBRID); settings row RO/EN to the right:
#     every screen is English, and stays English after the next restart                              (Q62)
#  6. CLI `ps`: VineRadio, VineMotion and VineBuzzer keep at least 512 B of stack free     (TECHNICAL_GAPS 3.9)
#  7. a terminal transmitting right next to the Flipper (peak -65 dBm or more) gives the siren (three whoops) and the log
#     line "ALERT TETRA UL ..., peak -NN dBm, SIREN"; a weaker one gives LED + vibration only   (Q35 - Q37)
#  8. TECHNICAL_GAPS.md section 7 holds the full device checklist (alerts, PMR, stealth, sensor)
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
( cd dist && sha256sum -c --quiet SHA256SUMS ) && echo "PASS dist/SHA256SUMS matches the release, the debug build, its ELF and its map" || echo "FAIL dist/SHA256SUMS"
grep -q "^build_status=both builds ended with exit code 0" dist/BUILD_INFO.txt && echo "PASS dist/BUILD_INFO.txt records both builds" || echo "FAIL dist/BUILD_INFO.txt"
```

---

### Q26. Why the frequency guard exists, and which bands the HAL accepts
**Problem**
Tuning outside the CC1101 bands makes the firmware crash.

**Symptoms & Logs**
Build succeeds; the device crashes (`SubGhz: Incorrect frequency during set.`) when tuned outside the CC1101 bands.

**Root Cause**
`furi_hal_subghz_set_frequency_and_path()` ends in `furi_crash()` when the frequency is outside 281-361 / 378-481 /
749-962 MHz. `furi_hal_subghz_is_frequency_valid()` accepts exactly those ranges, so the downlink (390-395 MHz), the
uplink (380-385 MHz) and PMR446 (446 MHz) are all *valid*. Valid is not *specified*: the CC1101 data sheet
bands are 300-348 / 387-464 / 779-928 MHz and the uplink lies below 387 MHz (Q30). Transmit rules (`furi_hal_subghz_check_tx`) are irrelevant:
the app never transmits. The frequencies reach the tuner from three places: the fixed grids, the list loaded from the
file (a hand-edited or corrupted file) and the list built at run time.

**Code Solution**
```c
// vp_radio_measure(): the single function that tunes the radio is also the single guard
if(!furi_hal_subghz_is_frequency_valid(freq)) return result;
// the worker loop checks the picked channel as well (a bad entry costs 100 ms of idle, never a crash)
// config entries are additionally limited to the 25 kHz grid 380.0125-384.9875 MHz when they are parsed
```

**Verification & Debugging Loop**
```bash
cat law_enforcement_sniffer/*.c law_enforcement_sniffer/*/*.[ch] | grep -c 'furi_hal_subghz_is_frequency_valid(' | grep -q '^[2-9]' && echo "PASS guard in vp_radio_measure() and in the worker loop" || echo "FAIL guards missing"
python3 -I - <<'EOF'
valid = lambda f: 281e6 <= f <= 361e6 or 378e6 <= f <= 481e6 or 749e6 <= f <= 962e6
dl = [390012500 + i * 25000 for i in range(200)]
ul = [f - 10000000 for f in dl]
pmr = [446006250 + i * 12500 for i in range(16)]
print('PASS' if all(map(valid, dl + ul + pmr)) else 'FAIL', 'all 200 downlinks, 200 uplinks and 16 PMR channels are in a valid band')
EOF
```
Host simulation: the fake HAL aborts the run if a frequency outside the three bands is ever tuned.

---

### Q27. The host tools: what each one proves and what none of them can
**Problem**
"Compiles and passes tests" says nothing about what was proven; what does each host tool prove and what can none of them prove?

**Symptoms & Logs**
"Compiles and passes tests" without saying which tests, on what, and with what blind spots.

**Root Cause**
The application is hardware code, but most of its decisions are not. They are split on purpose (Q32), and every tool has a limit:

| Tool | What it runs | Proves | Does not prove |
|---|---|---|---|
| `python3 tests/run_logic_tests.py` | `core/*.c` compiled exactly as they are, with `tests/test_pure.c`, under ASan + UBSan: 1,873,497 checks (grid, list, config, thresholds, detector, siren rule and pause, siren waveform, scheduler, calibration math and progress, key tables, sensor decoding, shake, splash arithmetic, text folding and wrapping, report records, Markdown chunks and their checks, the crash breadcrumb, CC1101 byte decoding) | the decision logic is correct and free of undefined behavior | anything that needs Furi, a radio or timing |
| `python3 tests/probe_pure.py '<C>'` | the same `core/` code, a few statements of your own | quick experiments, the KB blocks | same as above |
| `python3 tests/check_architecture.py` | the include graph and the exports of all 104 source files: layers, `core/` without Furi, `vp_*` names, every export declared and used, headers that compile alone, no file over 400 lines | the layering is real, not a convention | behavior |
| `python3 tests/check_source_contracts.py` | the source text: 315 contracts (exact key map, ranges, I2C timeout, no transmit call, teardown order, config recovery, malloc notes, RF caveat, splash rules, siren rules, report rules, author data, radio HAL pins and reset, ...) | a refactor did not silently drop a requirement | behavior |
| `python3 tests/check_splash.py` | `images/splash.png`: 128 x 64, strictly black / white, not blank, the strip below `SPLASH_STRIP_Y` free of picture pixels for the overlay, equal to what fbt's converter builds and (with a built tree) to the heatshrink data inside the build | the picture on the device is the PNG | how it looks on the LCD |
| `python3 tests/check_docs.py` | the documents: CHANGELOG fields, SemVer order and unique ids, README sections, the Problem -> ... -> Verification loop of every KB entry, one version everywhere, the SHA-256 of the source tree and of the `.fap`, every source file named, the contract and scenario counts quoted in the text | a document cannot silently lose the required structure or drift from the code | whether the prose is true beyond the numbers and headings it checks |
| `python3 tests/check_api_symbols.py` | the source against `api_symbols.csv` | only exported symbols are used | that they are used correctly |
| `python3 tests/check_cc1101_constants.py` | every number of `core/vp_cc1101.*` and every pin of `platform/vp_radio_hal.c` against Momentum's own driver sources (header bits, register and status addresses, the frequency formula, the three HAL bands, the reference preset register by register, the external SPI handles, GDO0, the E07 amplifier pin) | the chip is addressed the way the firmware's driver addresses it | that a real E07 module answers (Q49) |
| `python3 tests/check_stack_frames.py` | the ARM build of every `.c` with `-fstack-usage` and the call graphs: the deepest chain of the app's own functions per thread entry point against a budget per thread (GUI thread draw callbacks 768 B of 2,048 B, radio worker 2,048 B of 4,096 B, motion 1,024 B, buzzer 768 B, any frame 400 B) | no draw callback or worker can overflow its stack through the app's own code (it caught a 1.8 KB frame of the About screen on the 2 KB GUI thread, Q45) | calls through function pointers and into the firmware |
| `python3 tests/decode_fault.py` | the registers of a Cortex-M4 fault captured with SWD (Q57): the flags, the region of an address, the `addr2line` commands | nothing about the app: it is a decoder, with a self-test | the load address of an external app, the cause of a fault |
| `python3 tests/fill_doc_tokens.py` | the numbers in the documents, from the logs of real runs and the real files (Q58); `--check` ties every quoted number back to a log of this source tree | no number is typed by hand or carried over | a log that was never produced |
| `python3 tests/freeze_sources.py`, `python3 tests/run_release_checks.py` | the source tree digest (`dist/SOURCES.sha256`) and every check of the release, one after the other, with a log per step in `dist/verification/` that starts with that digest (Q58) | the logs belong to the tree they sit next to | the real device |
| `python3 tests/run_static_analysis.py` | GCC `-fanalyzer` and clang `--analyze` over every `.c` file with the firmware's flags and headers; the warnings are printed for a person to judge | the tools ran and what they said | whether a warning is a defect: the verdicts of 1.1 are in `archive/1.1.0/AUDIT_REPORT.md` |
| `python3 tests/gen_changelog_md.py` | `CHANGELOG.md` from `CHANGELOG.yaml`; `--check` fails when they differ | the short changelog is never edited by hand | |
| `python3 tests/run_simulation.py` | **every module**, unmodified, against fake Furi / CC1101 / I2C / SD / GUI (real u8g2 + real Flipper fonts) and the icon header built the way fbt builds it: 126 scenarios, 39,994 checks under ASan + UBSan and 126 scenarios, 39,934 checks under TSan, plus the splash overlay switched off, plus the whole suite once more on the external-module model (`SIM_EXT=pa4` and `SIM_EXT=pc3`, Q50) | start-up, splash, key handling, screens (no text leaves 128 x 64), scheduling, calibration, discovery, config files, alerts, siren, stealth, sensor, exit order, no data race or leak in the model | real RSSI values, real `furi_delay_ms` jitter, Furi scheduler behavior, SD card behavior, the sound of the buzzer, real I2C devices, battery |
| `python3 tests/run_mutation_controls.py` | 242 deliberate defects, one at a time, each given to the tool that must catch it | every checker above can fail on the defect it guards (Q38) | defects nobody thought of |
| `python3 tests/run_kb_checks.py` | every verification block of this file | the claims of the entries stay true | the manual blocks |

The simulation is timing based (it runs in real time, about 14 minutes per sanitizer for the whole suite) and uses the host's scheduler: on a
heavily loaded machine a timing check can fail without the application being wrong, so repeat a failed run once before
suspecting the code. Do not run two simulations at the same time: with several sanitizer runs sharing the two cores of the build sandbox, `tick_wrap_alert` (a re-alert 3.2 s after the first alert in one TSan run) and `siren_extreme` (no second siren within 8 s) failed now and then in 0.8.1 work; they were made less dependent on timing (event-based waits, a continuous carrier in `tick_wrap_alert`, VP-128) and passed in every later run (14 isolated TSan runs of the old form, 3 of them under a 4-busy-loop load, plus the full runs), but the cause of the short gap was not reproduced and is not proven.

**Code Solution**
```bash
python3 tests/run_logic_tests.py
python3 tests/check_architecture.py
python3 tests/check_source_contracts.py
python3 tests/check_docs.py
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_api_symbols.py
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_cc1101_constants.py
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/check_stack_frames.py   # needs the ARM toolchain and a built tree
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_simulation.py all      # or: asan | tsan | noprobe
```
`run_simulation.py` needs only `lib/u8g2` from a Momentum checkout (the renderer), Pillow (the splash PNG is converted the way fbt does it) and gcc or clang.

**Verification & Debugging Loop**
```bash
python3 -I tests/run_logic_tests.py | tail -n 1
python3 -I tests/check_architecture.py | tail -n 1
python3 -I tests/check_source_contracts.py | tail -n 1
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_api_symbols.py --self-test
```
```bash
# [manual] a few minutes per sanitizer
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_simulation.py asan
# expected last lines: "126 scenarios, 39,994 checks, 0 failures" and "== asan: exit code 0 ==" (TSan: 39,934 checks)
```
A control for the simulation itself: a scenario that is expected to fail (for example a carrier that is never
generated) must fail; the harness aborts with an explicit message when the app calls the fake HAL in an illegal
way (wrong chip state, out-of-band frequency, `furi_check` conditions of the real dispatcher); and `tests/run_mutation_controls.py` (Q38) shows that the simulation scenarios of the splash and of the siren fail when their feature is broken.

---

### Q28. The GitHub Actions route (when the Pi is not at hand)
**Problem**
A local fbt build needs the Pi (or another Linux machine with the Momentum tree); how can the `.fap` be produced without it?

**Symptoms & Logs**
Without a local Momentum tree nothing builds the `.fap`; the authoring sandbox has no access to the official fbt toolchain download (TECHNICAL_GAPS 8.2).

**Root Cause**
`./fbt` downloads its own toolchain on first use, so a stock GitHub runner can produce the `.fap`. The workflow lives
only in the GitHub repository (`.github/workflows/build-fap.yml`), never in the Flipper folder. This environment has
no link to your GitHub account, so the workflow has **never run**; it was validated as YAML and by reading it
against the actions' documented inputs, and its shell steps (build `heatshrink`, copy the folder, `./fbt fap_law_enforcement_sniffer`) were run by hand in the sandbox.

**Code Solution**
Four jobs: `checks` (logic test, architecture, source contracts, splash picture, document structure and consistency), then `build` (Momentum at the reviewed commit
`d3f89dfe2ef6b01839201598e9be1590cba80322`, API symbol check, a `heatshrink` command line tool built from the tag `v0.4.1` for the icon converter, `cp -r app/law_enforcement_sniffer momentum/applications_user/`, `./fbt fap_law_enforcement_sniffer`, artifact
`law_enforcement_sniffer-fap` = `.fap` + `build-info.txt` with the commit, API version, size and SHA-256), `simulate` (ASan +
UBSan, TSan and the splash overlay switched off; it checks out only `lib/u8g2` of Momentum) and `controls` (the negative controls of Q38). Design points:
* `shell: bash` makes GitHub run `bash -eo pipefail`, so a failing `./fbt` is not hidden by `| tee`.
* `permissions: contents: read`, `persist-credentials: false`: the job has no write token to leak.
* A manual run (`workflow_dispatch`) accepts another Momentum branch, tag or SHA to test a newer SDK.
* The actions are referenced by major-version tag (`actions/checkout@v4`, `actions/upload-artifact@v4`). A tag is mutable;
  if you want immutable references, replace each with the commit SHA shown on the action's release page. SHA pins that
  could not be verified were deliberately not copied from earlier files.
* TSan needs `vm.mmap_rnd_bits=28` on current runners; the workflow sets it (a documented workaround, unverified on your
  runner image).
* Which Python module or tool the runner's fbt finds for the icon conversion is not known from here; the workflow therefore provides the command line tool (the converter falls back to it).

**Verification & Debugging Loop**
```bash
python3 -I - <<'PYEND'
import re
try:
    import yaml
except ImportError:
    raise SystemExit('SKIP (PyYAML not installed): pip install pyyaml')
d = yaml.safe_load(open('.github/workflows/build-fap.yml'))
jobs = d['jobs']
print('PASS' if set(jobs) == {'checks', 'build', 'simulate', 'controls'} else 'FAIL', 'jobs:', sorted(jobs))
txt = open('.github/workflows/build-fap.yml').read()
print('PASS' if './fbt fap_law_enforcement_sniffer' in txt and 'persist-credentials: false' in txt and 'permissions:\n  contents: read' in txt else 'FAIL', 'build command, read-only token')
print('PASS' if 'cp -r ../app/law_enforcement_sniffer applications_user/' in txt and 'heatshrink' in txt else 'FAIL', 'the whole app folder is copied, heatshrink is provided')
print('PASS' if not re.search(r'uses: [^@\n]+@(main|master)\b', txt) else 'FAIL', 'no floating action refs')
PYEND
```
```bash
# [manual] push the repository, open Actions -> Build FAP -> the run; on success download the artifact law_enforcement_sniffer-fap
```
When the run fails, the job summary shows the first error lines of `build.log` and the full log is kept as the artifact
`build-log`.

---

### Q38. What the architecture check and the mutation controls prove, and how a check that cannot fail is found
**Problem**
A green checker proves nothing if it has never been seen failing. The split into layers (Q32) and the new siren rules (Q35 - Q37) are protected by scripts; each script has to be shown able to fail on the exact defect it guards against.

**Symptoms & Logs**
Two silent failure modes of host tooling:
* a regular expression that no longer matches anything (after a rename) turns "every rule holds" into "no rule was checked";
* a refactor that moves the guarded text into another file leaves the check green and the guarantee gone.
```
$ python3 tests/check_architecture.py | tail -n 1
PASS: architecture checks   <- also printed when the include scan found 0 includes
```
**Root Cause**
Checkers are code and have bugs; the only evidence that a check works is a failing run on a known defect. `tests/run_mutation_controls.py` is that evidence: for every row of its `MUTATIONS` table it (1) copies the project to a temporary directory, (2) runs the tool on the untouched copy and requires success (the baseline: a failure caused by the environment must not count as a catch), (3) applies exactly one defect (the text to replace must occur exactly once, otherwise the row is void), (4) runs the tool again and requires a non-zero exit code.

| Group | Rows (defect -> tool that must fail) |
|---|---|
| layers | `core/` includes Furi; `core/` includes `platform/`; `platform/` includes `ui/` -> `check_architecture.py` |
| requirements | OK-long text changed; splash view not removed before `view_dispatcher_free` -> `check_source_contracts.py` |
| SDK | a call to a function the firmware does not export -> `check_api_symbols.py` |
| splash | no skip guard; progress bar reversed; `SPLASH_MAX_MS` over budget -> logic tests / `_Static_assert`; tick no longer drives the splash; Back consumed; skip guard removed (simulation); the overlay drawn in black on the dark artwork -> source contracts and simulation `splash_timeout`; `SPLASH_ART_DARK` declared wrongly for the shipped picture -> `check_splash.py` |
| PMR window | the window back at 16 ms -> logic tests and simulation `pmr_hybrid` (visit rate); a window shorter than `2 x MIN_HITS` -> the `_Static_assert` of `core/vp_config.h` (a build error) |
| siren | `>=` changed to `>`; pause counted from the start of the sound; non-wrap-safe tick comparison -> logic tests; the literal 31.2 s `ALERT_COOLDOWN_MS`; `message_delay_60`; a blocking notification call; the PMR exclusion removed -> source contracts; a muted period that uses up the siren -> simulation `siren_mute_stealth`; an exported function nobody declares or uses -> `check_architecture.py` |

Two rows exist because a first version of the table was wrong: the row "a `view/` file includes a `workers/` header" was *not* caught, because that include is legal (a higher layer may include a lower one); it was replaced by "`platform/` includes `ui/`", which is an upward include. A control whose defect is not a defect is as useless as a blind checker, and the baseline step is what exposes both.

**Code Solution**
```python
# tests/run_mutation_controls.py, one row (id, tool, file, text, replacement, what the defect is)
("siren-threshold-exclusive", "logic", "law_enforcement_sniffer/core/vp_detect.c",
 "return peak_dbm >= RSSI_EXTREME_THRESHOLD_DBM;", "return peak_dbm > RSSI_EXTREME_THRESHOLD_DBM;",
 "exactly -65 dBm no longer counts as extreme"),
```
Run `python3 tests/run_mutation_controls.py fast` for the rows that need only the fast tools, without `fast` for the rows that run the simulation (about a minute each). The exit code is 0 only when every defect was caught and every baseline passed.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'PYEND'
import runpy
rows = runpy.run_path('tests/run_mutation_controls.py', run_name='not_main')['MUTATIONS']
ids = [r[0] for r in rows]
bad = [r[0] for r in rows if open(r[2], encoding='utf-8').read().count(r[3]) != 1]
print('PASS' if not bad else 'FAIL', '%d mutation rows, each text occurs exactly once in the tree %s' % (len(rows), bad or ''))
print('PASS' if len(ids) == len(set(ids)) else 'FAIL', 'row ids are unique')
tools = {r[1] if isinstance(r[1], str) else 'sim' for r in rows}
print('PASS' if {'arch', 'contracts', 'api', 'logic', 'sim'} <= tools else 'FAIL', 'every tool has at least one control:', sorted(tools))
PYEND
```
```bash
# [manual] about 10 minutes: every defect must be caught
MOMENTUM_DIR=/root/Momentum-Firmware python3 tests/run_mutation_controls.py
# expected last line: "<N> defects caught, 0 escaped, 0 void, 0 skipped"
```
When a row escapes, either the tool is blind (fix the tool and keep the row) or the defect is not a defect (fix the row). Never delete a row to make the run green.

---

### Q39. How fbt builds an app that has sub-folders, and why the folder holds compile inputs only
**Problem**
`./fbt fap_law_enforcement_sniffer` must compile the 43 `.c` files (86 files with their headers) of five sub-folders plus a generated icon header, and the project also carries documents, tests and tools that fbt must never see.

**Symptoms & Logs**
The linker error was reproduced in the sandbox build against the pinned Momentum tree (a file `notes.csv` placed in the app folder); the manifest warning is the message `LoadAppManifest()` prints, read from the source:
```
fbt: warning: App folder '.../applications_user/law_enforcement_sniffer': missing manifest (application.fam)
ld: .../applications_user/law_enforcement_sniffer/notes.csv:0: syntax error
scons: *** [build/f7-firmware-C/.extapps/law_enforcement_sniffer_d.elf] Error 1
```
The first appears when `application.fam` is not directly inside the folder that was copied (for example after copying the whole repository, which puts it one level deeper); the second when a non-source file with a name that matches the source glob sits inside the app folder.

**Root Cause**
Facts read from `scripts/fbt_tools` of the pinned commit:
* `LoadAppManifest()` globs `application.fam` directly inside every folder under `applications_user/`; it does not search deeper. So the folder that is copied is the app folder, and `application.fam` is its direct child.
* `GatherSources([app.sources, "!lib"], work_dir)` with the default `sources=["*.c*"]` collects matching files **recursively**, and excludes folders named `lib`. Sub-folders therefore need no entry in the manifest, and no folder may be called `lib`.
* `CPPPATH` contains the app folder, so `#include "core/vp_util.h"` resolves from any file; the generated `law_enforcement_sniffer_icons.h` is found through the build work directory.
* Everything fbt does not recognize as a source stays unused, but a file whose name matches `*.c*` (for example `notes.csv`, `data.cfg`) is handed to the compiler or linker.

That is why the repository has two levels: the repository root holds `README.md`, `CHANGELOG.yaml`, `KNOWLEDGE_BASE.md`, `TECHNICAL_GAPS.md`, `tests/`, `dist/`; the sub-folder `law_enforcement_sniffer/` holds only compile inputs (`.c`, `.h`, `application.fam`, `icon.png`, `images/splash.png`).

**Code Solution**
```bash
# on the Pi, from the repository root
cp -r law_enforcement_sniffer /root/Momentum-Firmware/applications_user/
cd /root/Momentum-Firmware && ./fbt fap_law_enforcement_sniffer 2>&1 | tee build.log
# result: build/f7-firmware-C/.extapps/law_enforcement_sniffer.fap  -> copy to the SD card as /ext/apps/Sub-GHz/law_enforcement_sniffer.fap
```
Copy the folder, not its contents and not the repository: the destination of `cp -r` is the parent directory `applications_user/`, so the result is `applications_user/law_enforcement_sniffer/application.fam`. An installed single-file version (0.6.1 and older) is overwritten file by file, because the new entry file has the same name `law_enforcement_sniffer.c`, as do `application.fam` and `icon.png`; no stale source remains.

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'PYEND'
import re
from pathlib import Path
app = Path('law_enforcement_sniffer')
files = sorted(str(p.relative_to(app)) for p in app.rglob('*') if p.is_file())
allowed = lambda f: re.fullmatch(r'(app|core|platform|ui|workers)/vp_[a-z0-9_]+\.[ch]|law_enforcement_sniffer\.c|application\.fam|icon\.png|images/[a-z0-9_]+\.png|assets/lang/[a-z]{2}\.lng|assets/report/note\.txt|assets/sounds/custom_melody\.csv', f)
stray = [f for f in files if not allowed(f)]
print('PASS' if not stray else 'FAIL', '%d files in law_enforcement_sniffer/, none outside the compile inputs %s' % (len(files), stray or ''))
print('PASS' if (app / 'application.fam').is_file() else 'FAIL', 'application.fam is a direct child of the app folder')
print('PASS' if not [p for p in app.rglob('*') if p.is_dir() and p.name == 'lib'] else 'FAIL', 'no folder is called lib (excluded by GatherSources)')
print('PASS' if not [f for f in files if re.search(r'\.c', f) and not f.endswith(('.c', '.h')) and not f.startswith('assets/')] else 'FAIL', 'no non-source file outside assets/ matches the *.c* glob')
print('PASS' if 'sources=["*.c", "!assets"]' in (app / 'application.fam').read_text() else 'FAIL', 'application.fam excludes assets/ from the sources (2.3: the .csv example melody would match *.c*)')
PYEND
MOM="${MOM:-/root/Momentum-Firmware}"
[ -f "$MOM/scripts/fbt_tools/sconsrecursiveglob.py" ] || { echo "SKIP (no Momentum checkout at $MOM)"; exit 0; }
grep -q 'sources: List\[str\] = field(default_factory=lambda: \["\*.c\*"\])' "$MOM/scripts/fbt/appmanifest.py" && echo "PASS default source glob is *.c*" || echo "FAIL default source glob"
grep -q 'GatherSources(' "$MOM/scripts/fbt_tools/fbt_extapps.py" && grep -q 'GlobRecursive(' "$MOM/scripts/fbt_tools/sconsrecursiveglob.py" && echo "PASS sources are gathered recursively" || echo "FAIL recursive gathering"
```
```bash
# [manual] on the Pi: the real build; the first lines of the result must contain "CC applications_user/law_enforcement_sniffer/core/..." and end with APPCHK
cd /root/Momentum-Firmware && ./fbt fap_law_enforcement_sniffer 2>&1 | grep -E "CC |LINK|APPCHK|error"
```
A stray file shows up as a `CC` or `LD` line for a name that is not yours; delete it from the app folder (it belongs in the repository root or in `tests/`).

---

### Q50. Testing a chip that is not there: the module model, SIM_EXT, and negative controls for the radio HAL
**Problem**
Nothing of the external-radio code may be tested on a real AIO board in this project, yet it has to be right the first time on a real one: a wrong byte on a real E07 module cannot be undone by a log. The test environment must therefore (1) behave like the chip and like the firmware's SPI layer, including their rules, (2) let every other scenario of the suite run on the module as well,
and (3) prove that each safety rule of the HAL has a test that fails when the rule is removed.

**Symptoms & Logs**
* The model aborts the run on a violation of the rules that the firmware enforces with `furi_check()` or the chip enforces with its protocol: a bus handle that is acquired before it is initialized or an acquire / release / trx that does not pair up; CS not low from acquire to release; a byte clocked while SO is high; a status register read without the burst bit; any strobe except SRES / SCAL / SRX / SIDLE / SPWD / SFRX / SNOP (the app is receive only);
  a register written outside IDLE, or SCAL / SFRX / SPWD from another state; an EXTI callback on a pin other than PB2, bound twice, or while GDO0 carries a toggling signal. So a passing scenario includes "the app speaks the protocol".
* Escaped defect, found and closed during 0.9.0: the control `hal-rssi-state-unchecked` (remove the status-state check from `get_rssi`) was **not caught** by the first scenario that kills the module, because the next tune fails first and the RSSI read is never reached. A new hook (`sim_ext_kill_after_rssi()`) and the scenario `ext_dies_mid_window` kill the module after the tune and one RSSI read; with the check removed
  a report row appears at -74 dBm and the scenario fails. Moral: a control that has never been seen failing, or a scenario that never reaches the line it claims to test, proves nothing.

**Root Cause**
1. *A model with the rules of the chip.* `tests/sim/sim_ext_radio.inc` implements the CC1101 as the app sees it: the status byte, SO low after the crystal start, the state machine IDLE / RX / calibrate, the register file with the reset values (IOCFG0 = 0x3F), the preset registers, PATABLE, VERSION 0x14 or 0x04, the RSSI of the simulated air (`last_rssi` decoded from the same two's complement), SPWD, SRES, the EXTI line of PB2 driven by the IOCFG0 bits, and the faults the scenarios need:
   no module, a wrong VERSION, a corrupted register, a foreign configuration, an ignored SRES, a stuck SO, no GDO0, death after N accesses, death after an RSSI read, a stuck bus in the middle of a run, a restart.
2. *Two wirings, one switch.* The module sits on CS = PA4 or PC3 (the other wiring's chip select is held high while this one is used: control `hal-other-cs-not-held`). `SIM_EXT=pa4` or `SIM_EXT=pc3` puts **every** scenario of the suite on the module instead of the internal chip (the internal chip is the default), so every scenario becomes an acceptance test of the HAL under ASan and UBSan.
3. *The scenarios are the specification.* `ext_pa4`, `ext_pc3`, `ext_version_04`, `ext_absent` (both wirings probed with reads only, pins given back), `ext_wrong_version` (nothing written to a foreign device), `ext_corrupt_register`, `ext_foreign_config`, `ext_sres_ignored`, `ext_stuck_bus` (the app never clocks bytes into a stuck bus and the start is not blocked), `ext_no_gdo0`, `ext_dies_mid_run`,
   `ext_dies_mid_window`, `ext_bus_stuck_mid_run` (the app stays responsive and exits promptly), `ext_restart` (a second run finds the module asleep and brings it up again), `ext_bus_flapping`, and since 1.1 `ext_needs_5v`, `ext_power_already_on` (the 5 V of the header, Q65) and `ext_lost_fails_over` (the failover, Q66).
4. *Negative controls for every rule.* `tests/run_mutation_controls.py` copies the project, applies one deliberate defect and requires the right tool to fail: in the logic tests (`cc1101-burst-bit-lost`, `cc1101-crystal-27`, `cc1101-rssi-offset`, `cc1101-preset-filter-wide`, `cc1101-version-accepts-any`, `cc1101-labels-swapped`, `cc1101-invalid-frequency-tuned`), against the firmware sources (`cc1101-band-edge`, `cc1101-preset-register`,
   `cc1101-crystal-27-firmware`, `hal-pc3-driven-firmware`), in the static contracts (`hal-pc3-driven`, `hal-exti-left-bound-static`, `hal-second-init`, `antenna-row-says-status`) and in the simulation (`hal-no-reset`, `hal-reset-not-proven`, `hal-version-unchecked`, `hal-other-cs-not-held`, `hal-exti-left-bound`, `hal-no-power-down`, `hal-rssi-state-unchecked`, `hal-error-logged-every-time`; since 1.1 the rows `hal-no-5v`, `hal-5v-*`, `hal-gdo2-*` and `failover-*`).
   The unmodified copy must pass the same tool first, otherwise a failure could come from the environment and not from the defect.

**Code Solution**
```c
// tests/sim/sim_ext_radio.inc: the hook that closed the escaped control
// (after the RSSI byte of the next read has been computed and served, the chip is gone: every later access reads zeros)
if(sim_ext.die_after_rssi) { sim_ext.die_after_rssi = false; sim_ext.dead_after = cc.accesses; sim_ext_stats.deaths_after_rssi++; }
```
```python
# tests/run_mutation_controls.py: the row that was blind before 0.9.0, now aimed at the scenario that reaches the line
("hal-rssi-state-unchecked", ("sim", "ext_dies_mid_window"), "law_enforcement_sniffer/platform/vp_radio_hal.c",
 " ||\n       (vp_cc1101_status_state(status) != VpCc1101StateRx)) {", ") {", "a module that went away reads as -74 dBm (raw 0) and raises alerts"),
```

**Verification & Debugging Loop**
The block imports the real table and the real runner functions of `tests/run_mutation_controls.py`, picks four rows from three different layers (the logic tests, the static contracts, the firmware comparison), checks that the unmodified copy passes each tool, applies the defect and requires the tool to fail. The full table (fast and simulation rows) is run by
`MOMENTUM_DIR=... python3 tests/run_mutation_controls.py`.
```bash
set -o pipefail
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I - <<'EOF'
import os, shutil, sys, tempfile
from pathlib import Path
sys.path.insert(0, 'tests')
import run_mutation_controls as m
wanted = ['cc1101-burst-bit-lost', 'cc1101-rssi-offset', 'hal-pc3-driven', 'cc1101-band-edge']
rows = {row[0]: row for row in m.MUTATIONS}
env = dict(os.environ)
root = m.ROOT
ok = True
with tempfile.TemporaryDirectory(prefix='vp-q50-') as tmp:
    for ident in wanted:
        _, tool, rel, old, new, what = rows[ident]
        work = Path(tmp) / ident
        shutil.copytree(root, work, ignore=shutil.ignore_patterns('.git', 'dist', '__pycache__', 'build'))
        command, run_env = m.command_for(tool, work, env)
        baseline = m.run(command, work, run_env)
        target = work / rel
        text = target.read_text(encoding='utf-8')
        once = text.count(old) == 1
        target.write_text(text.replace(old, new), encoding='utf-8')
        mutated = m.run(command, work, run_env)
        good = baseline == 0 and once and mutated != 0
        ok = ok and good
        print(('PASS' if good else 'FAIL'), ident, f'baseline exit {baseline}, with the defect exit {mutated}: {what}')
        shutil.rmtree(work)
sys.exit(0 if ok else 1)
EOF
```
To add a control for a new rule, append one row to `MUTATIONS` (the text to replace must occur exactly once), run it, and only then trust the rule: a control that passes with the defect in place is blind.

---

### Q56. The stack check must start where the app starts (VP-AUD-002): the main thread's start-up chain, and the margin
**Problem**
`tests/check_stack_frames.py` measured the thread entry points (the radio, motion and buzzer workers, the draw callbacks of the GUI thread, the dispatcher callbacks) but **not** the chain that runs on the main thread of the app at start-up: `vine_app_main()` -> `vp_app_alloc()` -> `vp_app_run()` -> `vp_app_free()`. It is exactly the code that runs first, before any worker exists, and the BusFault is reported at start-up. A frame of every function can be small while the whole chain is not, and a checker that never starts at the real root proves nothing about it. A second gap: the tool printed only the used bytes of a chain, not what is left of the thread's stack for the firmware functions behind it.

**Symptoms & Logs**
* Before: no line for `vine_app_main` / `vp_app_alloc` / `vp_app_run` / `vp_app_free` in the output of the tool.
* Now each root prints its chain, its limit, the thread stack and the margin, for example (the real lines of the current build are in `TECHNICAL_GAPS.md` 3.9):
  ```text
  ok   vine_app_main              chain  556 B  (limit 2048, main thread: the whole app entry; margin 3540 B of 4096)
  ok   vp_app_alloc               chain  540 B  (limit 1024, main thread: allocation; margin 3556 B of 4096)
  ok   vp_app_free                chain  328 B  (limit 1024, main thread: teardown; margin 3768 B of 4096)
  ok   vp_app_run                 chain  320 B  (limit 512, main thread: start of the workers; margin 3776 B of 4096)
  ok   vp_radar_alloc             chain   16 B  (limit 512, main thread: radar view allocation; margin 4080 B of 4096)
  ok   vp_settings_alloc          chain  476 B  (limit 512, main thread: settings list allocation; margin 3620 B of 4096)
  ok   vp_about_alloc             chain   16 B  (limit 512, main thread: About view allocation; margin 4080 B of 4096)
  ok   vp_splash_alloc            chain   16 B  (limit 512, main thread: splash view allocation; margin 4080 B of 4096)
  ```
* A violation prints `FAIL: frame of vp_app.c:vp_app_alloc is N B (limit 400)` for a single frame and `FAIL vp_app.c:vp_app_alloc chain N B  (limit 1024, main thread: allocation; margin ...)` for a chain.

**Root Cause**
1. *A stack check is only as good as its roots.* The deepest chain of the app's own functions is computed from every root that is a thread entry or a callback; a start-up function that is not a root is invisible however large it is. `ROOT_LIMITS` in the tool now holds, besides the existing roots, `vine_app_main` (2048 B of 4096), `vp_app_alloc` (1024 B), `vp_app_free` (1024 B), `vp_app_run` (512 B) and the allocators of the views (512 B each).
2. *The numbers are the app's own frames only.* Calls through function pointers and into the firmware are not in the chain (the compiler cannot see them), so the limits are far below the thread sizes, and **the margin line says how much is left for the firmware** (thread stack minus the chain). It is an upper bound on what the app has used, not a measurement of what happens on the device.
3. *The measurement of the device is the watermark.* `STACK <place>: free watermark=N B` (Q53) and section 7 of the report are the real numbers; the tool predicts, the device decides. Neither has been compared with the other on a real Flipper.
4. *A checker has to be seen failing.* The negative control below puts a 1500-byte buffer on the stack of `vp_app_alloc` and requires the tool to refuse it.

**Code Solution**
```python
# tests/check_stack_frames.py: (name suffix, limit of the chain, stack of the thread, what it is)
ROOT_LIMITS = (
    ("draw_callback", 768, 2048, "GUI thread"),
    ("vp_radio_worker", 2048, 4096, "radio worker"),
    ("vine_app_main", 2048, 4096, "main thread: the whole app entry"),
    ("vp_app_alloc", 1024, 4096, "main thread: allocation"),
    ("vp_app_free", 1024, 4096, "main thread: teardown"),
    ("vp_app_run", 512, 4096, "main thread: start of the workers"),
    # ... the other workers and the allocators of the views
)
```

**Verification & Debugging Loop**
The first block needs the reviewed Momentum checkout built once with the app (`MOM`) and the ARM compiler on `PATH`; it prints the roots of the main thread with their margins. The second block copies the sources to a temporary directory, adds a 1500-byte buffer to `vp_app_alloc` and requires the tool to fail on exactly that function.
```bash
set -o pipefail
MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_stack_frames.py | grep -e 'vine_app_main' -e 'vp_app_alloc' -e 'vp_app_free' -e 'vp_app_run' | head -n 8
```
```bash
set -o pipefail
d=$(mktemp -d /tmp/vp-q56-XXXXXX); trap 'rm -rf "$d"' EXIT
cp -r law_enforcement_sniffer tests "$d"/
python3 -I - "$d" <<'EOF'
import sys
from pathlib import Path
p = Path(sys.argv[1]) / 'law_enforcement_sniffer/app/vp_app.c'
s = p.read_text()
old = '    VP_BOOT("A", "allocating VineApp");\n'
new = old + '    volatile char waste[1500];\n    waste[0] = 1;\n    waste[1499] = waste[0];\n'
assert s.count(old) == 1
p.write_text(s.replace(old, new))
EOF
out=$(cd "$d" && MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/check_stack_frames.py 2>&1); rc=$?
if [ "$rc" -ne 0 ] && printf '%s\n' "$out" | grep -q '^FAIL.*vp_app_alloc'; then
    echo "PASS negative control: a 1500-byte buffer in vp_app_alloc is refused ($(printf '%s\n' "$out" | grep '^FAIL.*vp_app_alloc' | head -n 1))"
else
    echo "FAIL negative control: the stack checker did not refuse the buffer in vp_app_alloc"
fi
```
When this fails on a real change, read the chain it prints, move the buffer to the heap or shrink it, and never raise a limit to make the check pass.

---

### Q57. Capturing the crash for real: SWD, the CLI log, the registers, and reading them
**Problem**
Everything that the app records about a BusFault (Q52, Q53) says **where** the run ended. It cannot say **why**: only the registers of the faulting core can. Until someone captures them, the cause of the BusFault (audit VP-AUD-001) is a hypothesis, and any change made for it is a guess. The remediation guide of 2026-11-11 says it plainly: do not guess the source of the crash.

**Symptoms & Logs**
* The device restarts a moment after the app starts (or at a later point); the CLI log ends in the middle of the start-up; `lastrun.txt` shows `a=` with the operation that was running.
* With the debugger attached, at the exception: `PC`, `LR`, `SCB->CFSR`, `SCB->HFSR`, `SCB->BFAR`. A typical bus fault reads `CFSR = 0x00008200` (PRECISERR + BFARVALID) with `HFSR = 0x40000000` (FORCED): a precise data bus error at the address in BFAR.

**Root Cause**
1. *A hardware exception does not go through the app.* The Cortex-M4 of the STM32WB55 raises a HardFault (or a BusFault if it is enabled) and the firmware restarts; the registers are valid only at that moment, in the debugger.
2. *What the registers mean.* `CFSR` = MMFSR (bits 0-7) | BFSR (8-15) | UFSR (16-31). In the BFSR: `IBUSERR`, `PRECISERR` (the address is in `BFAR` **only when `BFARVALID` is set**), `IMPRECISERR` (asynchronous: the PC is only near the cause, `BFAR` is not valid), `UNSTKERR`, `STKERR` (a bus error while stacking: usually a stack overflow). `HFSR.FORCED` says that a configurable fault escalated.
3. *The address tells the region.* A `BFAR` near zero is a null pointer; `0x2000....` is SRAM (heap, a stack, a loaded app); `0x4000....` is a peripheral (a register of a block whose clock is off, or a bus that is held); `0x0800....` is the firmware's flash.
4. *Symbols need the matching ELF.* `PC` and `LR` mean something only against the debug ELF of **the same build** (the same Momentum commit, the same `./fbt fap_law_enforcement_sniffer`). An external app is relocated into RAM when it is loaded, so an address inside the app is the load address plus the offset in the ELF: subtract the address at which the loader mapped the app before resolving it. This step follows from how the loader works and was not tried here, because no device was available.

**Code Solution**
Procedure (the guide's steps, in order):
```
1. SWD:   ST-Link-compatible debugger -> Flipper GPIO header: SWDIO = pin 12, SWCLK = pin 10, GND = pin 8, 11 or 18
2. Flipper: Settings > System > Debug = ON; firmware built in Debug mode from Momentum d3f89dfe2ef6b01839201598e9be1590cba80322;
            the app built in the same tree: ./fbt fap_law_enforcement_sniffer   (keep the debug ELF)
3. Log:   USB cable, CLI console, run `log`, then start the app; keep everything from before the start until the reset
4. Debugger at the exception: PC, LR, SCB->CFSR (0xE000ED28), SCB->HFSR (0xE000ED2C), SCB->BFAR (0xE000ED38)
5. Decode:  python3 tests/decode_fault.py --cfsr <CFSR> --hfsr <HFSR> --bfar <BFAR> --pc <PC> --lr <LR> --elf <debug.elf>
            arm-none-eabi-addr2line -f -C -e <debug.elf> <address>        (see root cause 4 for an address inside the app)
```
`tests/decode_fault.py` turns the numbers into words (which flags are set, what region an address belongs to, what a flag implies) and prints the `addr2line` commands with the Thumb bit cleared. It decodes registers; it does not know the load address of the app and says so.

**Verification & Debugging Loop**
The block runs the self-test of the decoder (eight checks on known register values: a precise bus fault, an imprecise one, a stack error, a division by zero, a null-page address, the Thumb bit) and decodes an example. After a real capture, write the result down with the round of the bisection plan (README 9.4) and the build switches used. Three outcomes are possible: the fault is in the probe of the external CC1101 (round 2 starts), in the I2C probe (round 3), or elsewhere (then the `BOOT` lines of Q53 and the PC decide where to look next). Until the registers exist, nothing in this project should be called a fix of the BusFault.
```bash
set -o pipefail
python3 -I tests/decode_fault.py --self-test | tail -n 1
# a real-looking example: a precise bus fault (CFSR 0x8200) on a peripheral address, forced to a HardFault
python3 -I tests/decode_fault.py --cfsr 0x00008200 --hfsr 0x40000000 --bfar 0x40021000 --pc 0x0800ABCD --lr 0x0800AB01 --elf debug.elf \
    | grep -c -e PRECISERR -e BFARVALID -e FORCED -e addr2line | sed 's/^/lines that name the fault: /'
```

---

### Q58. The documents must describe the snapshot: file inventory, digest, and "no artifact" as a valid state (VP-AUD-005)
**Problem**
The external audit of 0.9.0 found documents that did not agree with the source they shipped with: a scenario count that was a third of the real one, module tables that missed files, a source-tree digest that did not match `dist/SOURCES.sha256`, and a check that failed on a source-only archive only because the compiled `.fap` was missing. A reader cannot trust a document that disagrees with the files next to it, and a test that fails for a legitimate delivery gets ignored.

**Symptoms & Logs**
* `FAIL: README module map names every source file ['core/vp_md.h', ...]`; `FAIL: TECHNICAL_GAPS 8.2 quotes the source tree digest`; `FAIL: README says <n> scenarios (actual <m>)`.
* In the old tool, on an archive that had no `.fap` on purpose: `FAIL: dist/ holds exactly one .fap`.

**Root Cause**
1. *Numbers typed by hand go stale.* The counts, sizes, digests and tables of the documents are tokens written between double braces (the name of the number, for example `SCENARIOS`, `MODULE_ROWS` or `TREE_DIGEST`, inside `{{` and `}}`) that `tests/fill_doc_tokens.py` fills **from the logs of real runs and from the real files**, and refuses to fill from anything else: a token with no log behind it stays open, and `check_docs.py` fails on a token that is left in a delivered document. Nothing is estimated and nothing is carried over from an earlier version.
2. *Two different tests were one.* A **source snapshot** is the tree of `law_enforcement_sniffer/` with its documents: it must agree with `dist/SOURCES.sha256` (every file with its SHA-256; the SHA-256 of that listing is the "source tree digest" quoted by `TECHNICAL_GAPS.md` and the newest `CHANGELOG.yaml` entry), with the README module table and KB Q32 (every `.c` / `.h`, no stale name), and with the real counts. A **release artifact** is a compiled `.fap` with its `SHA256SUMS`: only when `dist/` holds exactly one `.fap` must the documents quote its size and SHA-256 and the checksum file match. A source archive without a `.fap` is a valid state (the documents then say that no artifact was built for this snapshot), never a failure, and a document must not quote a `.fap` that is not there.
3. *The digest is taken after the freeze.* `dist/SOURCES.sha256` is generated when the sources stop changing, and the documents quote it afterwards; a source edit after that invalidates the digest, so the check fails until the freeze is repeated.

**Code Solution**
```python
# tests/check_docs.py (abridged): the two modes
faps = sorted(dist.glob("*.fap")) if dist.is_dir() else []
check(len(faps) <= 1, "dist/ holds at most one .fap")
if not faps:
    check(not re.search(r"Release `\.fap`.*?\| [\d,]+ B, SHA-256 `[0-9a-f]{64}`", gaps_text), "no .fap in dist/: the documents quote none")
else:
    ...  # SHA256SUMS, size and SHA-256 in TECHNICAL_GAPS 8.2 and in the newest CHANGELOG entry
```

**Verification & Debugging Loop**
The block recomputes `dist/SOURCES.sha256` from the files with its own code (not the tool's), compares the file with the listing and the digest with the one in `TECHNICAL_GAPS.md`, and then runs the whole document check. After any source change: `python3 tests/freeze_sources.py`; `python3 tests/run_release_checks.py --skip kb` (one log per check in `dist/verification/`, each starting with the digest of the tree it ran on); the build of the `.fap` (`dist/BUILD_INFO.txt`); `python3 tests/fill_doc_tokens.py` for the documents that still have placeholders; `python3 tests/run_release_checks.py --only kb` (the blocks of this file check the finished documents, so their log comes last); then `python3 tests/check_docs.py` (it runs `fill_doc_tokens.py --check`, which ties every quoted number back to those logs through `dist/doc_values.json`). Never edit a digest or a count by hand.
```bash
# [manual] record of the version it was written for: TECHNICAL_GAPS.md is no longer in the tree (2.0: the open items are in KNOWN_ISSUES.md); the inventory and the digest are held by tests/check_docs.py
set -o pipefail
python3 -I - <<'EOF'
import hashlib, re
from pathlib import Path
files = sorted(p for p in Path('law_enforcement_sniffer').rglob('*') if p.is_file())
expected = ''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.as_posix()}\n' for p in files)
listing = Path('dist/SOURCES.sha256')
ok = listing.is_file() and listing.read_text(encoding='utf-8') == expected
print('PASS' if ok else 'FAIL', f'dist/SOURCES.sha256 lists exactly the {len(files)} files of law_enforcement_sniffer/ with their SHA-256 (recomputed here)')
digest = hashlib.sha256(listing.read_bytes()).hexdigest() if listing.is_file() else ''
quoted = re.search(r'Source tree digest `([0-9a-f]{64})`', Path('TECHNICAL_GAPS.md').read_text(encoding='utf-8'))
ok = quoted is not None and quoted.group(1) == digest
print('PASS' if ok else 'FAIL', 'TECHNICAL_GAPS.md quotes the digest of that listing:', digest[:16] + '...')
sources = [p.relative_to('law_enforcement_sniffer').as_posix() for p in files if p.suffix in ('.c', '.h')]
readme = Path('README.md').read_text(encoding='utf-8')
missing = [s for s in sources if s not in readme]
print('PASS' if not missing else 'FAIL', f'the README module table names all {len(sources)} .c / .h files {missing or ""}')
left = [t for name in ('README.md', 'KNOWLEDGE_BASE.md', 'CHANGELOG.yaml', 'TECHNICAL_GAPS.md') for t in re.findall(r'\{\{[A-Z_0-9]+\}\}', Path(name).read_text(encoding='utf-8'))]
print('PASS' if not left else 'FAIL', f'no open double-brace token in the delivered documents {sorted(set(left)) or ""}')
EOF
python3 -I tests/check_docs.py | tail -n 1
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
python3 -I - <<'EOF'
import hashlib
from pathlib import Path
files = sorted((p for p in Path('law_enforcement_sniffer').rglob('*') if p.is_file()), key=lambda p: p.as_posix())
text = ''.join('%s  %s\n' % (hashlib.sha256(p.read_bytes()).hexdigest(), p.as_posix()) for p in files)
print('PASS' if Path('dist/SOURCES.sha256').read_text() == text else 'FAIL', 'dist/SOURCES.sha256 lists the %d files of the source tree as they are' % len(files))
EOF
```

---

### Q74. The build stamp: computed by the manifest, passed as one define, the same for every build of one release
**Problem**
The owner's request of 2026-11-17 (15:09): after the version number a dot and the date of the build, year, month, day, hour and minute ("1.1.0.YYYYMMDDHHMM"). The version must stay one source of truth: `APP_VERSION` is the release that `CHANGELOG.yaml`, `fap_version` and the documents carry (Q58), and the Flipper's manifest holds a major and a minor number only.

**Symptoms & Logs**
The ways a stamp goes wrong: a stamp typed into a header goes stale at the next build; `__DATE__` / `__TIME__` give another format ("Nov 17 2026", "21:30:05"), change in every object file that uses them and make two builds of the same source differ, so the byte-identical rebuild of the release controls (Q25) could never pass; a stamp longer than the room on the splash overlaps the progress bar . In 1.1 a build started on 2026-11-17 at 21:30 shows `v1.1.0.202611172130` on the splash, and writes `v1.1.0.202611172130 start: ...` in the start log, `Vine Politia PRO 1.1.0.202611172130: run trace. ...` at the top of the run trace and `- **Versiunea aplicației:** 1.1.0.202611172130` in the report.

**Root Cause**
The moment of the build is known to the build, not to the source; it has to enter the compilation from outside, once per build, in a form that a release can fix.

**Code Solution**
```python
# law_enforcement_sniffer/application.fam (fbt executes the manifest as Python when it reads it)
_vp_stamp = _vp_os.environ.get("VP_BUILD_STAMP") or _vp_time.strftime("%Y%m%d%H%M")
if not _vp_re.fullmatch(r"20[0-9]{10}", _vp_stamp):
    raise ValueError("VP_BUILD_STAMP must be YYYYMMDDHHMM (12 digits), not '%s'" % _vp_stamp)
App(..., cdefines=[("VP_BUILD_STAMP", _vp_stamp)], fap_version="1.1.0", ...)
```
```c
// core/vp_config.h
#define APP_VERSION "1.1.0"
#ifndef VP_BUILD_STAMP
#define VP_BUILD_STAMP 000000000000 // a host build (tests, simulator) gets no stamp
#endif
#define APP_BUILD_STAMP   VP_STRINGIFY(VP_BUILD_STAMP)
#define APP_VERSION_FULL  APP_VERSION "." APP_BUILD_STAMP
_Static_assert(sizeof(APP_BUILD_STAMP) == 13U, "the build stamp is YYYYMMDDHHMM: twelve digits");
```
The stamp is the local time of the machine that builds; `VP_BUILD_STAMP` in the environment wins, so the release script exports one stamp (the time of Romania when the release build starts) and the release, the debug and the control builds all carry it: the fresh rebuild of the controls stays byte-identical. A malformed stamp stops the build in the manifest. The splash, the start log, the first line of the run trace and the version line of the report use `APP_VERSION_FULL` (a source contract forbids `APP_VERSION` alone in the code); the splash text is at most 94 px in FontSecondary ("v" + 18 characters), so the progress bar beside it is 22 px wide (84 px up to 1.0, a `_Static_assert` keeps them apart). The release files carry it too: `dist/law_enforcement_sniffer_1.1.0.YYYYMMDDHHMM_api87.1.fap` and `VinePolitiaPRO_1.1.0.YYYYMMDDHHMM_proiect_complet.zip`; `dist/BUILD_INFO.txt` has `build_stamp=`, and `tests/verify_fap.py --expect-version 1.1.0.YYYYMMDDHHMM` finds it in the binary.

**Verification & Debugging Loop**
The block executes the manifest the way fbt does (with a stand-in `App`), with and without `VP_BUILD_STAMP` and with a malformed one, compiles `APP_VERSION_FULL` with and without the define, and, when `dist/` holds a release, checks that its name and its bytes carry the stamp of `dist/BUILD_INFO.txt`. The splash scenarios find `"v" APP_VERSION_FULL` on the screen and measure it; the mutation row `version-without-stamp` must be caught. On the device: TECHNICAL_GAPS checklist item 46.
```bash
set -o pipefail
python3 -I - <<'EOF'
import os
class App:
    kw = {}
    def __init__(self, **kw): App.kw = kw
class FlipperAppType: EXTERNAL = 'EXTERNAL'
src = open('law_enforcement_sniffer/application.fam', encoding='utf-8').read()
def run(env):
    saved = dict(os.environ)
    os.environ.pop('VP_BUILD_STAMP', None); os.environ.update(env)
    try:
        exec(compile(src, 'application.fam', 'exec'), {'App': App, 'FlipperAppType': FlipperAppType})
        return dict(App.kw['cdefines'])['VP_BUILD_STAMP'], None
    except ValueError as error:
        return None, str(error)
    finally:
        os.environ.clear(); os.environ.update(saved)
stamp = run({})[0]
print('PASS' if stamp and len(stamp) == 12 and stamp.isdigit() and stamp.startswith('20') else 'FAIL', 'without VP_BUILD_STAMP the manifest stamps the minute of the build:', stamp)
print('PASS' if run({'VP_BUILD_STAMP': '202611171930'})[0] == '202611171930' else 'FAIL', 'VP_BUILD_STAMP fixes the stamp (one stamp for every build of a release)')
print('PASS' if run({'VP_BUILD_STAMP': '2026-11-17'})[1] else 'FAIL', 'a malformed stamp stops the build')
version = open('law_enforcement_sniffer/core/vp_config.h', encoding='utf-8').read().split('#define APP_VERSION "', 1)[1].split('"', 1)[0]
print('PASS' if App.kw.get('fap_version') == version else 'FAIL', 'fap_version is the release', version, '(the manifest keeps major.minor; the stamp is in the code)')
EOF
d=$(mktemp -d /tmp/vp-q74-XXXXXX); trap 'rm -rf "$d"' EXIT
V=$(sed -n 's/^#define APP_VERSION "\([^"]*\)".*/\1/p' law_enforcement_sniffer/core/vp_config.h)
printf '#include <stdio.h>\n#include "core/vp_config.h"\nint main(void) { puts(APP_VERSION_FULL); return 0; }\n' > "$d/v.c"
gcc -std=gnu2x -Wall -Werror -I law_enforcement_sniffer -DVP_BUILD_STAMP=202611171930 "$d/v.c" -o "$d/v" && [ "$("$d/v")" = "$V.202611171930" ] && echo "PASS the define becomes APP_VERSION_FULL: $("$d/v")" || echo "FAIL APP_VERSION_FULL with the define"
gcc -std=gnu2x -Wall -Werror -I law_enforcement_sniffer "$d/v.c" -o "$d/v0" && [ "$("$d/v0")" = "$V.000000000000" ] && echo "PASS a host build without the define gets twelve zeros" || echo "FAIL the host default"
python3 -I - "$V" <<'EOF'
import sys
from pathlib import Path
version = sys.argv[1]
info, faps = Path('dist/BUILD_INFO.txt'), sorted(Path('dist').glob('law_enforcement_sniffer_*.fap'))
if not info.is_file() or not faps:
    print('PASS no release in dist/ (a source snapshot): nothing to compare')
    raise SystemExit(0)
stamp = dict(l.split('=', 1) for l in info.read_text(encoding='utf-8').splitlines() if '=' in l).get('build_stamp', '')
full = version + '.' + stamp
data = faps[0].read_bytes()
print('PASS' if faps[0].name == 'law_enforcement_sniffer_%s_api87.1.fap' % full and (b'v' + full.encode()) in data else 'FAIL', '%s carries the stamp of dist/BUILD_INFO.txt and shows "v%s"' % (faps[0].name, full))
EOF
```

---

### Q75. A placeholder in an older CHANGELOG record would be filled with the numbers of a newer tree
**Problem**
Every number, digest and checksum that the documents quote comes from a run log of the tree it describes (Q58): the documents are written with placeholders and `tests/fill_doc_tokens.py` fills them. `CHANGELOG.yaml` is different from the other documents: it keeps one record per release, and the records of older releases are history, delivered with their own numbers.

**Symptoms & Logs**
While the documents of 1.1.0 were compared with the delivered 1.0.0, the working copy of `CHANGELOG.yaml` turned out to carry placeholders in the record of 1.0.0 (VP-194, the verification record, and VP-195, the build record), where the delivered file has `140 mutation-control rows; 2,131,259 logic checks`, the digest `a7ca1363...` and the `.fap` of 93,352 B. The filler fills every placeholder of a document, so the release run of 1.1.0 would have written the numbers, the digest and the checksums of 1.1.0 into the record of 1.0.0, and `tests/fill_doc_tokens.py --check` would have accepted it, because the values matched the logs of the tree in front of it.

**Root Cause**
The working copies of the documents are made from the previous release's templates; a template of a record that has since become history still had its placeholders. Nothing said which part of a document may be filled.

**Code Solution**
```python
# tests/fill_doc_tokens.py
def changelog_history_has_tokens(text: str) -> list[str]:
    starts = [m.start() for m in re.finditer(r'^  - version: "', text, flags=re.M)]
    return sorted(set(TOKEN.findall(text[starts[1]:]))) if len(starts) > 1 else []
...
history = changelog_history_has_tokens(texts["CHANGELOG.yaml"])
if history:
    raise Problem(f"CHANGELOG.yaml: placeholders below the newest version would overwrite the record of an older release: {history}")
```
The record of 1.0.0 is back as it was delivered (the history part of the 1.1.0 CHANGELOG is the delivered file from the record of 1.0.0 down, byte for byte). No delivered document was affected: the defect was in the working copy and was found before the release run. The same filler caught this entry once: the block below first wrote its test placeholder whole, the filler of the release filled it like any other, and the block failed in the release run; a document that must show a placeholder to a program builds it at run time.

**Verification & Debugging Loop**
```bash
python3 -I - <<'EOF'
import importlib.util, re
spec = importlib.util.spec_from_file_location('fdt', 'tests/fill_doc_tokens.py')
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
tok = '{' * 2 + 'LOGIC_CHECKS' + '}' * 2  # built here: written whole, the filler of the documents would fill it in this block too
newest = '  - version: "1.1.0"\n    added:\n      - id: VP-204\n        description: ' + tok + ' checks\n'
older = '  - version: "1.0.0"\n    added:\n      - id: VP-194\n        description: ' + tok + ' checks\n'
print('PASS' if m.changelog_history_has_tokens('versions:\n' + newest + older.replace(tok, '2,131,259')) == [] else 'FAIL', 'a placeholder in the newest record is filled')
print('PASS' if m.changelog_history_has_tokens('versions:\n' + newest + older) == ['LOGIC_CHECKS'] else 'FAIL', 'a placeholder in an older record is refused')
text = open('CHANGELOG.yaml', encoding='utf-8').read()
starts = [x.start() for x in re.finditer(r'^  - version: "', text, flags=re.M)]
history = text[starts[1]:]
print('PASS' if 'a7ca13636ef8f6d04a812d99f014caadf261891328bfacb55ad4f353110c29ff' in history and '93,352 B' in history and '2,131,259 logic checks' in history else 'FAIL', 'the record of 1.0.0 is the delivered one (its digest, its .fap, its numbers)')
print('PASS' if not re.search(r'\{\{[A-Z0-9_]+\}\}', history) else 'FAIL', 'no placeholder below the newest record')
EOF
```

---

### Q82. Finding the bytes when the image is over 74,000 B
**Problem**
`tests/verify_fap.py` refuses an image (`.text` + `.rodata` + `.data`) of 74,000 B or more: every byte is heap the app does not have.

**Symptoms & Logs**
`sections .text=… .rodata=… .data=0 bytes, image=74355` and `FAIL: the image the loader copies into RAM is 74355 B`.

**Root Cause**
Strings and tables count as much as code. The largest items are found on the ELF of the build, not guessed.

**Code Solution**
```bash
E=$MOM/build/f7-firmware-C/.extapps/law_enforcement_sniffer_d.elf
arm-none-eabi-nm --size-sort -S -t d "$E" | tail -40                     # the largest functions and tables
cd $MOM/build/f7-firmware-C/.extapps/law_enforcement_sniffer
find . -name "*.o" | xargs arm-none-eabi-size -t | sort -n | tail -20     # per object
for o in $(find . -name "*.o"); do arm-none-eabi-objcopy -O binary --only-section='.rodata*str1*' $o /tmp/s.bin; \
  tr '\0' '\n' < /tmp/s.bin | awk -v o=$o '{print length($0)"\t"o"\t"$0}'; done | sort -n | tail -30   # the longest literals
```
2.0 used it to find the 736 B pointer table of the texts (Q77) and the longest log lines.

**Verification & Debugging Loop**
```bash
# [manual] needs the build tree
python3 -I tests/verify_fap.py dist/law_enforcement_sniffer_2.3.0_api87.1.fap --expect-version 2.3.0 | grep -E "image|PASS: all"
```

```bash
# 2.0: what this entry checks in the current tree (the block above is the record of its own version)
out=$(MOMENTUM_DIR="${MOM:-/root/Momentum-Firmware}" python3 -I tests/verify_fap.py dist/law_enforcement_sniffer_*_api87.1.fap 2>&1) || { printf '%s\n' "$out" | grep FAIL; exit 1; }
printf '%s\n' "$out" | grep -E "^sections|image the loader"
```

---

### Q83. How the simulator models the internal chip's registers and the PLL
**Problem**
The VCO choice and the lock check of the internal chip go through SPI, which the 1.x simulator did not model for that chip.

**Symptoms & Logs**
Before 2.0: `furi_hal_spi_bus_handle_subghz` was an undefined symbol of the simulator; a scenario for a band change could only count the firmware's own calls, never a register write.

**Root Cause**
`tests/sim/sim_ext_radio.inc` knows a third bus handle, `furi_hal_spi_bus_handle_subghz`: the firmware initializes it (the app
must not), only single register accesses are allowed (a burst, a strobe or a status read aborts the run: the firmware does those),
writes only in IDLE and only to TEST0 / FSCAL2 (`other_writes` must stay 0). `sim_pll_locks()` is the PLL of both chips: the
calibration's own choice locks everywhere the app tunes, the forced high core never below 387 MHz, a scenario can make one
setting never lock (`pll_bad_core`) or fail the next calibrations (`pll_fail_next`); an RSSI read without a lock returns a strong
false level and is counted (`rssi_reads_unlocked` must stay 0). TI's rule is written out a second time in the model
(`sim_ti_high`), not taken from the app, so `tunes_off_rule` counts exactly the fallbacks.

**Code Solution**
`tests/sim/sim_ext_radio.inc` (the bus handle, the register model, `sim_pll_locks`), `tests/sim/sim_impl.c` (`sim_ti_high`), `tests/sim/scenarios_radio.inc` (the `vco_*` scenarios).

**Verification & Debugging Loop**
```bash
grep -q "furi_hal_spi_bus_handle_subghz" tests/sim/sim_ext_radio.inc && grep -q "static bool sim_ti_high" tests/sim/sim_impl.c && echo PASS || echo FAIL
# MOMENTUM_DIR=$MOM python3 -I tests/run_simulation.py asan   [manual: about 25 minutes]
```

---

### Q86. The stage codes of trace.txt, and how to read a trace of 2.0
**Problem**
The stage lines ("BOOT A: allocating VineApp", "RADIO P3: before the first SPI read (VERSION)" …) cost about 2 KB of the image,
which lives in RAM. Request B asked for short codes, keeping the diagnostics and safe mode.

**Symptoms & Logs**
A trace of 2.0 (`trace.txt`, `last_trace.txt`, `crash_trace.txt`), one line per stage:
`[412 ms, heap 97616 B] RP3`. The last line of a crashed run names the step that did not finish.

**Root Cause**
The text only has to be readable next to the code that writes it; the card needs a unique tag. A macro that takes both keeps the
sentence in the source and compiles only the code.

**Code Solution**
```c
// platform/vp_diag.h
#define VP_BOOT(stage, text) vp_diag_stage("B" stage)
#define VP_STAGE(code, text) vp_diag_stage(code)
#define VP_STACK(code, text) vp_diag_log_stack(code)
```
| Code | Stage |
|---|---|
| `B00` `B01` `B99` `B100` `B101` | entry; before / after `vp_app_alloc`; the dispatcher returned; the app freed |
| `BA` … `BV` | the steps of `vp_app_alloc` (A allocating, D diagnostics, F / G the lists, I / J notifications, K / L / M the views, O dispatcher, P / Q GUI record, R / S attach and the radar shown, T / U the radio thread, V the sound timer) |
| `R00` `R01` `R02` | radio worker entry; the radio decided; the external CC1101 lost (the internal one measures) |
| `RP0` … `RP9`, `RPE` | the external probe: 5 V, SPI handle, chip select, first read before / after, reset strobe, preset, GDO0 self-test before / after, the internal chip's preset; `RPE` the probe starts |
| `G01` `G02` | the GPS started / stopped |
| `S00` `S01` `S10` `S11` `S12` + bytes | the free stack: main entry / after the allocation, radio entry / before / after the radio HAL init |
| `OP+ <op>` / `OP- <op>` | a recorded operation (start, radio probe, siren, session log, exit) starts / ends |
| `TRACE ON` / `TRACE OFF`, `SAFE 0`, `PREV CRASH`, `END` | the debug row, safe mode cleared, the previous run died, a clean end |

**Verification & Debugging Loop**
```bash
set -o pipefail
python3 -I - <<'EOF'
import re
from pathlib import Path
src = {p.as_posix(): p.read_text() for p in Path('law_enforcement_sniffer').rglob('*.c')}
codes = [c for t in src.values() for c in re.findall(r'VP_(?:STAGE|STACK)\("(\w+)"', t)] + ['B' + c for t in src.values() for c in re.findall(r'VP_BOOT\("(\w+)"', t)]
table = Path('law_enforcement_sniffer/platform/vp_diag.h').read_text()
print('PASS' if len(codes) == len(set(codes)) else 'FAIL', '%d stage codes, each used once' % len(codes))
print('PASS' if all(c in table or c.startswith('B') or (re.fullmatch(r'RP\d', c) and 'RP0 .. RP9' in table) for c in codes) else 'FAIL', 'every code is in the table of platform/vp_diag.h')
print('PASS' if not re.search(r'vp_diag_stage\("(BOOT|RADIO|MOTION|BUZZER)', ''.join(src.values())) else 'FAIL', 'no long stage text is compiled')
EOF
```
