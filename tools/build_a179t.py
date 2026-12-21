"""Build A179T tuned-admission control from A177F settings."""
from pathlib import Path
import shlex
import subprocess

for label, base in [('game', 'build/a177f-game-command.txt'),
                    ('lazy-detail', 'build/a177f-lazy-detail-command.txt')]:
    args = shlex.split(Path(base).read_text()) + ['--gs-lazy-value-tune']
    Path(f'build/a179t-{label}-command.txt').write_text(shlex.join(args))
    with open(f'build/a179t-{label}-build.log', 'w') as log:
        subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
