"""A244G ordered world group index: coarse benchmark and gameplay."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess
ROOT=Path(__file__).resolve().parents[1]
for variant in ('benchmark','gameplay'):
    base='a242p' if variant=='benchmark' else 'a241s'
    args=shlex.split((ROOT/f'build/{base}-{variant}-command.txt').read_text())
    args.append('--gs-world-group-index')
    label=f'a244g-{variant}'
    (ROOT/f'build/{label}-command.txt').write_text(shlex.join(args))
    with (ROOT/f'build/{label}-build.log').open('w') as log:
        subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
    profile='ntsc-gs-a244g-640-cache-local-unroll4'
    if variant=='benchmark':profile='ntsc-gs-a244g-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile'
    artifact=ROOT/f'quake-{label}.elf'
    shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf',artifact)
    digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
    (ROOT/f'build/{label}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
    print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
