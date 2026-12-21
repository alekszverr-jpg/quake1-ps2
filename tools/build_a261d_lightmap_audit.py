"""Build A261D lightmap content diagnostic."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a260l-gameplay-command.txt').read_text());args[0]=sys.executable;args.append('--gs-lightmap-content-audit')
(ROOT/'build/a261d-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a261d-gameplay-build.log').open('w') as log:subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a261d-gameplay.elf';shutil.copyfile(ROOT/'build/ntsc-gs-a261d-640-cache-local-unroll4/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper();(ROOT/'build/a261d-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n');print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
