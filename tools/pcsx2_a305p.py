"""Time DEMO2 twice and attribute the slowest uninstrumented frames."""
import argparse
import csv
import json
import statistics
import struct
import time
from pathlib import Path
from pcsx2_demo2 import summarize
from pcsx2_underwater import BUILD, build, capture, compare

STAGES = ("game setup bsp brush scan entities viewmodel particles warp admit resolve "
          "hud base world water models overlay finish").split()
DETAIL = "clip project texture geom upload dma_wait cache depth alias lazy".split()
FLAGS = "direct recovery reason first surface water_fail faces dropped rejected alias_fail".split()
FIELDS = STAGES + ["tail"] + DETAIL + FLAGS


BSP_TIMES = "tree ordinary warp_list replay gradients preproject bsp_project batch water_face sky_face".split()
BSP_COUNTS = "nodes leaves tested calls culled vertices water_calls sw_calls".split()
BSP_FIELDS = BSP_TIMES + BSP_COUNTS + ["sw_face"]
BSP_PARTS = ("traversal clip gradients preproject bsp_project batch ordinary_rest "
             "water_face sky_face sw_face replay bsp_rest").split()


def report(root, demo=2):
    base, control = summarize(root / "control", require_water=demo == 2)
    prof, frames = summarize(root / "profile", require_water=demo == 2)
    trace = root / "profile/a307p.bin"
    bsp = trace.exists()
    fields = FIELDS + BSP_FIELDS if bsp else FIELDS
    if not bsp:
        trace = root / "profile/a305p.bin"
    ticks = list(struct.iter_unpack("<" + "I"*len(fields), trace.read_bytes()))
    if len(ticks) != len(frames) or len(frames) < 101 or (
            [r[1:] for r in control] != [r[1:] for r in frames]):
        raise ValueError("Incomplete trace or changed playback workload")
    rows = []
    for i, (a, b, raw) in enumerate(zip(control, frames, ticks), 1):
        data = dict(zip(fields, raw))
        # Convert CP0 deltas with the measured guest time to presentation.
        scale = b[0] / sum(data[k] for k in STAGES)
        row = dict(frame=i, control_ms=a[0], profile_ms=b[0], underwater=int(b[1]),
                   tint=int(b[2]), walks=int(b[4]), **{k: data[k] for k in FLAGS})
        for key in STAGES + ["tail"] + DETAIL:
            row[key] = round(data[key]*scale, 5)
        if bsp:
            # The root timer contains face callbacks. Deferred underwater capture
            # runs outside recursion and includes its own clip/project/batch work.
            data["traversal"] = data["tree"] - sum(data[k] for k in
                ("ordinary", "water_face", "sky_face", "sw_face"))
            data["ordinary_rest"] = data["ordinary"] + data["warp_list"] - sum(
                data[k] for k in ("clip", "gradients", "preproject", "bsp_project", "batch"))
            data["bsp_rest"] = data["bsp"] - data["tree"] - data["warp_list"] - data["replay"]
            if min(data[k] for k in BSP_PARTS) < 0 or sum(data[k] for k in BSP_PARTS) != data["bsp"]:
                raise ValueError(f"Inconsistent BSP timings at frame {i}")
            row.update({k: data[k] for k in BSP_COUNTS})
            row.update({k: round(data[k]*scale, 5) for k in BSP_PARTS})
        rows.append(row)
    ranked = sorted(rows, key=lambda r: -r["control_ms"])
    for file, subset in [("frames", rows), ("top100", ranked[:100])]:
        with (root / (file+".csv")).open("w", newline="") as out:
            writer = csv.DictWriter(out, fieldnames=rows[0].keys())
            writer.writeheader()
            writer.writerows(subset)
    result = dict(control=base, profile=prof,
                  overhead_pct=round(100*(prof["seconds"]/base["seconds"]-1), 3),
                  note="Times in ms. Ranked by control to present. Tail is separate. "
                       "Details overlap stages and each other.")
    for name, group in [("top100", ranked[:100]), ("rest", ranked[100:]),
                        ("top100_direct", [r for r in ranked[:100] if r["direct"]]),
                        ("top100_recovery", [r for r in ranked[:100] if r["recovery"] == 3])]:
        if not group:
            continue
        def means(keys):
            return {k: round(statistics.mean(r[k] for r in group), 4) for k in keys}
        result[name] = dict(count=len(group), underwater=sum(r["underwater"] for r in group),
                            direct=sum(r["direct"] for r in group),
                            repeat_walks=sum(r["walks"]>1 for r in group),
                            average=means(["control_ms", "profile_ms", "tail", "faces"]),
                            stages=means(STAGES), details=means(DETAIL))
        if bsp:
            result[name]["bsp_ms"] = means(BSP_PARTS)
            result[name]["bsp_counts"] = means(BSP_COUNTS)
    if bsp:
        result["focus"] = [rows[i-1] for i in (458, 709, 972) if i <= len(rows)]
        result["note"] += " Only bsp_ms is additive within BSP. Traversal includes leaf and surface selection."
    result["late_recovery"] = [r for r in ranked if r["recovery"] == 3]
    (root / "report.json").write_text(json.dumps(result, indent=2))
    if __name__ == "__main__":
        print(json.dumps(result, indent=2))
    return result


