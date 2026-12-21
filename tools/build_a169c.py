"""Build A169C gameplay, benchmark and detailed presentation profile."""
from pathlib import Path
import shlex, subprocess
args = shlex.split(Path('build/a168b-game-command.txt').read_text()) + ['--gs-turbulent-reuse']
for label, extra in [('game', []), ('benchmark', ['--demo1-benchmark']),
                     ('gs-detail', ['--demo1-benchmark', '--frame-profile', '--gs-profile'])]:
    command = args + extra
    Path(f'build/a169c-{label}-command.txt').write_text(shlex.join(command))
    with open(f'build/a169c-{label}-build.log', 'w') as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
