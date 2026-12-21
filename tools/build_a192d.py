"""Build A192D with shared base/lightmap raster geometry."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a191g-glquake-world-command.txt').read_text())
args.append('--gs-glquake-shared-geometry')
(ROOT / 'build/a192d-glquake-geometry-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a192d-glquake-geometry-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a192d-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a192d-demo1-glquake-geometry-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a192d-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
