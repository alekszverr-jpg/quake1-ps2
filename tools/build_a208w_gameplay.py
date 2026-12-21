"""Use full clipped water polygons with shared GS depth, retaining A206N exact coverage."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a199l-gameplay-command.txt').read_text())
args.extend(['--gs-glquake-span-planes', '--gs-glquake-polygon-planes', '--gs-texture-transfer-tail', '--gs-world-tjunction-mesh', '--gs-world-near-polygons', '--gs-turbulent-full-polygons'])
(ROOT / 'build/a208w-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a208w-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a208w-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a208w-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a208w-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
