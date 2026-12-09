#!/usr/bin/env python3
"""Stack budget of the app's own code, measured on the ARM build.

The host simulation has an 8 MB stack and cannot see an overflow. The Flipper's threads are small: the GUI service thread that runs
every draw callback has 2 KB (applications/services/gui/application.fam), the radio worker 4096 B, the GPS worker 1024 B, the
firmware's timer service (the sound, 2.0) 1024 B (configTIMER_TASK_STACK_DEPTH 256 words) (application.fam / vp_app.c). 0.9.0 first drew the About screen from a 1.8 KB frame on the 2 KB GUI thread; this check is the
regression guard.

Method: every .c file is compiled with the flags fbt uses (`./fbt fap_law_enforcement_sniffer VERBOSE=1`, release, -Os) plus
-fstack-usage -fcallgraph-info=su, the .ci call graphs are joined, and the deepest chain of APP functions (direct calls only;
calls through function pointers and into the firmware are not in it) is computed for every thread entry point.

Limits (of the thread stack, leaving the rest to the firmware functions the app calls and to the calls through pointers):
  GUI thread draw callbacks      <= 768 B  (of 2048)
  dispatcher-thread callbacks    <= 768 B  (main thread 4096): every input callback, the tick and the model refreshes
  radio worker                   <= 2048 B (of 4096)
  sound timer callback           <=  512 B (of 1024, the firmware's timer service, shared with the firmware's own timers)
  main thread: law_enforcement_sniffer_app     <= 2048 B (of 4096), vp_app_alloc / vp_app_free <= 1024 B, every view allocation <= 512 B
  any single frame               <= 400 B
Every line also prints the margin that is left on the thread's stack for the firmware functions behind the chain (audit
finding VP-AUD-002: the start-up chain of the main thread was not a root). The numbers are the app's own frames only: the real watermark of a thread on the device is logged by the
app itself ("S00 ... S12 <free bytes>", platform/vp_diag.h), in the serial log and the run trace.

Usage: MOMENTUM_DIR=<checkout> PATH=<arm-none-eabi-gcc>:$PATH python3 tests/check_stack_frames.py
(the checkout must have been built once with the app: it provides the generated icon headers.)
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

APP = Path(__file__).resolve().parents[1] / "law_enforcement_sniffer"
INCLUDES = """-Ifuri -Iapplications/services -Iapplications/main -Itargets/furi_hal_include -Itargets/f7/ble_glue -Itargets/f7/fatfs -Itargets/f7/furi_hal
-Itargets/f7/inc -I. -Ilib -Ibuild/f7-firmware-C/assets/compiled -Ibuild/icons -Ilib/mlib -Ilib/cmsis_core -Ilib/stm32wb_cmsis/Include
-Ilib/stm32wb_hal/Inc -Ilib/stm32wb_copro/wpan -Ilib/drivers -Ilib/FreeRTOS-Kernel/include -Ilib/FreeRTOS-Kernel/portable/GCC/ARM_CM4F
-Ilib/FreeRTOS-glue -Ilib/microtar/src -Ilib/mbedtls/include -Ilib/toolbox -Ilib/libusb_stm32/inc -Ilib/flipper_format -Ilib/one_wire
-Ilib/ibutton -Ilib/infrared/encoder_decoder -Ilib/infrared/worker -Ilib/infrared/signal -Ilib/subghz -Ilib/nfc -Ilib/digital_signal
-Ilib/pulse_reader -Ilib/signal_reader -Ilib/u8g2 -Ilib/lfrfid -Ilib/flipper_application -Ilib/music_worker -Ilib/uzlib/src -Ilib/mjs
-Ilib/nanopb -Ilib/heatshrink -Ilib/ble_profile -Ilib/bit_lib -Ilib/datetime""".split()
FLAGS = """-std=gnu2x -mcpu=cortex-m4 -mfloat-abi=hard -mfpu=fpv4-sp-d16 -mthumb -Wall -Wextra -fdata-sections -ffunction-sections
-fsingle-precision-constant -fno-math-errno -Os -mword-relocations -mlong-calls -fno-common -nostdlib -D_GNU_SOURCE -DFW_CFG_default
-DSTM32WB -DSTM32WB55xx -DUSE_FULL_ASSERT -DUSE_FULL_LL_DRIVER -DPB_ENABLE_MALLOC -DFW_ORIGIN_Momentum -DFURI_NDEBUG -DNDEBUG
-DFAP_VERSION="2.3.0" -DM_MEMORY_FULL(x)=abort()""".split()
FRAME_LIMIT = 400
ROOT_LIMITS = (  # (name suffix, limit, thread stack, what)
    ("draw_callback", 768, 2048, "GUI thread"),
    ("input_callback", 768, 4096, "dispatcher thread: a key"),  # 1.2: the settings and the frequency editor are views of the app's own
    ("tick_callback", 768, 4096, "dispatcher thread: the 10 Hz tick"),
    ("vp_settings_tick", 768, 4096, "dispatcher thread: the settings model"),
    ("vp_radar_tick", 768, 4096, "dispatcher thread: the radar model"),
    ("vp_radio_worker", 2048, 4096, "radio worker"),
    ("sound_timer_callback", 512, 1024, "timer service: the sound (2.0, platform/vp_sound.c)"),
    ("gps_worker", 512, 1024, "GPS worker (2.0: GPS_THREAD_STACK)"),
    ("vp_gps_start", 512, 4096, "main thread: the GPS starts"),
    ("vp_gps_stop", 512, 4096, "main thread: the GPS stops"),
    ("law_enforcement_sniffer_app", 2048, 4096, "main thread: the whole app entry"),
    ("vp_app_alloc", 1024, 4096, "main thread: allocation"),
    ("vp_app_free", 1024, 4096, "main thread: teardown"),
    ("vp_app_run", 512, 4096, "main thread: start of the workers"),
    ("vp_radar_alloc", 512, 4096, "main thread: radar view allocation"),
    ("vp_settings_alloc", 512, 4096, "main thread: settings view allocation"),
)


def main() -> int:
    momentum = os.environ.get("MOMENTUM_DIR")
    if not momentum or not (Path(momentum) / "furi").is_dir():
        print("ERROR: set MOMENTUM_DIR to the reviewed Momentum checkout", file=sys.stderr)
        return 2
    mom = Path(momentum)
    sizes: dict[str, int] = {}
    edges: dict[str, set[str]] = {}
    with tempfile.TemporaryDirectory() as tmp:
        for source in sorted(APP.rglob("*.c")):
            out = Path(tmp) / (str(source.relative_to(APP)).replace("/", "_") + ".o")
            command = ["arm-none-eabi-gcc", *FLAGS, *INCLUDES, f"-I{mom / 'build/f7-firmware-C/.extapps/law_enforcement_sniffer'}", f"-I{APP}",
                       "-fstack-usage", "-fcallgraph-info=su", "-c", str(source), "-o", str(out)]
            result = subprocess.run(command, cwd=mom, capture_output=True, text=True)
            if result.returncode != 0:
                print(result.stderr[-2000:])
                return 1
            text = out.with_suffix(".ci").read_text()
            for match in re.finditer(r'node: \{ title: "([^"]+)" label: "([^"]*)"', text):
                found = re.search(r"(\d+) bytes \(static\)", match.group(2))
                if found:
                    sizes[match.group(1)] = max(sizes.get(match.group(1), 0), int(found.group(1)))
            for match in re.finditer(r'edge: \{ sourcename: "([^"]+)" targetname: "([^"]+)"', text):
                edges.setdefault(match.group(1), set()).add(match.group(2))

    def depth(function: str, seen: tuple[str, ...] = ()) -> tuple[int, list[str]]:
        if function in seen:
            return 0, [function]
        best, chain = 0, []
        for callee in sorted(edges.get(function, ())):
            if callee in sizes:
                value, path = depth(callee, seen + (function,))
                if value > best:
                    best, chain = value, path
        return sizes.get(function, 0) + best, [function] + chain

    def short(name: str) -> str:
        return name.split("/")[-1]

    failures = 0
    for function, size in sorted(sizes.items(), key=lambda item: -item[1])[:6]:
        print(f"frame {size:5d} B  {short(function)}")
    for function, size in sizes.items():
        if size > FRAME_LIMIT:
            print(f"FAIL: frame of {short(function)} is {size} B (limit {FRAME_LIMIT})")
            failures += 1
    for suffix, limit, stack, what in ROOT_LIMITS:
        roots = [name for name in sizes if name.endswith(suffix)]
        if not roots:
            print(f"FAIL: no function ending in {suffix} found")
            failures += 1
        for root in roots:
            value, chain = depth(root)
            verdict = "ok  " if value <= limit else "FAIL"
            print(f"{verdict} {short(root):26s} chain {value:4d} B  (limit {limit}, {what}; margin {stack - value} B of {stack})  {' > '.join(short(c) for c in chain[:5])}")
            failures += value > limit
    print(f"{len(sizes)} functions measured, {failures} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
