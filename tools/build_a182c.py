"""Build A182C cache reuse/build diagnostic on the A174B renderer."""
from pathlib import Path
import shlex
import subprocess

args = shlex.split(Path('build/a181s-scan-detail-command.txt').read_text())
args.remove('--scan-summary')
args.append('--cache-summary')
Path('build/a182c-cache-detail-command.txt').write_text(shlex.join(args))
with open('build/a182c-cache-detail-build.log', 'w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
