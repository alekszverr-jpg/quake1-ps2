"""Build one A170L diagnostic ELF; leave uninstrumented artifacts intact."""
from pathlib import Path
import shlex
import subprocess

args = shlex.split(Path('build/a170l-benchmark-command.txt').read_text())
args += ['--frame-profile', '--lazy-profile']
Path('build/a170l-lazy-detail-command.txt').write_text(shlex.join(args))
with open('build/a170l-lazy-detail-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
