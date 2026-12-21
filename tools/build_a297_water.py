"""Build the 64-surface gameplay ELF and the automatic demo2 gate profile."""
import hashlib
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
builds = (
    ("a297w-gameplay", "a273p", "a297w-640", ["--water-queue-64"]),
    ("a297g-demo2-640", "a272f", "a297g-640-demo1-bench-d2-no-vsync",
     ["--scene-bench", "--demo1-benchmark", "--benchmark-no-vsync",
      "--benchmark-demo", "2", "--water-queue-ab", "64", "--demo-gate-profile"]),
)
for name, parent, profile, options in builds:
    command = shlex.split((ROOT / f"build/{parent}-gameplay-command.txt").read_text())
    args = [sys.executable, *command[1:], *options]
    (ROOT / f"build/{name}-command.txt").write_text(shlex.join(args))
    with (ROOT / f"build/{name}-build.log").open("w") as log:
        subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    artifact = ROOT / f"quake-{name}.elf"
    packed = ROOT / f"build/ntsc-gs-{profile}-cache-local-unroll4/quake-packed.elf"
    shutil.copyfile(packed, artifact)
    print(f"{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}", flush=True)
