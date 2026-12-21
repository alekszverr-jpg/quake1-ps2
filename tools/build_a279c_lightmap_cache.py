"""Build the A272F-based 640-wide lightmap cache A/B benchmark."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
parent = shlex.split((ROOT / 'build/a272f-gameplay-command.txt').read_text())
for width in (640,):
    args = [sys.executable, *parent[1:], '--scene-bench']
    args[args.index('--internal-width') + 1] = str(width)
    name = f'a279c-scene-{width}'
    (ROOT / f'build/{name}-command.txt').write_text(shlex.join(args))
    log_path = ROOT / f'build/{name}-build.log'
    with log_path.open('w') as log:
        subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    artifact = ROOT / f'quake-{name}.elf'
    shutil.copyfile(ROOT / f'build/ntsc-gs-a279c-{width}-cache-local-unroll4/quake-packed.elf', artifact)
    print(f'{artifact} {hashlib.sha256(artifact.read_bytes()).hexdigest().upper()}', flush=True)
