"""A241S fused world/PVS traversal; preserves A240V experimental commands."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess
ROOT=Path(__file__).resolve().parents[1]
for variant in ('benchmark','gameplay'):
    base='a240v'
    args=shlex.split((ROOT/f'build/{base}-{variant}-command.txt').read_text())
    args.append('--world-single-pass')
    profile='ntsc-gs-a241s-640-cache-local-unroll4'
    if variant=='benchmark':
        profile='ntsc-gs-a241s-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile'
    label=f'a241s-{variant}'
    (ROOT/f'build/{label}-command.txt').write_text(shlex.join(args))
    with (ROOT/f'build/{label}-build.log').open('w') as log:
        subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
    artifact=ROOT/f'quake-{label}.elf'
    shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf',artifact)
    digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
    (ROOT/f'build/{label}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
    print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
