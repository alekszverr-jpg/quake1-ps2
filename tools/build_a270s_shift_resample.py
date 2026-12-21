"""Build A270S exact shift NPOT resampling."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a265r-gameplay-command.txt').read_text());args[0]=sys.executable;args.append('--gs-npot-shift-resample')
(ROOT/'build/a270s-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a270s-gameplay-build.log').open('w') as log:subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a270s-gameplay.elf';shutil.copyfile(ROOT/'build/ntsc-gs-a270s-640-cache-local-unroll4/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper();(ROOT/'build/a270s-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n');print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
