"""Compare A193P lighting with per-draw staged upload instead of LRU reuse."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a193p-gameplay-command.txt').read_text())
args.append('--gs-lightmap-draw-stream')
(ROOT / 'build/a195s-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a195s-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a195s-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a195s-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a195s-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
