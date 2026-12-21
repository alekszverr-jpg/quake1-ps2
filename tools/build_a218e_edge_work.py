"""Build A216J renderer with active edge/span work measured separately."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a217s-scan-work-command.txt').read_text())
args.append('--edge-work-profile')
(ROOT / 'build/a218e-edge-work-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a218e-edge-work-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a218e-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-scan-detail/quake-packed.elf'
artifact = ROOT / 'quake-a218e-demo1-edge-work-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a218e-edge-work-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
