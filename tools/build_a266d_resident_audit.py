"""Build A266D current resident-page timing diagnostic."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a265r-gameplay-command.txt').read_text());args[0]=sys.executable;args.append('--gs-page-audit')
(ROOT/'build/a266d-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a266d-gameplay-build.log').open('w') as log:subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a266d-gameplay.elf';shutil.copyfile(ROOT/'build/ntsc-gs-a266d-640-cache-local-unroll4/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper();(ROOT/'build/a266d-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n');print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
