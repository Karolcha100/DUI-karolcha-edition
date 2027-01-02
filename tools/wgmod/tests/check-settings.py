"""Check the options page against the local, unmodified game and against config.h: fingerprints, the vtable slots it
replaces, and that every step a row offers is a value the config loader keeps."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 're'))
from pe import PE, EXE

pe = PE(EXE)
src = Path(__file__).resolve().parents[1] / 'src'
source = (src / 'settings.h').read_text()
guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+),(0x[0-9A-F]+)u\}', source)
assert len(guards) > 20
for address, length, expected in guards:
    at, n, expected = int(address, 16), int(length, 16), int(expected, 16)
    offset = pe.va2off(at)
    value = 2166136261
    for byte in pe.d[offset:offset + n]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    assert value == expected, f'fingerprint differs at {at:#x}'

pages = [[int(v, 16) for v in m] for m in
         re.findall(r'\{(0x\w+),(0x\w+),(0x\w+),(0x\w+)\},\s+/\*', source)]
assert len(pages) == 5
for vt, container, draw, take in pages:
    assert pe.u32(vt + 8) == draw and pe.u32(vt + 12) == take, f'{vt:#x}'
assert pe.u32(0x1A05770) == 0x1238C80
# The listener's first five ids open the five pages: state pushed = id + 1 (push imm8 after two pushes' setup).
for button in range(5):
    at = pe.va2off(pe.u32(0x1238FFC + 4 * button))
    assert pe.d[at + 0x11:at + 0x14] == bytes([0x50, 0x6A, button + 1]), button

root = src.parent
layout = (src / 'settings_layout.h').read_text()
config = (src / 'config.h').read_text() + (src / 'events.h').read_text()
text = r'"[^"]*"'
rows = []
for kind, args in re.findall(r'^    ST_(SWITCH|STEPS|LIST|PICK|MODE|TINT|CUE)\((.*)\),$', layout, re.M):
    a = re.findall(rf'{text}|[^,]+', args)
    rows.append((kind, a[2].strip('"'), a[3].strip('"'), a[6:]))
body = layout[layout.index('g_st_rows[] = {'):layout.index('#define ST_ROWS')]
assert len(rows) + body.count('\n    ST_EDIT_') + body.count('\n    ST_PRESS(') + body.count('\n    ST_TELL(') == body.count('\n    ST_')     # ARROWS: [arrows], check-config.py
kept = {'log_mb': lambda v: v <= 1000, 'pen_width': lambda v: 50 <= v <= 300, 'marker_width': lambda v: 50 <= v <= 300, 'marker_opacity': lambda v: 10 <= v <= 100, 'pen_opacity': lambda v: 10 <= v <= 100, 'pictures': lambda v: 15 <= v <= 100, 'range_m': lambda v: v == 0 or 500 <= v <= 7000, 'threads': lambda v: 1 <= v <= 4, **dict.fromkeys(('spots_width', 'weapons_width', 'armor_width', 'optics_width', 'stealth_width', 'mark_width', 'target_width'), lambda v: 50 <= v <= 500), 'name_size': lambda v: 50 <= v <= 300, 'name_scaling': lambda v: v <= 100, 'mark_size': lambda v: 50 <= v <= 300, 'mark_scaling': lambda v: v <= 100, 'text_size': lambda v: 50 <= v <= 300, 'bomb_text_size': lambda v: 50 <= v <= 300, 'text_scaling': lambda v: v <= 100, 'bomb_text_scaling': lambda v: v <= 100, **dict.fromkeys(('banner_aircraft_ms', 'banner_attack_ms', 'banner_contact_ms'), lambda v: v <= 60000), 'always_opacity': lambda v: 10 <= v <= 100, 'menu_scale': lambda v: 100 <= v <= 200, 'watch_pause_ms': lambda v: v <= 60000, 'tile_name_ms': lambda v: v <= 10000, 'tile_scale': lambda v: 50 <= v <= 300, 'scale': lambda v: 75 <= v <= 200, 'opacity': lambda v: 1 <= v <= 100, 'budget_us': lambda v: 1000 <= v <= 10000,
        'grid_m': lambda v: v == 0 or 25 <= v <= 1000, 'cells': lambda v: 16 <= v <= 512 and v % 2 == 0,
        'merge_ms': lambda v: v <= 60000, 'sound_cooldown_ms': lambda v: v <= 60000,
        'threshold_window_ms': lambda v: 1 <= v <= 60000, 'damage_threshold': lambda v: v <= 1000000,
        'suppression_threshold': lambda v: v <= 1000000}
queue = (src / 'event_queue.h').read_text()
names = re.findall(r'EQ_\w+', queue[queue.index('enum {'):queue.index('EQ_KINDS')])
keys = re.findall(r'"(\w+)"', queue[queue.index('eq_keys['):queue.index('eq_default_sounds[')])
cues = dict(zip(names, keys))
assert len(cues) == len(keys) == sum(kind == 'CUE' for kind, *_ in rows)
colors = {k: n for n, k in re.findall(r'X\((\w+),"(\w+)"', (src / 'colors.h').read_text())}
assert {k for kind, _, k, _ in rows if kind == 'TINT'} == set(colors)
for kind, section, key, rest in rows:
    if kind == 'PICK':
        assert (section, key) in {('panel', 'font'), ('objectives', 'names'), ('dev', 'log'), ('los', 'precision')}
        continue
    if kind == 'MODE':
        assert (section, key) in {('los', 'mode'), ('', '')}
        continue
    if kind == 'TINT':
        assert section == 'colors' and key in colors and rest[0] == 'CO_' + colors[key], key
        continue
    if kind == 'CUE':
        assert section == 'event_sounds' and cues[rest[0]] == key, key
        continue
    variable = rest[1]
    read = re.search(rf'{re.escape(variable)} = (?:\(int\))?GetPrivateProfileIntA\("{section}",\s*"{key}",\s*(\d+)', config)
    assert read, key
    if kind == 'SWITCH':
        assert key not in kept
        continue
    if kind == 'STEPS':
        lo, hi, step = map(int, rest[-3:])
        steps = list(range(lo, hi + 1, step))
    else:
        steps = [int(v) for v in rest[6:]]
        assert len(steps) == int(rest[5]) <= 8, key
    if key == 'range_m':
        assert steps.pop() == 0     # past the largest: to the spotting range
    assert steps == sorted(set(steps)) and all(map(kept[key], steps)), key
    assert int(read[1]) in steps, f'{key}: the default is not one of the steps'
# Every setting is on the page or knowingly left to the file.
offered = {(section, key) for _, section, key, _ in rows}
assert len(offered) == len(rows)
offered = {o for o in offered if o[0] not in ('colors', 'event_sounds', '')}
read = set(re.findall(r'GetPrivateProfile(?:Int|String)A\(\s*"(\w+)"\s*,\s*"(\w+)"', config))
assert read - offered == {('panel', 'font_face')}, read - offered
# Everything on the DEV tab is explained in the file players get, with its name in dui.ini; the lines about units share one entry.
about = (root / 'DEV-README.txt').read_text()
dev = re.findall(r'^    ST_(?:SWITCH|LIST|PICK)\(ST_DEV,[^,]+,"(\w+)","(\w+)","([^"]+)"', layout, re.M)
press = re.findall(r'^    ST_PRESS\([^,]+,"([^"]+)"', layout, re.M)
assert len(dev) == 6 and len(press) == 5
code = re.search(r'DV_DECK_CODE "(@[A-Za-z0-9+/=]+)"', (src / 'dev_state.h').read_text())[1]
assert code in about.split()
for section, key, label in dev:
    assert re.search(rf'^"{re.escape(label)}" +\[{section}\] {key}$', about, re.M), label
for label in press:
    assert re.search(rf'^"{re.escape(label)}" +a button', about, re.M), label
print(f'options page: {len(guards)} native fingerprints, {len(pages)} pages and {len(rows)} rows match')
