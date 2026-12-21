"""Build the A174B renderer with a standalone full-frame benchmark summary."""
from pathlib import Path
import shlex
import subprocess

args = shlex.split(Path('build/a174b-lazy-detail-command.txt').read_text())
args.remove('--lazy-profile')
args.append('--frame-summary')
Path('build/a180f-frame-detail-command.txt').write_text(shlex.join(args))
with open('build/a180f-frame-detail-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
