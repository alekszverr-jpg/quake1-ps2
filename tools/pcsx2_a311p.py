"""A311P – pair A310H control and instrumented runs for all three demos."""
import argparse
import csv
import json
import statistics
import time
from pathlib import Path

from pcsx2_a305p import report
from pcsx2_underwater import BUILD, build, capture


def analyze(folder, demo):
    for name in ("control", "profile"):
        log = (folder / name / "emulog.txt").read_text(errors="replace")
        if f"Playing demo from demo{demo}.dem" not in log:
            raise ValueError(f"Unexpected playback in {folder / name}")
    data = report(folder, demo)
    with (folder / "frames.csv").open(newline="") as src:
        rows = list(csv.DictReader(src))
    slow = sorted(rows, key=lambda row: -float(row["control_ms"]))
    for label, group in (("all", rows), ("top100", slow[:100])):
        data[label + "_budget"] = {
            "within_60hz_to_present": sum(float(r["control_ms"]) <= 1000/60 for r in group),
            "within_30hz_to_present": sum(float(r["control_ms"]) <= 1000/30 for r in group),
            "direct": sum(int(r["direct"]) for r in group),
            "late_recovery": sum(int(r["recovery"]) == 3 for r in group),
            "count": len(group),
        }
    recovery = [r for r in slow if r["recovery"] == "3"]
    if recovery:
        data["recovery_frames"] = [int(r["frame"]) for r in recovery]
        data["recovery_mean_ms"] = statistics.mean(float(r["control_ms"]) for r in recovery)
        data["recovery_clip_first"] = sum(r["first"] == "6" for r in recovery)
        with (folder / "recovery.csv").open("w", newline="") as out:
            writer = csv.DictWriter(out, fieldnames=rows[0].keys())
            writer.writeheader()
            writer.writerows(recovery)
    data["worst"] = [{"frame": int(r["frame"]), "ms": float(r["control_ms"])}
                     for r in slow[:5]]
    data["mean_frame_ms"] = 1000 / data["control"]["fps"]
    data["means_ms"] = {key: statistics.mean(float(row[key]) for row in rows)
                        for key in ("control_ms", "tail", "world", "bsp", "entities",
                                    "admit", "geom", "clip", "texture", "finish")}
    data["note"] += " Budget counts exclude tail. FPS includes the complete timedemo."
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--analyze", type=Path)
    args = parser.parse_args()
    root = args.analyze or BUILD / "pcsx2-a311p" / str(time.time_ns())
    print(root, flush=True)
    if not args.analyze:
        elfs = {name: build("a310h", throughput=True, a307p=name == "profile", a311p=True)
                for name in ("control", "profile")}
        for demo in (1, 2, 3):
            for name, elf in elfs.items():
                dest = root / f"demo{demo}" / name
                print(dest, flush=True)
                capture(args.pcsx2.resolve(), elf, dest, 240, demo=demo)
    results = {}
    for demo in (1, 2, 3):
        data = analyze(root / f"demo{demo}", demo)
        results[f"demo{demo}"] = data
        print(demo, data["control"], data["top100"]["stages"])
    controls = [data["control"] for data in results.values()]
    results["total"] = dict(frames=sum(c["frames"] for c in controls),
                            seconds=sum(c["seconds"] for c in controls))
    results["total"]["fps"] = results["total"]["frames"] / results["total"]["seconds"]
    print(results["total"])
    (root / "summary.json").write_text(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
