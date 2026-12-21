"""Replay DEMO3 and compare A314P against a completed A313B suite."""
import argparse
import csv
import json
import time
from pathlib import Path

from pcsx2_a311p import analyze
from pcsx2_underwater import BUILD, build, capture, compare


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="A313B suite directory")
    parser.add_argument("--analyze", type=Path)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    args = parser.parse_args()
    root = args.analyze or BUILD / "pcsx2-a314p" / str(time.time_ns())
    print(root, flush=True)
    reference = args.baseline / "demo3"
    candidate = root / "demo3"
    shots = root / "shots"
    if not args.analyze:
        for name in ("profile", "control"):
            elf = build("a314p", throughput=True, a307p=name == "profile", a311p=True)
            capture(args.pcsx2.resolve(), elf, candidate / name, 240, demo=3)
        for version in ("a314p", "a313b"):
            elf = build(version, throughput=True, a311p=True, checkpoints=True)
            capture(args.pcsx2.resolve(), elf, shots / version, 240, demo=3)

    data = analyze(candidate, 3)
    with (reference / "frames.csv").open(newline="") as src:
        old = list(csv.DictReader(src))
    with (candidate / "frames.csv").open(newline="") as src:
        new = list(csv.DictReader(src))
    if len(old) != 1090 or len(new) != len(old):
        raise ValueError("Expected complete stock DEMO3 runs")
    checks = ("frame", "direct", "walks", "faces", "vertices", "recovery", "underwater",
              "tint", "dropped", "rejected", "water_calls", "sw_calls", "alias_fail")
    changed = [a["frame"] for a, b in zip(old, new) if any(a[k] != b[k] for k in checks)]
    names = sorted(f.stem[7:] for f in (shots / "a313b").glob("visual-*.ppm"))
    if len(names) != 34 or "760" not in names:
        raise ValueError("Recapture A313B with the expanded checkpoint list")
    images = compare(shots / "a313b", shots / "a314p", shots, names)
    (shots / "comparison.json").write_text(json.dumps(images, indent=2))
    data["baseline"] = str(reference)
    data["changed_workload"] = changed
    data["changed_images"] = [n for n in names if images[n]["changed_pixels"]]
    data["frame760"] = {}
    for label, rows in (("a313b", old), ("a314p", new)):
        frame = next(row for row in rows if row["frame"] == "760")
        data["frame760"][label] = {k: float(frame[k]) for k in
            ("control_ms", "profile_ms", "brush", "texture", "world", "particles")}
    data["a313b_fps"] = json.loads((args.baseline / "summary.json").read_text())["control"]["fps"]
    data["a314p_fps"] = data["control"]["fps"]
    data["failed_frames"] = [r["frame"] for r in new if r["direct"] != "1" or
                             r["walks"] != "1" or r["dropped"] != "0" or r["rejected"] != "0"]
    (root / "summary.json").write_text(json.dumps(data, indent=2))
    print(data["control"], data["frame760"], data["changed_images"])
    if changed or data["failed_frames"] or data["all_budget"]["late_recovery"] or data["changed_images"]:
        raise ValueError("Review DEMO3 workload or image differences")


if __name__ == "__main__":
    main()
