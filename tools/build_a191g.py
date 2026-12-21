"""Build the staged GLQuake-style ordinary BSP experiment."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a189l-render-rest-command.txt').read_text())
args = [arg for arg in args if arg not in
        ('--other-summary', '--render-rest-summary', '--gs-atlas-skip-lightmaps')]
args.append('--gs-glquake-world')
(ROOT / 'build/a191g-glquake-world-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a191g-glquake-world-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a191g-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a191g-demo1-glquake-world-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a191g-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
