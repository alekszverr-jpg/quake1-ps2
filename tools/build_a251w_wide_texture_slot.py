"""Build the bounded wide-texture lane over A250R."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
args=shlex.split((ROOT/'build/a250r-gameplay-command.txt').read_text())
args[0]=sys.executable
args.append('--gs-wide-texture-slot')
(ROOT/'build/a251w-gameplay-command.txt').write_text(shlex.join(args))
with (ROOT/'build/a251w-gameplay-build.log').open('w') as log:
 subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
artifact=ROOT/'quake-a251w-gameplay.elf'
shutil.copyfile(ROOT/'build/ntsc-gs-a251w-640-cache-local-unroll4/quake-packed.elf',artifact)
digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
(ROOT/'build/a251w-gameplay-artifacts.txt').write_text(f'{digest}  {artifact}\n')
print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
