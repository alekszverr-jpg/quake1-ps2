"""Replay underwater checkpoints in PCSX2 and compare framebuffer captures."""
import argparse
import configparser
import hashlib
import json
import shlex
import shutil
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
FRAMES = ("dry", "enter", "look-down", "look-up", "menu-open", "menu-closed")
HEADER = b"P6\n640 224\n255\n"
VERSION = 4
BASELINE = BUILD / "pcsx2-underwater" / "baseline-a303w"


def build(profile, throughput=False, a305p=False, checkpoints=False, a307p=False, bsp_float=False, lift=False, a311p=False, reuse=False):
    a321r = profile == "a321r"
    a320g = a321r or profile == "a320g"
    a319b = a320g or profile == "a319b"
    a318b = a319b or profile == "a318b"
    a317w = a318b or profile == "a317w"
    a316l = a317w or profile == "a316l"
    a315b = a316l or profile == "a315b"
    a314p = a315b or profile == "a314p"
    a313b = a314p or profile == "a313b"
    a312c = a313b or profile == "a312c"
    hud = a312c or profile == "a310h"
    if hud:
        profile = "a309b"
    lift_depth = profile == "a309b"
    if profile in ("a307p", "a308c", "a309b"):
        profile, bsp_float = "a306w", True
    command = shlex.split((BUILD / f"{profile}-gameplay-command.txt").read_text())
    suffix = "-demo2" if throughput else ""
    if throughput:
        command.append("--demo2-throughput")
    if checkpoints:
        command.append("--demo2-checkpoints")
        suffix += "-checkpoints"
    if lift:
        command.append("--lift-test")
        suffix += "-lift"
    if bsp_float:
        command.append("--bsp-float")
        suffix += "-bspfloat"
    if lift_depth:
        command.append("--lift-depth")
        suffix += "-liftdepth"
    if hud:
        command.append("--hud-options")
        suffix += "-hud"
    if a307p:
        command.append("--a307p")
        suffix += "-a307p"
    if a311p:
        command.append("--a311p")
        suffix += "-a311p"
    if a312c:
        command.append("--a312c")
        suffix += "-a312c"
    if a313b:
        command.append("--a313b")
        suffix += "-a313b"
    if a314p:
        command.append("--a314p")
        suffix += "-a314p"
    if a315b:
        command.append("--a315b")
        suffix += "-a315b"
    if a316l:
        command.append("--a316l")
        suffix += "-a316l"
    if a317w:
        command.append("--a317w")
        suffix += "-a317w"
    if a318b:
        command.append("--a318b")
        suffix += "-a318b"
    if a319b:
        command.append("--a319b")
        suffix += "-a319b"
    if a320g:
        command.append("--a320g")
        suffix += "-a320g"
    if a321r:
        command.append("--a321r")
        suffix += "-a321r"
    if a305p:
        command.append("--a305p")
        suffix += "-a305p"
    if not reuse:
        with (BUILD / f"{profile}-visual-build.log").open("w") as log:
            subprocess.run([sys.executable, *command[1:], "--visual-test"], cwd=ROOT,
                           stdout=log, stderr=subprocess.STDOUT, check=True)
    return BUILD / f"ntsc-gs-{profile}-640-cache-local-unroll4-visual{suffix}/quake-packed.elf"


def capture(exe, elf, directory, timeout, demo=None):
    directory = directory.resolve()
    directory.mkdir(parents=True)
    if demo is not None:
        (directory / "demo.id").write_text(str(demo), encoding="ascii")
    (directory / "id1").mkdir()
    for pak in sorted((ROOT / "id1").glob("*")):
        if pak.suffix.lower() == ".pak":
            shutil.copyfile(pak, directory / "id1" / pak.name.lower())
    guest = directory / "quake-visual.elf"
    shutil.copyfile(elf, guest)
    config = configparser.ConfigParser(interpolation=None, strict=False)
    config.optionxform = str
    with (exe.parent / "inis/PCSX2.ini").open(encoding="utf-8-sig") as src:
        config.read_file(src)
    folders = config["Folders"]
    bios = Path(folders["Bios"])
    folders["Bios"] = str(exe.parent / bios if not bios.is_absolute() else bios)
    for name in folders:
        if name != "Bios":
            folders[name] = str(directory / name.lower())
    config["UI"].update(StartPaused="false", PauseOnFocusLoss="false", ConfirmShutdown="false")
    config["EmuCore"].update(HostFs="true", SaveStateOnShutdown="false",
                            ConsoleToStdio="true", EnableDiscordPresence="false",
                            EnablePINE="false", EnablePatches="false")
    config["Logging"].update(EnableEEConsole="true", EnableIOPConsole="true")
    config["Achievements"].update(Enabled="false")
    config["DEV9/Eth"].update(EthEnable="false")
    for name in config["InputSources"]:
        config["InputSources"][name] = "false"
    config["MemoryCards"].update(Slot1_Enable="false", Slot2_Enable="false")
    ini = directory / "PCSX2/inis/PCSX2.ini"
    ini.parent.mkdir(parents=True)
    with ini.open("w", encoding="utf-8") as dst:
        config.write(dst)
    # A portable.ini next to PCSX2 overrides -datapath. Run an isolated
    # installation copy without that marker or the user's live settings.
    runtime = directory.parent / "runtime"
    if not runtime.exists():
        runtime.mkdir()
        for item in exe.parent.iterdir():
            if item.suffix.lower() == ".dll" or item == exe or item.name == "qt.conf":
                shutil.copyfile(item, runtime / item.name)
        for name in ("QtPlugins", "resources", "translations", "D3D12"):
            item = exe.parent / name
            if item.exists():
                shutil.copytree(item, runtime / name)
    args = [str(runtime / exe.name), "-batch", "-nogui", "-datapath", str(directory),
            "-logfile", str(directory / "emulog.txt"), "-elf", str(guest)]
    with (directory / "pcsx2.log").open("wb") as log:
        process = subprocess.Popen(args, cwd=runtime, stdout=log, stderr=subprocess.STDOUT)
        try:
            end = time.monotonic() + timeout
            while time.monotonic() < end and process.poll() is None:
                marker = directory / "visual.done"
                if marker.is_file() and marker.read_bytes() == b"complete\n":
                    return
                time.sleep(0.25)
            raise RuntimeError(f"PCSX2 did not finish in {directory}; exit={process.poll()}")
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()


