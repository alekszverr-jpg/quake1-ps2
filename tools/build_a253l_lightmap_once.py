"""Build normal and detailed-audit A253L variants, preserving prior artifacts."""
from pathlib import Path
import hashlib,shlex,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]
for variant,previous,profile in [('gameplay','a251w','a253l'),('audit','a252t','a253l-audit')]:
 args=shlex.split((ROOT/f'build/{previous}-gameplay-command.txt').read_text())
 args[0]=sys.executable;args.append('--gs-lightmap-upload-once')
 (ROOT/f'build/a253l-{variant}-command.txt').write_text(shlex.join(args))
 with (ROOT/f'build/a253l-{variant}-build.log').open('w') as log:
  subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
 artifact=ROOT/f'quake-a253l-{variant}.elf'
 shutil.copyfile(ROOT/f'build/ntsc-gs-{profile}-640-cache-local-unroll4/quake-packed.elf',artifact)
 digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
 (ROOT/f'build/a253l-{variant}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
 print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
