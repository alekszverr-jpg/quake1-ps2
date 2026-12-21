"""Build A219S gameplay and matched frame-summary A/B benchmarks."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
base = shlex.split((ROOT/'build/a216j-gameplay-command.txt').read_text())
bench = ['--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--frame-summary']
variants = [
    ('a216j-span-control', base + bench, 'ntsc-gs-a216j-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile', 'quake-a216j-span-control-benchmark.elf'),
    ('a219s-span-benchmark', base + ['--span-fast-walk'] + bench, 'ntsc-gs-a219s-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile', 'quake-a219s-span-benchmark.elf'),
    ('a219s-gameplay', base + ['--span-fast-walk'], 'ntsc-gs-a219s-640-cache-local-unroll4', 'quake-a219s-gameplay-metrics.elf'),
]
for label,args,profile,name in variants:
    (ROOT/f'build/{label}-command.txt').write_text(shlex.join(args))
    with (ROOT/f'build/{label}-build.log').open('w') as log:
        subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    artifact = ROOT/name
    shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf', artifact)
    digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
    (ROOT/f'build/{label}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
    print(f'Built: {artifact}\nSHA256: {digest}', flush=True)
