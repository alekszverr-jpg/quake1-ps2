"""Build specialized-block lazy colour gameplay and comparable LAZY DETAIL benchmark."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a173p-game-command.txt'),
                    ('lazy-detail', 'build/a173p-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-block16']
    Path(f'build/a174b-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a174b-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
