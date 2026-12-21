"""Build the automatic demo2 GS/software underwater warp benchmark."""
import hashlib
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
name = "a299u-demo2-640"
parent = shlex.split((root / "build/a298u-demo2-640-command.txt").read_text())
args = [sys.executable, *parent[1:], "--demo-warp-gs-ab"]
(root / f"build/{name}-command.txt").write_text(shlex.join(args))
with (root / f"build/{name}-build.log").open("w") as log:
    subprocess.run(args, cwd=root, stdout=log, stderr=subprocess.STDOUT, check=True)
artifact = root / f"quake-{name}.elf"
packed = root / "build/ntsc-gs-a299u-640-demo1-bench-d2-no-vsync-cache-local-unroll4/quake-packed.elf"
shutil.copyfile(packed, artifact)
print(f"{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}", flush=True)
