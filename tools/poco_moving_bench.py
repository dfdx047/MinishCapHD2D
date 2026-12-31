#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

"""
poco_moving_bench.py — Real-hardware continuous-movement frame pacing benchmark.
Walks Link continuously via D-Pad touch (or gamepad/keyevent direct input) for >= 30s,
sampling SurfaceFlinger --latency every ~1.2s + logcat, computing:
  - Avg FPS, Avg frametime (ms)
  - 1% low FPS / 99th percentile frametime (ms)
  - Worst frametime (ms)
  - Count of stutters > 25 ms and > 40 ms
  - Compose overlay queueBuffer FPS/max stalls from logcat
"""
import argparse
import json
import re
import subprocess
import sys
import threading
import time
from pathlib import Path


def adb(serial: str, *args: str, timeout: int = 30) -> str:
    cmd = ["adb", "-s", serial, *args]
    res = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=timeout)
    return res.stdout


def find_surface_layer(serial: str) -> str:
    out = adb(serial, "shell", "dumpsys SurfaceFlinger --list")
    for line in out.splitlines():
        s = line.strip()
        if "SurfaceView[dev.picori.tmc/dev.picori.tmc.GameActivity]" in s and "BLAST" in s:
            m = re.search(r"(SurfaceView\[dev\.picori\.tmc/dev\.picori\.tmc\.GameActivity\]\(BLAST\)#\d+)", s)
            return m.group(1) if m else s
    for line in out.splitlines():
        s = line.strip()
        if "SurfaceView[dev.picori.tmc/dev.picori.tmc.GameActivity]" in s:
            return s
    return ""


