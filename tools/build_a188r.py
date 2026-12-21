"""Build A187O renderer with focused render-rest timing."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a187o-other-detail-command.txt').read_text())
args.append('--render-rest-summary')
(ROOT / 'build/a188r-render-rest-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a188r-render-rest-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a188r-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a188r-demo1-render-rest-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a188r-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
