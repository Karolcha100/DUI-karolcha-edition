"""Validate LOS engine helpers and the cursor-world-position calling convention."""
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 're'))
from pe import PE, EXE

pe = PE(EXE)
source = (Path(__file__).resolve().parents[1] / 'src/los.h').read_text()
guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+),(0x[0-9A-F]+)u\}', source)
assert len(guards) > 50
for address, length, expected in guards:
    at, n, expected = int(address, 16), int(length, 16), int(expected, 16)
    offset = pe.va2off(at)
    value = 2166136261
    for byte in pe.d[offset:offset + n]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    assert value == expected, f'fingerprint differs at {at:#x}'

# Caller pushes flag, address of world XYZ, order, event (thiscall ret16).
off = pe.va2off(0xBE0787)
assert pe.d[off:off+7] == bytes.fromhex('50 8d 45 d8 8b cf 50')
call = pe.va2off(0xBE079B)
assert pe.d[call] == 0xe8
assert 0xBE079B + 5 + struct.unpack_from('<i', pe.d, call + 1)[0] == 0xBDE0D0
print(f'los: {len(guards)} native fingerprints and cursor world-position caller match')
