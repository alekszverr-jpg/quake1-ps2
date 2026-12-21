"""Replay DEMO3 and compare A312C against a completed A311P suite."""
import argparse
import csv
import json
import statistics
import time
from pathlib import Path

from pcsx2_a311p import analyze
from pcsx2_underwater import BUILD, build, capture, compare


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="A311P suite directory")
    parser.add_argument("--analyze", type=Path)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    args = parser.parse_args()
    root = args.analyze or BUILD / "pcsx2-a312c" / str(time.time_ns())
    print(root, flush=True)
    reference = args.baseline / "demo3"
    candidate = root / "demo3"
    shots = root / "shots"
    if not args.analyze:
        for name in ("profile", "control"):
            elf = build("a312c", throughput=True, a307p=name == "profile", a311p=True)
            capture(args.pcsx2.resolve(), elf, candidate / name, 240, demo=3)
        for version in ("a312c", "a310h"):
            elf = build(version, throughput=True, a311p=True, checkpoints=True)
            capture(args.pcsx2.resolve(), elf, shots / version, 240, demo=3)

    data = analyze(candidate, 3)
    with (reference / "frames.csv").open(newline="") as src:
        old = list(csv.DictReader(src))
    with (candidate / "frames.csv").open(newline="") as src:
        new = list(csv.DictReader(src))
    if len(old) != 1090 or len(new) != len(old):
        raise ValueError("Expected complete stock DEMO3 runs")
    indices = [i for i, row in enumerate(old) if row["recovery"] == "3"]
    if len(indices) != 22:
        raise ValueError("Expected 22 A311P late recoveries")
    checks = ("frame", "direct", "walks", "faces", "vertices", "recovery", "underwater", "tint")
    changed = [i+1 for i, (a, b) in enumerate(zip(old, new))
               if i not in indices and any(a[k] != b[k] for k in checks)]
    neighbours = ("404", "526", "528")
    images = compare(shots / "a310h", shots / "a312c", shots,
                     [str(i+1) for i in indices] + list(neighbours))
    (shots / "comparison.json").write_text(json.dumps(images, indent=2))
    data["baseline"] = str(reference)
    data["previous_recoveries_ms"] = {
        label: statistics.mean(float(rows[i]["control_ms"]) for i in indices)
        for label, rows in (("a311p", old), ("a312c", new))}
    data["changed_outside_recoveries"] = changed
    data["failed_frames"] = [r["frame"] for r in new if r["direct"] != "1" or
                             r["walks"] != "1" or r["dropped"] != "0" or r["rejected"] != "0"]
    (root / "summary.json").write_text(json.dumps(data, indent=2))
    print(data["control"], data["previous_recoveries_ms"])
    if (changed or data["failed_frames"] or data["all_budget"]["late_recovery"]
            or any(images[n]["changed_pixels"] for n in neighbours)
            or any(v["hud_changed_pixels"] for v in images.values())):
        raise ValueError("Review DEMO3 workload or image differences")


if __name__ == "__main__":
    main()
