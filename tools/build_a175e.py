"""Build four-pixel-edge lazy colour gameplay and comparable LAZY DETAIL benchmark."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a174b-game-command.txt'),
                    ('lazy-detail', 'build/a174b-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-edge4']
    Path(f'build/a175e-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a175e-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
