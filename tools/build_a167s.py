"""Reproduce A167S from the A166W command, retaining the historical ELF."""
from pathlib import Path
import shlex, subprocess
args = shlex.split(Path('build/a166w-command.txt').read_text())
args.append('--gs-turbulent-spans')
Path('build/a167s-command.txt').write_text(shlex.join(args))
with open('build/a167s-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
