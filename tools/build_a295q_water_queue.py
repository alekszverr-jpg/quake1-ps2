"""Build the automatic 640-wide demo2 water queue A/B benchmark."""
import argparse
import hashlib
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--small-limit", type=int, choices=(48, 64), default=48)
small_limit = parser.parse_args().small_limit
profile = "a296q" if small_limit == 64 else "a295q"
name = f"{profile}-demo2-640"
parent = shlex.split((ROOT / "build/a272f-gameplay-command.txt").read_text())
args = [sys.executable, *parent[1:], "--scene-bench", "--demo1-benchmark",
        "--benchmark-no-vsync", "--benchmark-demo", "2", "--water-queue-ab", str(small_limit)]
args[args.index("--internal-width") + 1] = "640"
(ROOT / f"build/{name}-command.txt").write_text(shlex.join(args))
with (ROOT / f"build/{name}-build.log").open("w") as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
artifact = ROOT / f"quake-{name}.elf"
packed = ROOT / f"build/ntsc-gs-{profile}-640-demo1-bench-d2-no-vsync-cache-local-unroll4/quake-packed.elf"
shutil.copyfile(packed, artifact)
print(f"{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}", flush=True)
