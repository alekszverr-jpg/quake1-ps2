"""Build the 64-surface gameplay ELF with GS underwater distortion."""
import hashlib
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
name = "a303w-gameplay"
parent = shlex.split((root / "build/a297w-gameplay-command.txt").read_text())
args = [sys.executable, *parent[1:], "--gs-warp-gameplay"]
(root / f"build/{name}-command.txt").write_text(shlex.join(args))
with (root / f"build/{name}-build.log").open("w") as log:
    subprocess.run(args, cwd=root, stdout=log, stderr=subprocess.STDOUT, check=True)
artifact = root / f"quake-{name}.elf"
packed = root / "build/ntsc-gs-a303w-640-cache-local-unroll4/quake-packed.elf"
shutil.copyfile(packed, artifact)
print(f"{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}", flush=True)
