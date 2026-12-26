"""Compare successive world renderer builds in stock DEMO3 using the same PCSX2 setup."""
import argparse
import csv
import json
import shutil
import time
from pathlib import Path

from pcsx2_a311p import analyze
from pcsx2_underwater import BUILD, build, capture, pixels


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--analyze", type=Path)
    pair = parser.add_mutually_exclusive_group()
    pair.add_argument("--a321r", action="store_true", help="compare A320G and A321R")
    pair.add_argument("--a320g", action="store_true", help="compare A319B and A320G")
    pair.add_argument("--a319b", action="store_true", help="compare A318B and A319B")
    pair.add_argument("--a318b", action="store_true", help="compare A317W and A318B")
    pair.add_argument("--a317w", action="store_true", help="compare A316L and A317W")
    parser.add_argument("--reference-run", type=Path, help="reuse an earlier baseline capture")
    parser.add_argument("--shots", action="store_true", help="compare 34 full DEMO3 frames")
    args = parser.parse_args()
    versions = ("a316l", "a317w") if args.a317w else ("a315b", "a316l")
    if args.a318b:
        versions = ("a317w", "a318b")
    if args.a319b:
        versions = ("a318b", "a319b")
    if args.a320g:
        versions = ("a319b", "a320g")
    if args.a321r:
        versions = ("a320g", "a321r")
    root = args.analyze or BUILD / ("pcsx2-" + versions[1]) / str(time.time_ns())
    print(root, flush=True)
    if not args.analyze:
        for mode in ("control", "profile"):
            for version in versions:
                out = root / version / "demo3" / mode
                if args.reference_run and version == versions[0]:
                    src = args.reference_run / version / "demo3" / mode
                    out.mkdir(parents=True)
                    for name in ("demo2.csv", "emulog.txt", "a307p.bin"):
                        if name != "a307p.bin" or mode == "profile":
                            shutil.copyfile(src / name, out / name)
                    continue
                elf = build(version, throughput=True, a307p=mode == "profile", a311p=True)
                capture(args.pcsx2.resolve(), elf, out, 240, demo=3)
                print(version, mode, (out / "demo2.csv").read_text().splitlines()[0], flush=True)
    results = {}
    workloads = []
    for version in versions:
        directory = root / version / "demo3"
        data = analyze(directory, 3)
        with (directory / "frames.csv").open(newline="") as src:
            rows = list(csv.DictReader(src))
        if len(rows) != 1090 or data["control"]["missed"]:
            raise ValueError(f"Incomplete DEMO3 in {directory}")
        data["frame760"] = next(r for r in rows if r["frame"] == "760")
        keys = ("frame", "direct", "walks", "faces", "vertices", "recovery",
                "dropped", "rejected", "underwater", "tint", "water_calls", "sw_calls")
        workloads.append([tuple(r[k] for k in keys) for r in rows])
        results[version] = data
        print(version, data["control"], data["all_budget"], data["worst"])
    changed = [a[0] for a, b in zip(*workloads) if a != b]
    results["changed_workload"] = changed
    (root / "summary.json").write_text(json.dumps(results, indent=2))
    if changed:
        raise ValueError("DEMO3 workload changed")
    if args.shots:
        shots = root / "shots"
        if not args.analyze:
            for version in versions:
                elf = build(version, throughput=True, a311p=True, checkpoints=True)
                capture(args.pcsx2.resolve(), elf, shots / version, 240, demo=3)
        names = sorted(f.stem[7:] for f in (shots / versions[0]).glob("visual-*.ppm"))
        if len(names) != 34 or "760" not in names:
            raise ValueError("Incomplete DEMO3 checkpoints")
        differences = [n for n in names if pixels(shots / versions[0], n) != pixels(shots / versions[1], n)]
        (shots / "comparison.json").write_text(json.dumps(dict(frames=names, changed=differences)))
        print("DEMO3 checkpoints", len(names), "changed", differences)
        if differences:
            raise ValueError("Review DEMO3 image changes")


if __name__ == "__main__":
    main()
