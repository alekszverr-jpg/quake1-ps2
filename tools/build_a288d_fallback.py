"""Build the A272F-based 640-wide full-frame Software fallback audit."""
import hashlib
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NAME = "a288d-scene-640"
parent = shlex.split((ROOT / "build/a272f-gameplay-command.txt").read_text())
args = [sys.executable, *parent[1:], "--scene-bench"]
args[args.index("--internal-width") + 1] = "640"
(ROOT / f"build/{NAME}-command.txt").write_text(shlex.join(args))
with (ROOT / f"build/{NAME}-build.log").open("w") as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
artifact = ROOT / f"quake-{NAME}.elf"
shutil.copyfile(ROOT / "build/ntsc-gs-a288d-640-cache-local-unroll4/quake-packed.elf", artifact)
print(f"{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}", flush=True)
