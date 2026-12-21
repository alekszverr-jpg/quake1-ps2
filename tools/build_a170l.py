"""Build A170L gameplay and uninstrumented demo1."""
from pathlib import Path
import shlex, subprocess
args=shlex.split(Path('build/a169c-game-command.txt').read_text())+['--gs-world-lazy-color']
for label,extra in [('game',[]),('benchmark',['--demo1-benchmark'])]:
    command=args+extra
    Path(f'build/a170l-{label}-command.txt').write_text(shlex.join(command))
    with open(f'build/a170l-{label}-build.log','w') as log:
        subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,check=True)
