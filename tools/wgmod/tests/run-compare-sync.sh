#!/bin/sh
# The match/replay comparison itself, on made-up logs.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
python3 - <<'P'
import pathlib, subprocess, sys
def log(name, *runs):
    lines = ['dui: something else 12 s 0x00000000 more']
    for change, n in runs:
        lines += [f'dui: sync: {t * 10} s 0x{(t * 2654435761 + (t >= change)) & 0xffffffff:08X} 0x{t:08X} 0x00000000' for t in range(1, n)]
    p = pathlib.Path('build') / name; p.write_text('\n'.join(lines) + '\n'); return str(p)
def run(*logs): return subprocess.run([sys.executable, 'tests/compare-sync.py', *logs], capture_output=True, text=True)
same = run(log('sync-a.log', (99, 60), (99, 50)))
assert same.returncode == 0 and 'THE SAME at all 49' in same.stdout, same
other = run(log('sync-b.log', (99, 60), (30, 60)))
assert other.returncode == 1 and 'DIFFERENT from 5:00' in other.stdout and 'first in positions' in other.stdout and 'damage' not in other.stdout, other
assert run('build/sync-a.log', 'build/sync-b.log').returncode == 1
assert run(log('sync-c.log', (99, 60))).returncode == 1 and run(log('sync-d.log')).returncode == 1
print('compare-sync: same, different and missing runs told apart')
P
