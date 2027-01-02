"""A key missing from dui.ini (or no dui.ini at all) must mean the shipped setting: compare the code's fallbacks with
the shipped file, both ways."""
import configparser
import re
from pathlib import Path
root = Path(__file__).resolve().parents[1]
ini = configparser.ConfigParser()
ini.read(root / 'dui.ini')
source = (root / 'src/config.h').read_text() + (root / 'src/events.h').read_text()
read = {(s, k): d for s, k, d in re.findall(
    r'GetPrivateProfileIntA\(\s*"(\w+)"\s*,\s*"(\w+)"\s*,\s*(\d+)\s*,', source)}
read |= {(s, k): d for s, k, d in re.findall(
    r'GetPrivateProfileStringA\(\s*"(\w+)"\s*,\s*"(\w+)"\s*,\s*"([^"\\]*)"\s*,', source)}
queue = (root / 'src/event_queue.h').read_text()
def table(name):
    return re.findall(r'"([^"]*)"', re.search(name + r'\[EQ_KINDS\] = \{(.*?)\};', queue, re.S).group(1))
keys, sounds = table('eq_keys'), table('eq_default_sounds')
assert len(keys) == len(sounds)
read |= {('event_sounds', k): s for k, s in zip(keys, sounds)}
colors = re.findall(r'X\(\w+,"(\w+)",0x(\w{6})\)', (root / 'src/colors.h').read_text())
read |= {('colors', k): v for k, v in colors}
arrows = re.findall(r'X\(\w+,"(\w+)","([^"]*)","', (root / 'src/line_style.h').read_text())
read |= {('arrows', k): v for k, v in arrows}
shipped = {(s, k): v for s in ini.sections() for k, v in ini[s].items()}
assert set(read) == set(shipped), set(read) ^ set(shipped)
for key, value in shipped.items():
    assert read[key] == value, f'{key}: dui.ini ships {value}, the code falls back to {read[key]}'
# As shipped, nothing is collected beyond the small log.
assert {k: shipped['dev', k] for k in ('tab', 'log', 'sync_code', 'frames')} == {'tab': '0', 'log': 'small', 'sync_code': '0', 'frames': '0'}
assert shipped['debug', 'sync_log'] == shipped['los', 'profile'] == '0'
print(f'config: all {len(shipped)} shipped settings are also the defaults')
