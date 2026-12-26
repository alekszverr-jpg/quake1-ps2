"""Replay E1M1 ramp and ceiling with packed and standalone lightmaps."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess
import sys
import time
from pcsx2_underwater import BUILD, capture, pixels, write_png


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--analyze", type=Path)
    versions = parser.add_mutually_exclusive_group()
    versions.add_argument("--baseline", action="store_true")
    versions.add_argument("--a317w", action="store_true")
    versions.add_argument("--a318b", action="store_true")
    versions.add_argument("--a319b", action="store_true")
    versions.add_argument("--a320g", action="store_true")
    versions.add_argument("--a321r", action="store_true")
    args = parser.parse_args()
    out = args.analyze or BUILD / "ramp" / str(time.time_ns())
    if not args.analyze:
        cmd = shlex.split((BUILD / "a315b-gameplay-command.txt").read_text())[1:]
        suffix = "" if args.baseline else "-a316l"
        if suffix:
            cmd.append("--a316l")
        if args.a317w or args.a318b or args.a319b or args.a320g or args.a321r:
            cmd.append("--a317w")
            suffix += "-a317w"
        if args.a318b or args.a319b or args.a320g or args.a321r:
            cmd.append("--a318b")
            suffix += "-a318b"
        if args.a319b or args.a320g or args.a321r:
            cmd.append("--a319b")
            suffix += "-a319b"
        if args.a320g or args.a321r:
            cmd.append("--a320g")
            suffix += "-a320g"
        if args.a321r:
            cmd.append("--a321r")
            suffix += "-a321r"
        subprocess.run([sys.executable, *cmd, "--visual-test", "--lift-test", "--ramp-test"], check=True)
        elf, = BUILD.glob(f"ntsc*visual-lift-ramp*a315b{suffix}/quake-packed.elf")
        capture(args.pcsx2.resolve(), elf, out, 120)
    results = {}
    for scene, base in (("ramp", 0), ("ceiling", 150)):
        # Software images are diagnostic only. Both compared paths must
        # use the same GS geometry and differ only in lightmap delivery.
        for mode, offset in (("normal", 0), ("lightmap", 50)):
            for angle in range(25):
                frame = base + offset + angle
                pair = []
                for i in (frame, frame + 75):
                    rgb = pixels(out, f"ramp{i}")
                    write_png(out / f"visual-ramp{i}.png", rgb)
                    pair.append(rgb[:640*176*3])
                delta = [a-b for a, b in zip(*pair)] if pair[0] != pair[1] else [0]
                results[f"{scene}-{mode}-{angle}"] = [min(delta), max(delta)]
    (out / "comparison.json").write_text(json.dumps(results, indent=2))
    failures = [k for k, (lo, hi) in results.items() if lo < -2 or hi > 2]
    print(out, "pairs", len(results), "failed", failures)
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
