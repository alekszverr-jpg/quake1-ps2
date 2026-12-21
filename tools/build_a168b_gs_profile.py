"""Instrument A168B presentation only; retain renderer flags and old artifacts."""
from pathlib import Path
import shlex, subprocess
args = shlex.split(Path('build/a168b-frame-profile-command.txt').read_text()) + ['--gs-profile']
Path('build/a168b-gs-detail-command.txt').write_text(shlex.join(args))
with open('build/a168b-gs-detail-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
