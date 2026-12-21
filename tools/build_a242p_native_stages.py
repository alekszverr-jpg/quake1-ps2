"""Benchmark-only stage summary on accepted A241S; preserve gameplay artifact."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a241s-benchmark-command.txt').read_text())
for option in ('--world-cost-profile','--world-force-profile','--world-surface-profile'):
    args.remove(option)
args.append('--native-stage-profile')
(ROOT/'build/a242p-benchmark-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a242p-benchmark-build.log').open('w') as log:
    subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a242p-benchmark.elf'
shutil.copyfile(ROOT/'build/ntsc-gs-a242p-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a242p-benchmark-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
