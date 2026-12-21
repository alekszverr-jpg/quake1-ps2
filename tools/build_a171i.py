"""Build indexed lazy colour gameplay and comparable LAZY DETAIL benchmark."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a170l-game-command.txt'),
                    ('lazy-detail', 'build/a170l-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-row-index']
    Path(f'build/a171i-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a171i-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
