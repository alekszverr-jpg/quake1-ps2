"""Build A214F scan/surface and Software colour breakdown benchmark."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a199l-gameplay-command.txt').read_text())
args.extend(['--gs-glquake-span-planes', '--gs-glquake-polygon-planes', '--gs-texture-transfer-tail', '--gs-world-tjunction-mesh', '--gs-world-near-polygons', '--gs-turbulent-full-polygons', '--gs-lightmap-coverage-probe', '--gs-alias-texel-center', '--gs-overlay-origin-fix'])
args.extend(['--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--scan-profile', '--color-profile', '--scan-summary', '--gs-world-packet-batch', '--gs-world-full-color-defer'])
(ROOT / 'build/a214f-scan-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a214f-scan-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a214f-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-scan-detail-colour/quake-packed.elf'
artifact = ROOT / 'quake-a214f-demo1-scan-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a214f-scan-detail-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
