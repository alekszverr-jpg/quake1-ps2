"""Reproduce A166W gameplay build from the documented baseline."""
from pathlib import Path
import shlex, subprocess
base=next(s for s in Path('docs/A155C.md').read_text().splitlines() if s.startswith('python tools/build.py '))
args=shlex.split(base)
args.remove('--gs-turbulent-software-fallback')
args += ['--gs-'+s for s in ['viewmodel-full-capture','viewmodel-memory-budget','viewmodel-single-color','viewmodel-preflight','viewmodel-packet-batch','alias-packet-batch','alias-span-mask-bounds','alias-local-steps','alias-reuse-cull','alias-fused-walk','turbulent-direct','turbulent-depth-fix','turbulent-st-rebase','turbulent-packet-fix','turbulent-rgba-texture']]
Path('build/a166w-command.txt').write_text(shlex.join(args))
with open('build/a166w-build.log','w') as log:
    subprocess.run(args,stdout=log,stderr=subprocess.STDOUT,check=True)