def compare_bsp(root):
    def read(directory):
        with (directory / "frames.csv").open(newline="") as src:
            return list(csv.DictReader(src))
    baseline, candidate = read(root), read(root / "float")
    if len(baseline) != len(candidate) or len(baseline) != 985:
        raise ValueError("Expected two complete DEMO2 runs")
    keys = ["frame", "underwater", "tint", "walks"] + FLAGS + BSP_COUNTS
    changes = [int(a["frame"]) for a,b in zip(baseline, candidate)
               if any(a[k] != b[k] for k in keys)]
    slow = sorted(range(len(baseline)), key=lambda i: -float(baseline[i]["control_ms"]))[:100]
    def metrics(rows):
        return {key: round(statistics.mean(float(rows[i][key]) for i in slow), 5)
                for key in ["control_ms", "bsp"] + BSP_PARTS}
    summary = dict(changed_workload=changes, reference_top100=metrics(baseline),
                   same_frames_float=metrics(candidate),
                   improved=sum(float(b["control_ms"]) < float(a["control_ms"])
                                for a,b in zip(baseline, candidate)))
    (root / "comparison.json").write_text(json.dumps(summary, indent=2))
    print(json.dumps(summary, indent=2))
    if changes:
        raise ValueError("BSP workload changed, inspect comparison.json")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--analyze", type=Path)
    parser.add_argument("--a306w", action="store_true")
    parser.add_argument("--a307p", action="store_true", help="profile BSP on A306W")
    parser.add_argument("--compare-bsp", action="store_true",
                        help="run A307P on A306W and on the EE float variant")
    parser.add_argument("--checkpoints", action="store_true",
                        help="capture 458 and 709 in separate replays against the selected baseline")
    args = parser.parse_args()
    if args.compare_bsp:
        args.a307p = True
    if args.a307p:
        args.a306w = True
    if args.checkpoints and (not args.a306w or args.analyze):
        parser.error("--checkpoints requires a fresh --a306w run")
    root = args.analyze or BUILD / ("pcsx2-a307p" if args.a307p else "pcsx2-a306w" if args.a306w else "pcsx2-a305p") / str(time.time_ns())
    if not args.analyze:
        root.mkdir(parents=True)
        print(root, flush=True)
        for name in ("control", "profile"):
            elf = build("a306w" if args.a306w else "a304w", throughput=True,
                        a305p=name == "profile" and not args.a307p,
                        a307p=name == "profile" and args.a307p)
            capture(args.pcsx2.resolve(), elf, root / name, 240)
    report(root)
    if args.compare_bsp:
        if not args.analyze:
            for name in ("control", "profile"):
                elf = build("a307p", throughput=True, a307p=name == "profile")
                capture(args.pcsx2.resolve(), elf, root / "float" / name, 240)
        report(root / "float")
        compare_bsp(root)
    if args.checkpoints:
        profiles = ("a306w", "a307p") if args.compare_bsp else ("a304w", "a306w")
        for profile in profiles:
            elf = build(profile, throughput=True, checkpoints=True)
            capture(args.pcsx2.resolve(), elf, root / profile, 240)
        rows = compare(root / profiles[0], root / profiles[1], root, ("458", "709"))
        (root / "checkpoints.json").write_text(json.dumps(rows, indent=2))
        print(json.dumps(rows, indent=2))
        if args.compare_bsp and any(row["changed_pixels"] for row in rows.values()):
            raise ValueError("BSP checkpoint images changed")
