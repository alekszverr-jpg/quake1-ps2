"""Build an in-game GS/Software/lightmap comparison."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a197r-gameplay-command.txt').read_text())
args.append('--gs-glquake-debug')
(ROOT / 'build/a198d-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a198d-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a198d-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a198d-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a198d-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
