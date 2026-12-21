"""Build A214F gameplay with the expanded 8192-span journal."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a214f-gameplay-command.txt').read_text())
args.append('--gs-world-large-journal')
(ROOT / 'build/a216j-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a216j-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a216j-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a216j-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a216j-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
