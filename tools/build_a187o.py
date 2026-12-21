"""Build the A186F renderer with a breakdown of unmeasured frame work."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a186f-frame-detail-command.txt').read_text())
args.append('--other-summary')
(ROOT / 'build/a187o-other-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a187o-other-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a187o-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a187o-demo1-other-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a187o-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
