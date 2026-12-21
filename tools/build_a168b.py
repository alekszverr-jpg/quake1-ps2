"""Build gameplay and both measurements with identical A168B renderer flags."""
from pathlib import Path
import shlex, subprocess
args = shlex.split(Path('build/a167s-command.txt').read_text()) + ['--gs-turbulent-batch']
for label, extra in [('game', []), ('benchmark', ['--demo1-benchmark']),
                     ('frame-profile', ['--demo1-benchmark', '--frame-profile'])]:
    command = args + extra
    Path(f'build/a168b-{label}-command.txt').write_text(shlex.join(command))
    with open(f'build/a168b-{label}-build.log', 'w') as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
