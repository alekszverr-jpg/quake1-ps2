"""Build A220D plus exact foreground mask batching, with coarse timers only."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
base = shlex.split((ROOT/'build/a220d-gameplay-command.txt').read_text())
base.append('--alias-mask-batch')
variants = [
    ('a222m-benchmark',base+['--demo1-benchmark','--benchmark-no-vsync','--frame-profile','--frame-summary'], 'ntsc-gs-a222m-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile','quake-a222m-mask-batch-benchmark.elf'),
    ('a222m-gameplay',base,'ntsc-gs-a222m-640-cache-local-unroll4','quake-a222m-gameplay-metrics.elf'),
]
for label,args,profile,name in variants:
    (ROOT/f'build/{label}-command.txt').write_text(shlex.join(args))
    with (ROOT/f'build/{label}-build.log').open('w') as log:
        subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
    artifact = ROOT/name
    shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf',artifact)
    digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
    (ROOT/f'build/{label}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
    print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
