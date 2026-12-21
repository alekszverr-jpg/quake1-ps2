"""Build A273P protect future world base cache groups."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a272f-gameplay-command.txt').read_text());args[0]=sys.executable;args.append('--gs-world-cache-protect')
(ROOT/'build/a273p-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a273p-gameplay-build.log').open('w') as log:subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a273p-gameplay.elf';shutil.copyfile(ROOT/'build/ntsc-gs-a273p-640-cache-local-unroll4/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper();(ROOT/'build/a273p-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n');print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
