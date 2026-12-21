"""Build A181S scan and colour detail on the A174B renderer."""
from pathlib import Path
import shlex
import subprocess

args = shlex.split(Path('build/a174b-lazy-detail-command.txt').read_text())
args.remove('--lazy-profile')
args += ['--scan-profile', '--color-profile', '--scan-summary']
Path('build/a181s-scan-detail-command.txt').write_text(shlex.join(args))
with open('build/a181s-scan-detail-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
