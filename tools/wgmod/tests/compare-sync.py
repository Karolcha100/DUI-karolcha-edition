#!/usr/bin/env python3
"""Compare the simulation numbers of [debug] sync_log=1 between a match and its replay, or between two players.

compare-sync.py dui.log              the matches in one log, each with the next (a match, then its replay)
compare-sync.py first.log second.log the last match of each"""
import re
import sys


def matches(path):
    out, last = [], None
    for line in open(path, errors='replace'):
        if m := re.match(r'dui: sync: (\d+) s ((?:0x[0-9A-Fa-f]{8} ?){3})\s*$', line):
            t = int(m[1])
            if last is None or t <= last:
                out.append({})
            out[-1][t] = m[2].upper().split()
            last = t
    return out


def compare(a, b, name):
    common = sorted(a.keys() & b.keys())
    if len(common) < 3:
        print(f'{name}: only {len(common)} common moments, nothing to say')
        return None
    bad = [t for t in common if a[t] != b[t]]
    if bad:
        first = [what for what, x, y in zip(('positions', 'damage', 'suppression'), a[bad[0]], b[bad[0]]) if x != y]
        print(f'{name}: DIFFERENT from {bad[0] // 60}:{bad[0] % 60:02} on ({len(bad)} of {len(common)} moments), '
              f'first in {", ".join(first)}')
    else:
        print(f'{name}: THE SAME at all {len(common)} moments, up to {common[-1] // 60}:{common[-1] % 60:02}')
    return not bad


if len(sys.argv) == 3:
    a, b = matches(sys.argv[1]), matches(sys.argv[2])
    if not a or not b:
        sys.exit('no sync lines: is [debug] sync_log=1 set in dui.ini? (Logs from before 2026-12-30 23:30 had unit ids in them and cannot be compared.)')
    results = [compare(a[-1], b[-1], 'last match of each log')]
elif len(sys.argv) == 2:
    a = matches(sys.argv[1])
    if len(a) < 2:
        sys.exit(f'{len(a)} match(es) with sync lines; two are needed (a match and its replay)')
    results = [compare(a[i], a[i + 1], f'match {i + 1} and match {i + 2}') for i in range(len(a) - 1)]
else:
    sys.exit(__doc__)
sys.exit(1 if False in results else 2 if True not in results else 0)
