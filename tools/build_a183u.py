"""Build A183U uncapped timedemo with the pending cache diagnostic."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a182c-cache-detail-command.txt').read_text())
args.append('--benchmark-no-vsync')
(ROOT / 'build/a183u-cache-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a183u-cache-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a182c-640-demo1-bench-no-vsync-frame-profile-scan-detail-colour/quake-packed.elf'
artifact = ROOT / 'quake-a183u-demo1-cache-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a183u-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
