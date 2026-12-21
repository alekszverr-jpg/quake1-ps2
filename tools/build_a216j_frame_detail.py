"""Build the accepted A216J renderer with whole-frame stage measurements."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a216j-gameplay-command.txt').read_text())
args.extend(['--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--frame-summary'])
(ROOT / 'build/a216j-frame-detail-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a216j-frame-detail-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a216j-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf'
artifact = ROOT / 'quake-a216j-demo1-frame-detail-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a216j-frame-detail-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
