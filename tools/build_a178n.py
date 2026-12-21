"""Build A178N: A175E admission with full-block-only colour skipping."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a175e-game-command.txt'),
                    ('lazy-detail', 'build/a175e-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-full-only']
    Path(f'build/a178n-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a178n-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
