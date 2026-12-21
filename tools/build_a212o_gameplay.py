"""Centre direct alias skin samples; retain Native-confirmed A209C world geometry."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a199l-gameplay-command.txt').read_text())
args.extend(['--gs-glquake-span-planes', '--gs-glquake-polygon-planes', '--gs-texture-transfer-tail', '--gs-world-tjunction-mesh', '--gs-world-near-polygons', '--gs-turbulent-full-polygons', '--gs-lightmap-coverage-probe', '--gs-alias-texel-center', '--gs-overlay-origin-fix'])
(ROOT / 'build/a212o-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a212o-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a212o-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a212o-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a212o-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
