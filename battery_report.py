"""Read completed power-mode intervals on a mounted Kobo or from a local copy."""
import argparse
from collections import Counter
import json
from pathlib import Path

MODES = {"P": "Performance", "B": "Balanced", "E": "Eco active",
         "eco-idle": "Eco paused", "sleep": "Sleep"}
LOG = "battery-modes.jsonl"


def summarize(directory):
    durations, losses, skipped = Counter(), Counter(), Counter()
    for name in (LOG + ".1", LOG):
        path = directory / name
        if path.is_symlink() or not path.is_file() or path.stat().st_size > 32768:
            continue
        for line in path.read_bytes().splitlines():
            try:
                row = json.loads(line)
                mode, quality = row["mode"], row["quality"]
                ms, start, end = row["ms"], row["from"], row["to"]
                if quality != "ok":
                    skipped["excluded"] += 1
                    continue
                if (mode not in MODES or any(type(v) is not int for v in (ms, start, end))
                        or not 0 <= end <= start <= 100 or not 0 < ms <= 10**12):
                    raise ValueError
            except (KeyError, TypeError, ValueError):
                skipped["invalid"] += 1
                continue
            durations[mode] += ms
            losses[mode] += start - end
    return durations, losses, skipped


def report(directory):
    durations, losses, skipped = summarize(directory)
    print(f'{"Mode":<15} {"Hours":>8} {"Points lost":>13} {"Points/hour":>14}')
    for key, name in MODES.items():
        hours, points = durations[key] / 3600000, losses[key]
        rate = f"{points/hours:.2f}" if hours >= 0.5 and points >= 2 else "—"
        print(f"{name:<15} {hours:8.2f} {points:13d} {rate:>14}")
    print("Rates need at least 30 minutes and two percentage points per mode.")
    print(f"Excluded {skipped['excluded']} uncertain or powered intervals and {skipped['invalid']} invalid rows.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("settings", type=Path, help="Path to .adds/kobrowser/v2/settings")
    args = parser.parse_args()
    if not any((args.settings / name).is_file() for name in (LOG, LOG + ".1")):
        parser.error("No completed battery log found in this folder.")
    report(args.settings)
