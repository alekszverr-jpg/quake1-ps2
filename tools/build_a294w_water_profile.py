"""Build automatic 640-wide water rejection and world recovery profiling for a stock demo."""
import argparse
import hashlib
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("demo", type=int, choices=(1, 2, 3), nargs="?", default=1)
demo = parser.parse_args().demo
NAME = f"a294w-demo{demo}-640"
parent = shlex.split((ROOT / "build/a272f-gameplay-command.txt").read_text())
args = [sys.executable, *parent[1:], "--scene-bench", "--demo1-benchmark", "--benchmark-no-vsync",
        "--benchmark-demo", str(demo)]
args[args.index("--internal-width") + 1] = "640"
(ROOT / f"build/{NAME}-command.txt").write_text(shlex.join(args))
with (ROOT / f"build/{NAME}-build.log").open("w") as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
artifact = ROOT / f"quake-{NAME}.elf"
suffix = "" if demo == 1 else f"-d{demo}"
shutil.copyfile(ROOT / f"build/ntsc-gs-a294w-640-demo1-bench{suffix}-no-vsync-cache-local-unroll4/quake-packed.elf", artifact)
print(f"{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}", flush=True)
