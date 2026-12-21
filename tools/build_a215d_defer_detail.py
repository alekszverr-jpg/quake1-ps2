"""Build A214F renderer with ordinary colour deferral reason measurements."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a214f-scan-detail-command.txt').read_text())
args.append('--world-defer-profile')
(ROOT / 'build/a215d-defer-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a215d-defer-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a215d-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-scan-detail-colour/quake-packed.elf'
artifact = ROOT / 'quake-a215d-demo1-defer-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a215d-defer-detail-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
