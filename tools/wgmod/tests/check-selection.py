"""Check the selection panel's native ABI/fingerprints against the local, unmodified game."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 're'))
from pe import PE, EXE

pe = PE(EXE)
source = (Path(__file__).resolve().parents[1] / 'src/selection.h').read_text()
guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+),(0x[0-9A-F]+)u\}', source)
assert len(guards) > 25
for address, length, expected in guards:
    at, n, expected = int(address, 16), int(length, 16), int(expected, 16)
    offset = pe.va2off(at)
    value = 2166136261
    for byte in pe.d[offset:offset + n]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    assert value == expected, f'fingerprint differs at {at:#x}'


def code(at, n):
    offset = pe.va2off(at)
    return pe.d[offset:offset + n]


# Slots replaced: the left block's draw (ret 4) and input (ret 8).
assert pe.u32(0x19FFE84 + 8) == 0x11D0A30 and pe.u32(0x19FFE84 + 12) == 0x11D0D00
# The Tab handler's first seven bytes are whole instructions without a relative operand.
assert code(0x9AB920, 7) == bytes.fromhex('538b5c24085657')
# The bound key is [[[handler+160]+48]+68]+C; pressed is the event's byte +8.
assert code(0x9AB92B, 15) == bytes.fromhex('8b87600100008b40488b40688b700c')
assert code(0x9AB947, 4) == bytes.fromhex('807b0800')
# The selectable test is the handler's slot 16, taking a unit proxy.
assert code(0x99E4D4, 3) == bytes.fromhex('8b5140')
# A digit key's control group is the digit: key - '0', ids at group * 16 + 2C.
assert code(0xAC9D1E, 3) == bytes.fromhex('8d6ad0')
print(f'selection: {len(guards)} native fingerprints and all patched sites match')
