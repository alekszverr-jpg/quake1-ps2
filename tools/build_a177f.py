"""Build A177F full-block control from A176V gameplay and diagnostic settings."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a176v-game-command.txt'),
                    ('lazy-detail', 'build/a176v-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-full-only']
    Path(f'build/a177f-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a177f-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
