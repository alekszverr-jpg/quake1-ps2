"""Build A229H mixed-frame blocker diagnostic, retaining renderer ownership."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT/'build/a229h-benchmark-command.txt').read_text())
args.append('--alias-defer-detail')
(ROOT/'build/a230b-benchmark-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a230b-benchmark-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
profile = 'ntsc-gs-a230b-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile'
artifact = ROOT/'quake-a230b-benchmark.elf'
shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf', artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a230b-benchmark-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}', flush=True)