def pixels(directory, frame):
    path = directory / f"visual-{frame}.ppm"
    data = path.read_bytes()
    if not data.startswith(HEADER) or len(data) != len(HEADER) + 640 * 224 * 3:
        raise ValueError(f"Invalid frame {path}")
    return data[len(HEADER):]


def write_png(path, rgb):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    scanlines = b"".join(b"\0" + rgb[i:i + 1920] for i in range(0, len(rgb), 1920))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                     chunk(b"IHDR", struct.pack(">IIBBBBB", 640, 224, 8, 2, 0, 0, 0)) +
                     chunk(b"IDAT", zlib.compress(scanlines)) + chunk(b"IEND", b""))


def compare(reference, candidate, directory, frames=FRAMES):
    rows = {}
    for frame in frames:
        before, after = pixels(reference, frame), pixels(candidate, frame)
        diff = bytes(abs(a - b) for a, b in zip(before, after))
        write_png(directory / f"ref-{frame}.png", before)
        write_png(directory / f"new-{frame}.png", after)
        write_png(directory / f"diff-{frame}.png", bytes(min(255, delta * 4) for delta in diff))
        changed = sum(any(diff[i:i+3]) for i in range(0, len(diff), 3))
        hud = diff[-640 * 24 * 3:]
        rows[frame] = {"changed_pixels": changed,
                       "changed_percent": round(100 * changed / (640 * 224), 3),
                       "hud_changed_pixels": sum(any(hud[i:i+3]) for i in range(0, len(hud), 3)),
                       "mean_rgb_error": round(sum(diff) / len(diff), 3),
                       "max_rgb_error": max(diff)}
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pcsx2", type=Path, default=Path("D:/Emulators/PCSX2/pcsx2-qtx64-avx2.exe"))
    parser.add_argument("--reference", help="default A306W for A307P, otherwise A303W")
    parser.add_argument("--candidate", default="a304w")
    parser.add_argument("--timeout", type=float, default=90)
    parser.add_argument("--reuse-builds", action="store_true")
    parser.add_argument("--baseline", type=Path,
                        help="reuse a reference directory from an earlier run")
    parser.add_argument("--fresh-reference", action="store_true",
                        help="capture the reference again rather than using the saved A303W frames")
    args = parser.parse_args()
    recent = ("a316l", "a317w", "a318b", "a319b", "a320g", "a321r")
    if args.reference is None and args.candidate in recent:
        args.reference = ("a315b", *recent)[recent.index(args.candidate)]
    if args.reference is None:
        args.reference = "a306w" if args.candidate in ("a307p", "a308c", "a309b", "a310h", "a312c", "a313b", "a314p", "a315b") else "a303w"
    if args.baseline and args.fresh_reference:
        parser.error("--baseline and --fresh-reference are mutually exclusive")
    # Older captures use wall time for notifications during paused views.
    if (not args.fresh_reference and not args.baseline and args.reference == "a303w"
            and (BASELINE / "version.txt").is_file()
            and (BASELINE / "version.txt").read_text().strip() == str(VERSION)):
        if all((BASELINE / f"visual-{name}.ppm").is_file() for name in FRAMES):
            args.baseline = BASELINE
    workspace = BUILD / "pcsx2-underwater" / str(time.time_ns())
    workspace.mkdir(parents=True)
    print(workspace, flush=True)
    reference = args.baseline or workspace / "reference"
    builds = [("candidate", args.candidate)]
    if not args.baseline:
        builds.insert(0, ("reference", args.reference))
    for title, profile in builds:
        elf = build(profile, reuse=args.reuse_builds)
        capture(args.pcsx2.resolve(), elf, workspace / title, args.timeout)
    rows = compare(reference, workspace / "candidate", workspace)
    progress = (workspace / "candidate/visual-progress.txt").read_text().splitlines()
    native_tint = "look-down native GS tint" in progress
    missing_tint = args.candidate in ("a304w", "a306w", "a307p", "a308c", "a309b", "a310h", "a312c", "a313b", "a314p", "a315b", *recent) and not native_tint
    result = {"version": VERSION, "reference": args.reference, "candidate": args.candidate,
              "look_down_native_tint": native_tint,
              "reference_path": str(reference.resolve()),
              "pcsx2_sha256": hashlib.sha256(args.pcsx2.read_bytes()).hexdigest(), "frames": rows}
    print(json.dumps(result, indent=2))
    (workspace / "report.json").write_text(json.dumps(result, indent=2) + "\n")
    if missing_tint:
        print("Missing native GS tint at look-down", file=sys.stderr)
    return missing_tint or any(row["changed_pixels"] for row in rows.values())


if __name__ == "__main__":
    sys.exit(main())
