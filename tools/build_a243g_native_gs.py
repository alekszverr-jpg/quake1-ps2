"""Two native GS views on accepted A241S; no gameplay rebuild."""
from pathlib import Path
import hashlib, shlex, shutil, subprocess
ROOT=Path(__file__).resolve().parents[1]
base=shlex.split((ROOT/'build/a242p-benchmark-command.txt').read_text())
base.remove('--native-stage-profile')
base+=['--gs-profile','--native-gs-profile']
for variant in ('passes','sync'):
    args=base.copy()
    if variant=='sync':args.append('--gs-sync-profile')
    label=f'a243g-{variant}'
    (ROOT/f'build/{label}-command.txt').write_text(shlex.join(args))
    with (ROOT/f'build/{label}-build.log').open('w') as log:
        subprocess.run(args,cwd=ROOT,stdout=log,stderr=subprocess.STDOUT,check=True)
    artifact=ROOT/f'quake-{label}-benchmark.elf'
    profile=f'ntsc-gs-a243g-640-demo1-bench-no-vsync-cache-local-unroll4-frame-profile-gs-detail-{variant}'
    shutil.copyfile(ROOT/'build'/profile/'quake-packed.elf',artifact)
    digest=hashlib.sha256(artifact.read_bytes()).hexdigest().upper()
    (ROOT/f'build/{label}-artifacts.txt').write_text(f'{digest}  {artifact}\n')
    print(f'Built: {artifact}\nSHA256: {digest}',flush=True)
