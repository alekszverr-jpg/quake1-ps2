"""Compare uncapped gameplay builds on identical DEMO2 messages in PCSX2."""
import argparse
import json
import math
import statistics
import time
from pathlib import Path
from pcsx2_underwater import BUILD, build, capture


def summarize(dest, require_water=True):
    header, *rows = (dest / "demo2.csv").read_text().splitlines()
    frames, seconds = map(float, header.split(","))
    trace = [list(map(float, row.split(","))) for row in rows]
    wet = [r[0] for r in trace if r[1] and r[3]]
    if frames != len(trace) or seconds <= 0 or (require_water and not wet) or any(not r[3] for r in trace):
        raise ValueError(f"Incomplete DEMO2 trace in {dest}")
    result = dict(frames=int(frames), seconds=seconds, fps=frames/seconds,
                  samples=len(trace), missed=0, underwater=len(wet),
                  underwater_ms=statistics.mean(wet) if wet else None, tint_frames=sum(int(r[2]) for r in trace),
                  present_p95_ms=sorted(r[0] for r in trace)[math.ceil(.95*frames)-1])
    if all(len(r) == 5 for r in trace):
        result["extra_water_walks"] = sum(max(0, int(r[4])-1) for r in trace if r[1])
    return result, trace


def compare(traces):
    ref, new = traces["a303w"], traces["a304w"]
    if [r[1] for r in ref] != [r[1] for r in new] or any(r[2] for r in ref):
        raise ValueError("Mismatched DEMO2 workload")
    groups = {}
    for mode, name in enumerate(("dry", "indexed_water", "native_water")):
        pairs = [(a[0], b[0]) for a, b in zip(ref, new) if b[1]+b[2] == mode]
        if not pairs:
            raise ValueError(f"No {name} samples")
        groups[name] = dict(frames=len(pairs), a303w_ms=statistics.mean(a for a,b in pairs),
                            a304w_ms=statistics.mean(b for a,b in pairs))
    return groups


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--pairs", type=int, default=2)
    args = parser.parse_args()
    if args.pairs < 1:
        parser.error("need at least one pair")
    root = BUILD / "pcsx2-demo2" / str(time.time_ns())
    root.mkdir(parents=True)
    print(root, flush=True)
    profiles = ["a303w", "a304w"]
    elfs = {p: build(p, throughput=True) for p in profiles}
    report = {}
    for pair in range(args.pairs):
        traces = {}
        for profile in profiles[::(-1 if pair % 2 else 1)]:
            dest = root / f"{profile}-{pair+1}"
            capture(args.pcsx2.resolve(), elfs[profile], dest, 240)
            result, traces[profile] = summarize(dest)
            print(dest.name, result, flush=True)
            report[dest.name] = result
        report[f"pair-{pair+1}"] = compare(traces)
        (root / "report.json").write_text(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
