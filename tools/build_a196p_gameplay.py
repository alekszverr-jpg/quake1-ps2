"""Preserve all affine planes when expanding BSP coverage, based on A195S."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a195s-gameplay-command.txt').read_text())
args.append('--gs-glquake-coverage-planes')
(ROOT / 'build/a196p-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a196p-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a196p-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a196p-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a196p-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
