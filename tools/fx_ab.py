#!/usr/bin/env python3
"""fx fork: A/B of the CPU-side settings that matter on an AMD FX (or any 6-thread CPU), with
tools/tlou_bench.py (same checkpoint, same wait, same sampling). Configurations run interleaved
(A B C A B C ...) so a warmer shader cache or a hotter CPU does not favour the first one.

usage: fx_ab.py [--rounds 3] [--seconds 30] [--only name,name] [--turn]
Prints one line per run and a table of mean FPS / worst frame per configuration at the end;
the full bench output of every run is kept in analysis/tlou/fx-ab/<config>-<round>.txt.
"""
import argparse
import re
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Name -> environment. "upstream" is what Linux ran before this fork (no GPU thread pinning; the
# draw pipe off below 8 hardware threads).
CONFIGS = {
    "upstream":  {"GOW3_GPU_THREAD_CORES": "off"},
    "pin":       {},
    "pin+pipe":  {"GOW3_DRAW_PIPE": "1"},
    "pipe+spin0": {"GOW3_DRAW_PIPE": "1", "GOW3_PIPE_SPIN_US": "0", "GOW3_RECORDER_SPIN_US": "0"},
    "pipe+prep2": {"GOW3_DRAW_PIPE": "1", "GOW3_PREP_WORKERS": "2"},
    "pipe+prio": {"GOW3_DRAW_PIPE": "1", "GOW3_GPU_THREAD_PRIORITY": "high", "GOW3_GUEST_PRIORITY": "1"},
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--seconds", type=int, default=30)
    parser.add_argument("--only", default="", help="comma-separated configuration names")
    parser.add_argument("--turn", action="store_true", help="turn the camera while measuring")
    args = parser.parse_args()
    names = [n for n in (args.only.split(",") if args.only else CONFIGS) if n]
    unknown = [n for n in names if n not in CONFIGS]
    if unknown:
        sys.exit(f"unknown configuration(s): {', '.join(unknown)}; known: {', '.join(CONFIGS)}")
    out = ROOT / "analysis/tlou/fx-ab"
    out.mkdir(parents=True, exist_ok=True)
    results = {n: [] for n in names}
    for round_ in range(1, args.rounds + 1):
        for name in names:
            env = [f"{k}={v}" for k, v in CONFIGS[name].items()]
            command = [sys.executable, str(ROOT / "tools/tlou_bench.py"), "--label", name,
                       "--seconds", str(args.seconds), "--threads", *(["--turn"] if args.turn else []), *env]
            text = subprocess.run(command, capture_output=True, text=True).stdout
            (out / f"{name}-{round_}.txt").write_text(text, encoding="utf-8")
            fps = re.search(r"FPS mean ([0-9.]+)", text)
            worst = re.search(r"worst frame ([0-9]+) ms", text)
            if fps:
                results[name].append((float(fps.group(1)), int(worst.group(1)) if worst else 0))
                print(f"round {round_} {name:<12} {fps.group(1)} FPS, worst {worst.group(1) if worst else '?'} ms",
                      flush=True)
            else:
                print(f"round {round_} {name:<12} no measurement (see {out / f'{name}-{round_}.txt'})", flush=True)
    print(f"\n{'config':<12} {'runs':>4} {'FPS mean':>9} {'min':>6} {'max':>6} {'worst ms':>9}")
    base = statistics.mean(f for f, _ in results[names[0]]) if results[names[0]] else None
    for name in names:
        runs = results[name]
        if not runs:
            print(f"{name:<12} {0:>4}")
            continue
        fps = [f for f, _ in runs]
        mean = statistics.mean(fps)
        delta = f"  ({100 * (mean / base - 1):+.0f}% vs {names[0]})" if base and name != names[0] else ""
        print(f"{name:<12} {len(runs):>4} {mean:>9.1f} {min(fps):>6.1f} {max(fps):>6.1f} "
              f"{max(w for _, w in runs):>9}{delta}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
