"""Build A189L with focused atlas construction timings."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a189l-render-rest-command.txt').read_text())
args.append('--atlas-summary')
(ROOT / 'build/a190a-atlas-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a190a-atlas-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a190a-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a190a-demo1-atlas-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a190a-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
