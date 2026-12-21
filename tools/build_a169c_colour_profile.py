"""A169C colour-category diagnostics, preserving renderer settings."""
from pathlib import Path
import shlex, subprocess
args=shlex.split(Path('build/a169c-scan-detail-command.txt').read_text())+['--color-profile']
Path('build/a169c-colour-detail-command.txt').write_text(shlex.join(args))
with open('build/a169c-colour-detail-build.log','w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
