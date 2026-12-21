"""Build value-filtered lazy colour gameplay and comparable LAZY DETAIL benchmark."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a175e-game-command.txt'),
                    ('lazy-detail', 'build/a175e-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-value-filter']
    Path(f'build/a176v-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a176v-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
