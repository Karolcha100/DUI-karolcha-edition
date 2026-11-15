"""Check notification hook sites, ABI prefixes, suppression jumps and configuration coverage."""
import configparser
import re
import struct
import sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / 're'))
from pe import PE, EXE
pe = PE(EXE)
source = (root / 'src/events.h').read_text()
guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+),(0x[0-9A-F]+)u\}', source)
assert len(guards) >= 30
for address, length, expected in guards:
    at, n, expected = int(address,16), int(length,16), int(expected,16)
    o = pe.va2off(at)
    value = 2166136261
    for b in pe.d[o:o+n]: value = ((value ^ b)*16777619)&0xffffffff
    assert value == expected, f'fingerprint differs at {at:#x}'

def raw(at, n):
    off = pe.va2off(at)
    return pe.d[off:off+n]
def call(at, target):
    data = raw(at,5)
    assert data[0] == 0xe8 and at+5+struct.unpack_from('<i',data,1)[0] == target, hex(at)
for at, target in [(0xC9C03A,0xA94B30),(0xAA68A0,0xBB3EE0),(0xA9530D,0xA954B0),
                   (0xA94C6A,0xA954B0),(0xA94F0A,0xA954B0),
                   (0xC3EBBE,0xA93410),(0xC3EBEF,0xA93410)]: call(at,target)
# Capture call bridge's extra unit comes from the producer's preserved frame slot.
assert raw(0xC3E71F,3) == bytes.fromhex('897d10')
# Space descriptor -> controller -> scene -> camera, shared with the UI-only view snapshot.
assert raw(0x9AABE8,3) == bytes.fromhex('8b712c')
assert raw(0x9AABFA,3) == bytes.fromhex('8b7660')
assert raw(0x9AAC47,3) == bytes.fromhex('8b4670')
# The trampoline helper copies these prefixes without relocation. Full instruction boundaries,
# no rel32 instructions, no conditional branch into the displaced span.
for address, data in [(0xBFC930,'83ec085657'),(0xA95120,'558bec6aff'),(0xA951A0,'558bec6aff'),
                      (0xBFEDE0,'558bec6aff'),(0xC95040,'558d6c249c'),
                      (0xAA6650,'538bdc83ec08'),(0xA953F0,'83ec0c5556'),(0xBAE530,'568b714485f6'),
                      (0x99E5B0,'83ec38a11817dd01')]:
    assert raw(address,len(data)//2) == bytes.fromhex(data), hex(address)
assert 0x120BA40+5+0x215 == 0x120BC5A
assert raw(0x120850B,5) == bytes.fromhex('a180e20402')
assert 0x120850B+5+0x13D == 0x120864D
assert raw(0x120864D,7) == bytes.fromhex('f74778ffffff07')
assert raw(0x120F3A6,14) == bytes.fromhex('80782c00742c0f28d0f30f5c5024')
assert 0x120F3A6+7+5+0x53 == 0x120F405
# Camera descriptor is the concrete modern-warfare descriptor, native return optional<float>.
assert pe.u32(0x19873E8+0x28) == 0x9AABD0
assert raw(0x9AAD1E,3) == bytes.fromhex('c20800')
# Camera frustum construction uses these normalized bounds for all three axes.
assert struct.unpack('<4f',raw(0x193D820,16)) == (-1.,-1.,-1.,1.)
assert struct.unpack('<4f',raw(0x193D4E0,16)) == (1.,1.,1.,1.)
call(0xAD6673,0x6C15B0)
call(0xAD6684,0x6D3390)
# All nineteen documented baseline types must have an explicit sound setting.
queue = (root / 'src/event_queue.h').read_text()
keys = re.search(r'eq_keys\[EQ_KINDS\] = \{(.*?)\};',queue,re.S).group(1)
keys = re.findall(r'"([a-z_]+)"',keys)
ini = configparser.ConfigParser()
ini.read(root / 'wgmod.ini')
assert len(keys) == 19 and set(keys) == set(ini['event_sounds'])
# String-valued cues and their parser are exercised by events-native.c.
assert ini.getint('events','enabled') == 1
for key, expected in {'merge_ms':15000, 'damage_threshold':2, 'suppression_threshold':200,
                      'threshold_window_ms':6000, 'offscreen_only':1}.items():
    assert ini.getint('events',key) == expected
print(f'events: {len(guards)} executable fingerprints, hook/camera/audio ABI sites and all 19 sound keys match')
