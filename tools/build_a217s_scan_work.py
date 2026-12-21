"""Build A216J renderer with remaining scan work partitioned."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a216j-gameplay-command.txt').read_text())
args.extend(['--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--scan-profile', '--scan-work-profile'])
(ROOT / 'build/a217s-scan-work-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a217s-scan-work-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a217s-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-scan-detail/quake-packed.elf'
artifact = ROOT / 'quake-a217s-demo1-scan-work-no-vsync.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a217s-scan-work-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
