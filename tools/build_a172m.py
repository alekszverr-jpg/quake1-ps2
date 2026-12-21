"""Build bulk-filled lazy colour gameplay and comparable LAZY DETAIL benchmark."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a171i-game-command.txt'),
                    ('lazy-detail', 'build/a171i-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-mask-fill']
    Path(f'build/a172m-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a172m-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