def walk_dpad_loop(serial: str, duration_s: float, stop_ev: threading.Event, mode: str) -> None:
    """Continuously walk Link in multiple directions + diagonals + rolls."""
    # Exact D-Pad coordinates on 2712x1220 POCO X6 Pro landscape (with displayCutoutPadding):
    # Center ~(405, 920), Left=(270,920), Right=(540,920), Up=(405,785), Down=(405,1055)
    moves_touch = [
        # Continuous thumb drags across all 8 directions & diagonals (real 240Hz ACTION_MOVE!)
        ("swipe", 405, 920, 270, 920, 1500),   # left
        ("swipe", 270, 920, 310, 1025, 1400),  # left -> down-left
        ("swipe", 405, 1055, 510, 1015, 1500), # down -> down-right
        ("swipe", 540, 920, 505, 815, 1500),   # right -> up-right
        ("swipe", 405, 785, 310, 815, 1500),   # up -> up-left
        ("tap", 2305, 800, 0, 0, 0),           # roll (R)
        ("swipe", 270, 920, 540, 920, 1600),   # full sweep left -> right
        ("swipe", 540, 920, 405, 1055, 1500),  # sweep right -> down
        ("swipe", 405, 1055, 405, 785, 1500),  # sweep down -> up
    ]
    # Direct input (no Compose touch overlay events at all) via keyevent DPAD
    keycodes = [21, 20, 22, 19, 21, 19, 22, 20]  # LEFT, DOWN, RIGHT, UP
    t_end = time.monotonic() + duration_s
    idx = 0
    while time.monotonic() < t_end and not stop_ev.is_set():
        if mode == "touch":
            kind, x1, y1, x2, y2, ms = moves_touch[idx % len(moves_touch)]
            if kind == "swipe":
                subprocess.run(
                    ["adb", "-s", serial, "shell", f"input swipe {x1} {y1} {x2} {y2} {ms}"],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
            else:
                subprocess.run(
                    ["adb", "-s", serial, "shell", f"input tap {x1} {y1}"],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
        elif mode == "direct":
            kc = keycodes[idx % len(keycodes)]
            subprocess.run(
                ["adb", "-s", serial, "shell", f"input keyevent --longpress {kc}"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
            )
            time.sleep(0.15)
        else:
            time.sleep(0.5)
        idx += 1


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--serial", required=True)
    ap.add_argument("--duration", type=float, default=32.0)
    ap.add_argument("--mode", choices=["touch", "direct", "idle"], default="touch")
    ap.add_argument("--out-json", required=True)
    ap.add_argument("--out-logcat", required=True)
    args = ap.parse_args()

    layer = find_surface_layer(args.serial)
    if not layer:
        print("ERROR: SurfaceView layer not found!", file=sys.stderr)
        return 1
    print(f"[bench] Layer: {layer} | mode={args.mode} | duration={args.duration}s")

    adb(args.serial, "logcat", "-c")
    adb(args.serial, "shell", f"dumpsys SurfaceFlinger --latency-clear '{layer}'")

    seen_ts = set()
    all_ts = []
    stop_ev = threading.Event()
    walker = threading.Thread(
        target=walk_dpad_loop, args=(args.serial, args.duration, stop_ev, args.mode), daemon=True
    )
    walker.start()

    t0 = time.monotonic()
    while time.monotonic() - t0 < args.duration:
        out = adb(args.serial, "shell", f"dumpsys SurfaceFlinger --latency '{layer}'")
        lines = out.strip().splitlines()
        for ln in lines[1:]:
            parts = ln.split()
            if len(parts) == 3:
                try:
                    t_present = int(parts[1])
                except ValueError:
                    continue
                if t_present > 0 and t_present < (1 << 62) and t_present not in seen_ts:
                    seen_ts.add(t_present)
                    all_ts.append(t_present)
        time.sleep(1.1)

    stop_ev.set()
    walker.join(timeout=5.0)

    logcat_txt = adb(args.serial, "logcat", "-d", "-b", "main,crash")
    Path(args.out_logcat).write_text(logcat_txt, encoding="utf-8", errors="replace")

    all_ts.sort()
    deltas_ms = []
    for i in range(1, len(all_ts)):
        dt = (all_ts[i] - all_ts[i - 1]) / 1e6
        if 1.0 <= dt <= 2000.0:
            deltas_ms.append(dt)

    # Parse BufferQueueProducer lines for GameActivity (Compose overlay) vs SurfaceView
    compose_bq = []
    surface_bq = []
    sv_fps_list, sv_max_list, sv_min_list = [], [], []
    co_fps_list, co_max_list = [], []
    perf_fps_list = []
    for ln in logcat_txt.splitlines():
        if "BufferQueueProducer" in ln and "dev.picori.tmc" in ln and "queueBuffer:" in ln:
            m = re.search(r"fps=([0-9.]+).*max=([0-9.]+).*min=([0-9.]+)", ln)
            if "SurfaceView" in ln:
                surface_bq.append(ln.strip())
                if m:
                    sv_fps_list.append(float(m.group(1)))
                    sv_max_list.append(float(m.group(2)))
                    sv_min_list.append(float(m.group(3)))
            else:
                compose_bq.append(ln.strip())
                if m:
                    co_fps_list.append(float(m.group(1)))
                    co_max_list.append(float(m.group(2)))
        elif "[perf]" in ln and "FPS" in ln:
            mp = re.search(r"\[perf\]\s+([0-9.]+)\s+FPS", ln)
            if mp:
                perf_fps_list.append(float(mp.group(1)))

    crashes = [ln for ln in logcat_txt.splitlines() if "FATAL EXCEPTION" in ln or "Fatal signal" in ln]

    if deltas_ms:
        deltas_sorted = sorted(deltas_ms)
        n = len(deltas_sorted)
        avg_ms = sum(deltas_ms) / n
        avg_fps = 1000.0 / avg_ms
        p99_idx = min(n - 1, int(n * 0.99))
        p99_ms = deltas_sorted[p99_idx]
        one_pct_low_fps = 1000.0 / p99_ms
        worst_ms = deltas_sorted[-1]
        stutters_25 = sum(1 for d in deltas_ms if d > 25.0)
        stutters_40 = sum(1 for d in deltas_ms if d > 40.0)
    else:
        n = 0
        avg_fps = (sum(sv_fps_list) / len(sv_fps_list)) if sv_fps_list else 0.0
        avg_ms = (1000.0 / avg_fps) if avg_fps > 0 else 0.0
        p99_ms = sorted(sv_max_list)[min(len(sv_max_list) - 1, int(len(sv_max_list) * 0.95))] if sv_max_list else 0.0
        one_pct_low_fps = (1000.0 / p99_ms) if p99_ms > 0 else 0.0
        worst_ms = max(sv_max_list) if sv_max_list else 0.0
        stutters_25 = sum(1 for x in sv_max_list if x > 25.0)
        stutters_40 = sum(1 for x in sv_max_list if x > 40.0)

    result = {
        "serial": args.serial,
        "mode": args.mode,
        "duration_s": args.duration,
        "layer": layer,
        "sf_frame_count": n,
        "avg_fps": round(avg_fps, 2),
        "avg_ms": round(avg_ms, 2),
        "one_pct_low_fps": round(one_pct_low_fps, 2),
        "p99_ms": round(p99_ms, 2),
        "worst_ms": round(worst_ms, 2),
        "stutters_gt_25ms": stutters_25,
        "stutters_gt_40ms": stutters_40,
        "bq_surface_samples": len(sv_fps_list),
        "bq_surface_avg_fps": round(sum(sv_fps_list) / len(sv_fps_list), 2) if sv_fps_list else 0.0,
        "bq_surface_min_fps": round(min(sv_fps_list), 2) if sv_fps_list else 0.0,
        "bq_surface_worst_max_ms": round(max(sv_max_list), 2) if sv_max_list else 0.0,
        "bq_surface_secs_gt25ms": sum(1 for x in sv_max_list if x > 25.0),
        "bq_compose_samples": len(co_fps_list),
        "bq_compose_avg_fps": round(sum(co_fps_list) / len(co_fps_list), 2) if co_fps_list else 0.0,
        "bq_compose_worst_max_ms": round(max(co_max_list), 2) if co_max_list else 0.0,
        "engine_perf_avg_fps": round(sum(perf_fps_list) / len(perf_fps_list), 2) if perf_fps_list else 0.0,
        "engine_perf_min_fps": round(min(perf_fps_list), 2) if perf_fps_list else 0.0,
        "compose_queueBuffer_samples": compose_bq[-5:],
        "surface_queueBuffer_samples": surface_bq[-5:],
        "crash_count": len(crashes),
    }
    Path(args.out_json).write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
