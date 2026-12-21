"""Check E1M1 lift coverage against the same model raised by 1/8 unit."""
import argparse
import time
from pathlib import Path

from pcsx2_underwater import BUILD, build, capture, pixels, write_png


def mask(rgb):
    # LIGHTMAP marks brush geometry red. Exclude the status bar.
    return {i for i in range(0, 640 * 176 * 3, 3) if rgb[i:i+3] == bytes((255, 32, 32))}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--analyze", type=Path, help="existing run folder containing frames/")
    parser.add_argument("--hud", action="store_true", help="also check A310H display options")
    args = parser.parse_args()
    out = args.analyze or BUILD / "pcsx2-lift" / str(time.time_ns())
    print(out, flush=True)
    if not args.analyze:
        capture(args.pcsx2.resolve(), build("a310h" if args.hud else "a309b", lift=True), out / "frames", 90)
    frames = {}
    for name in ("low", "mask", "clearance", "side", "side-mask", "side-clearance",
                 "moving", "raised", "raised-mask", "floor"):
        frames[name] = pixels(out / "frames", name)
        write_png(out / (name + ".png"), frames[name])
    ok = True
    for prefix in ("", "side-"):
        actual = mask(frames[prefix + "mask"])
        reference = mask(frames[prefix + "clearance"])
        overlap = len(actual & reference) / max(1, len(actual | reference))
        print(f"{prefix}mask {len(actual)}/{len(reference)} IoU {overlap:.4f}")
        # Allow small silhouette changes from the clearance offset.
        ok &= len(reference) > 10000 and overlap >= 0.99
    ok &= len(mask(frames["raised-mask"])) > 10000
    ok &= frames["moving"] != frames["raised"] and frames["low"] != frames["floor"]
    if args.hud:
        for name in ("options", "dot", "cross", "off"):
            frames[name] = pixels(out / "frames", name)
            write_png(out / (name + ".png"), frames[name])
        for name, count in (("dot", 8), ("cross", 44), ("off", 0)):
            rgb = frames[name]
            white = sum(rgb[i:i+3] == bytes((255, 255, 255))
                        for y in range(84, 92) for x in range(312, 328)
                        for i in [3 * (640*y + x)])
            print(name, white, "white pixels")
            ok &= white == count
        ok &= frames["off"] == frames["floor"]
        ok &= frames["dot"][:240] != frames["off"][:240]
        ok &= frames["cross"][1920:3840] != frames["off"][1920:3840]
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
