"""Build A194E gameplay with undilated BSP base/lightmap geometry."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a193p-gameplay-command.txt').read_text())
args.append('--gs-glquake-exact-coverage')
(ROOT / 'build/a194e-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a194e-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a194e-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a194e-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a194e-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
