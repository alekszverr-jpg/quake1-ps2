"""Diagnostic benchmark only; leave A234Z/A236B gameplay artifacts intact."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a238f-benchmark-command.txt').read_text())
args.append('--world-surface-profile')
(ROOT/'build/a239s-benchmark-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a239s-benchmark-build.log').open('w') as log:
 subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a239s-benchmark.elf'
shutil.copyfile(ROOT/'build/ntsc-gs-a239s-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a239s-benchmark-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
