"""Build opt-in A214F complete world colour deferral for visual checks."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a199l-gameplay-command.txt').read_text())
args.extend(['--gs-glquake-span-planes', '--gs-glquake-polygon-planes', '--gs-texture-transfer-tail', '--gs-world-tjunction-mesh', '--gs-world-near-polygons', '--gs-turbulent-full-polygons', '--gs-lightmap-coverage-probe', '--gs-alias-texel-center', '--gs-overlay-origin-fix', '--gs-world-packet-batch', '--gs-world-full-color-defer'])
(ROOT / 'build/a214f-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a214f-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a214f-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a214f-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a214f-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
