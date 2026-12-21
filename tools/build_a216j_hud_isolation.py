"""Build the accepted A216J gameplay renderer with isolated HUD sampling."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a216j-gameplay-command.txt').read_text())
with (ROOT / 'build/a216j-hud-isolation-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a216j-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a216j-hud-isolation-test.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a216j-hud-isolation-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
