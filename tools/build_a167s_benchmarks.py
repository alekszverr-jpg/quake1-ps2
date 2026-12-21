"""Build the A167S demo1 pair without overwriting historical root ELFs."""
from pathlib import Path
import shlex, subprocess

args = shlex.split(Path('build/a167s-command.txt').read_text())
for label, extra in [('benchmark', []), ('frame-profile', ['--frame-profile'])]:
    command = args + ['--demo1-benchmark'] + extra
    Path(f'build/a167s-{label}-command.txt').write_text(shlex.join(command))
    with open(f'build/a167s-{label}-build.log', 'w') as log:
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
