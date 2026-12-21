"""Build experimental scalar alias loop unrolling on A225R."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess

ROOT = Path(__file__).resolve().parents[1]
base = shlex.split((ROOT / 'build/a225r-gameplay-command.txt').read_text())
base.append('--alias-span-unroll4')
for variant in ('benchmark', 'gameplay'):
    args = base.copy()
    profile = 'ntsc-gs-a226u-640-cache-local-unroll4'
    if variant == 'benchmark':
        args += ['--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--frame-summary']
        profile = 'ntsc-gs-a226u-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile'
    label = f'a226u-{variant}'
    (ROOT / f'build/{label}-command.txt').write_text(shlex.join(args))
    with (ROOT / f'build/{label}-build.log').open('w') as log:
        subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    artifact = ROOT / f'quake-a226u-{variant}.elf'
    shutil.copyfile(ROOT / 'build' / profile / 'quake-packed.elf', artifact)
    digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
    (ROOT / f'build/{label}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
    print(f'Built: {artifact}\nSHA256: {digest}', flush=True)
