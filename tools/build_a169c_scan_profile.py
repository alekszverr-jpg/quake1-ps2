"""A169C renderer with existing scan timers aggregated over demo1."""
from pathlib import Path
import shlex, subprocess
args = shlex.split(Path('build/a169c-game-command.txt').read_text())
args += ['--demo1-benchmark', '--frame-profile', '--scan-profile']
Path('build/a169c-scan-detail-command.txt').write_text(shlex.join(args))
with open('build/a169c-scan-detail-build.log','w') as log:
    subprocess.run(args, stdout=log, stderr=subprocess.STDOUT, check=True)
