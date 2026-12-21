"""Build normal-startup A193P with metrics, without benchmark/profiling."""
from pathlib import Path
import hashlib
import shlex
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
args = shlex.split((ROOT / 'build/a193p-glquake-pairs-command.txt').read_text())
removed = {'--demo1-benchmark', '--benchmark-no-vsync', '--frame-profile', '--frame-summary'}
args = [arg for arg in args if arg not in removed]
(ROOT / 'build/a193p-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT / 'build/a193p-gameplay-build.log').open('w') as log:
    subprocess.run(args, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
packed = ROOT / 'build/ntsc-gs-a193p-640-cache-local-unroll4/quake-packed.elf'
artifact = ROOT / 'quake-a193p-gameplay-metrics.elf'
shutil.copyfile(packed, artifact)
digest = hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT / 'build/a193p-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
