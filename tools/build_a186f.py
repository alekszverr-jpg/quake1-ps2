"""Build a full-frame summary with the measured A185U renderer and timing."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a185u-cache-detail-command.txt').read_text())
for flag in ('--cache-summary', '--scan-profile', '--color-profile'):
    args.remove(flag)
args.append('--frame-summary')
(ROOT / 'build/a186f-frame-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a186f-frame-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a180f-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a186f-demo1-frame-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a186f-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
