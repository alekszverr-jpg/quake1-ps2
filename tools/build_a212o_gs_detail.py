"""Build A212O automatic demo1 benchmark with GS stage/texture transfer timings and no VSync."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a199l-gameplay-command.txt').read_text())
args.extend(['--gs-glquake-span-planes', '--gs-glquake-polygon-planes', '--gs-texture-transfer-tail', '--gs-world-tjunction-mesh', '--gs-world-near-polygons', '--gs-turbulent-full-polygons', '--gs-lightmap-coverage-probe', '--gs-alias-texel-center', '--gs-overlay-origin-fix'])
args.extend(['--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--frame-summary', '--gs-profile'])
(ROOT / 'build/a212o-gs-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a212o-gs-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a212o-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-gs-detail/quake-packed.elf'
artifact = ROOT / 'quake-a212o-demo1-gs-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a212o-gs-detail-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
