"""Build one eligibility diagnostic, preserving A174B renderer flags."""
from pathlib import Path
import shlex
import subprocess

args = shlex.split(Path('build/a174b-lazy-detail-command.txt').read_text())
args += ['--lazy-reject-profile']
Path('build/a174b-eligibility-command.txt').write_text(shlex.join(args))
with open('build/a174b-eligibility-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
