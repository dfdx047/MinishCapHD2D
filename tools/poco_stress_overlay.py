#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

"""
poco_stress_overlay.py — Real-hardware stress test on POCO X6 Pro (Mali-G615):
Switches ALL Render Modes (Diorama Mirage, 2.5D Extruded, HD-2D Flat, GBA Original)
and ALL Quality Presets (Light, Balanced, Maximum) 10+ times live via Side Overlay,
walking Link after every switch and verifying continuous frame advancement (0 freezes!).
"""
import json
import re
import subprocess
import time
from pathlib import Path

SERIAL = "192.168.1.213:5555"
OUT_DIR = Path("dumps/validacao/hotfix_mali_overlay")


def sh(cmd: str) -> str:
    return subprocess.run(
        ["adb", "-s", SERIAL, "shell", cmd],
        capture_output=True, text=True, errors="replace", timeout=30
    ).stdout


def screencap(name: str) -> None:
    data = subprocess.run(
        ["adb", "-s", SERIAL, "exec-out", "screencap", "-p"],
        capture_output=True, timeout=20
    ).stdout
    (OUT_DIR / name).write_bytes(data)


def recent_fps() -> float:
    txt = subprocess.run(
        ["adb", "-s", SERIAL, "logcat", "-d", "-b", "main"],
        capture_output=True, text=True, errors="replace", timeout=20
    ).stdout
    vals = []
    for ln in txt.splitlines():
        if "BufferQueueProducer" in ln and "SurfaceView" in ln and "dev.picori.tmc" in ln:
            m = re.search(r"fps=([0-9.]+)", ln)
            if m:
                vals.append(float(m.group(1)))
    return vals[-1] if vals else 0.0


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    # 10 live switches covering all 4 modes + all 3 presets
    # Overlay handle: (2645, 610), Close: (2620, 100)
    # Top view: Mirage=(2010,920), 2.5D=(2390,920), Flat=(2010,1085), Original=(2330,1085)
    # Scrolled down 500px: Light=(1950,610), Balanced=(2320,610), Max=(1990,780)
    steps = [
        ("01_mode_25d_extruded", False, 2390, 920),
        ("02_mode_flat_hd2d",    False, 2010, 1085),
        ("03_mode_original_gba", False, 2330, 1085),
        ("04_mode_mirage_back",  False, 2010, 920),
        ("05_preset_light",      True,  1950, 610),
        ("06_preset_maximum",    True,  1990, 780),
        ("07_preset_balanced",   True,  2320, 610),
        ("08_mode_original_2",   False, 2330, 1085),
        ("09_mode_25d_2",        False, 2390, 920),
        ("10_mode_mirage_final", False, 2010, 920),
    ]

    results = []
    for idx, (label, need_scroll, tx, ty) in enumerate(steps):
        subprocess.run(["adb", "-s", SERIAL, "logcat", "-c"], stdout=subprocess.DEVNULL)
        # Open overlay
        sh("input tap 2645 610")
        time.sleep(0.55)
        if need_scroll:
            sh("input swipe 2200 1000 2200 500 280")
            time.sleep(0.45)
        # Tap target mode/preset
        sh(f"input tap {tx} {ty}")
        time.sleep(0.65)
        # Close overlay
        sh("input tap 2620 100")
        time.sleep(0.45)
        # Walk Link continuously to prove video is NOT frozen!
        if idx % 2 == 0:
            sh("input swipe 540 920 540 920 750; input swipe 405 1055 405 1055 650")
        else:
            sh("input swipe 270 920 270 920 750; input swipe 405 785 405 785 650")
        time.sleep(0.8)
        fps = recent_fps()
        shot = f"stress_{label}.png"
        if idx in (0, 1, 2, 3, 4, 5, 6, 9):
            screencap(shot)
        ok = fps > 10.0
        entry = {"step": idx + 1, "label": label, "fps_after_walk": round(fps, 2), "live_not_frozen": ok}
        results.append(entry)
        print(json.dumps(entry))

    passed = sum(1 for r in results if r["live_not_frozen"])
    summary = {"total_switches": len(results), "passed": passed, "freezes": len(results) - passed, "steps": results}
    (OUT_DIR / "stress_10x_results.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"STRESS SUMMARY: {passed}/{len(results)} passed, {len(results)-passed} freezes")
    return 0 if passed == len(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
