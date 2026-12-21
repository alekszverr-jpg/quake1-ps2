"""Build A220D with its existing exclusive entity timers and a compact summary."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT/'build/a220d-gameplay-command.txt').read_text())
args.extend(['--demo1-benchmark','--benchmark-no-vsync','--ent-profile',
             '--ent-profile-detail','--entity-work-profile'])
(ROOT/'build/a221e-entity-work-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a221e-entity-work-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT/'build/ntsc-gs-a221e-640-demo1-bench-no-vsync-cache-local-unroll4-ent-profile-detail/quake-packed.elf'
artifact = ROOT/'quake-a221e-entity-work-benchmark.elf'
shutil.copyfile(packed,artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a221e-entity-work-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
