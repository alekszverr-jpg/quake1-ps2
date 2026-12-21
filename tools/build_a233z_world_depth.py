"""Measure accepted-frame CPU world Z cost and span journal demand on A232S."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess

ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a232s-gameplay-command.txt').read_text())
args+=['--demo1-benchmark','--benchmark-no-vsync','--frame-profile','--scan-profile','--scan-work-profile','--world-depth-profile']
(ROOT/'build/a233z-benchmark-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a233z-benchmark-build.log').open('w') as log:
    subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
profile='ntsc-gs-a233z-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-scan-detail'
artifact=ROOT/'quake-a233z-benchmark.elf'
shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a233z-benchmark-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
