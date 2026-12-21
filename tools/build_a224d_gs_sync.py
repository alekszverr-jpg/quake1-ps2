"""Build A220D renderer with synchronous GS leaf timing."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a220d-gameplay-command.txt').read_text())
args.extend(['--demo1-benchmark','--benchmark-no-vsync','--frame-profile','--frame-summary','--gs-profile','--gs-sync-profile'])
(ROOT/'build/a224d-gs-sync-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a224d-gs-sync-build.log').open('w') as log:
 subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
packed=ROOT/'build/ntsc-gs-a224d-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-gs-detail/quake-packed.elf'
artifact=ROOT/'quake-a224d-gs-sync-benchmark.elf'
shutil.copyfile(packed,artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a224d-gs-sync-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}')
