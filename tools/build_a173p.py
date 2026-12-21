"""Build deferred-projection lazy colour gameplay and comparable LAZY DETAIL benchmark."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a172m-game-command.txt'),
                    ('lazy-detail', 'build/a172m-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-skip-project']
    Path(f'build/a173p-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a173p-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
