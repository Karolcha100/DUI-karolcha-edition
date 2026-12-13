"""Validate the order display's executable assumptions: fingerprints, class vtables and order token names."""
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 're'))
from pe import PE, EXE

pe = PE(EXE)
source = (Path(__file__).resolve().parents[1] / 'src/orders.h').read_text()

guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+),(0x[0-9A-F]+)u\}', source)
assert len(guards) >= 10
for address, length, expected in guards:
    at, n, expected = int(address, 16), int(length, 16), int(expected, 16)
    value = 2166136261
    for byte in pe.d[pe.va2off(at):pe.va2off(at) + n]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    assert value == expected, f'fingerprint differs at {at:#x}'

# Every class constant is the vtable of the class it is named for (RTTI complete object locator).
classes = {
    'OD_VT_STATE_ENGINE': 'TStateEngineModule', 'OD_VT_GROUPABLE': 'TGroupableUnitModule',
    'OD_VT_GROUP': 'TGroupModule', 'OD_VT_LAND_HANDLER': 'TMouvementHandlerLandVehicle',
    'OD_VT_LINK_TEAM': 'TLinkTeamModule', 'OD_VT_DESTINATION': 'TOrderWithDestinationParameters',
    'OD_VT_TARGET': 'TOrderWithTargetParameters', 'OD_VT_DEST_TARGET': 'TOrderWithDestinationOrTargetParameters',
    'OD_VT_MOVE': 'TMoveOrderParameters', 'OD_VT_ATTACK': 'TAttackOrderParameters',
    'OD_VT_SHOOT': 'TShootOrderParameters', 'OD_VT_LOAD': 'TOrderLoadParameters',
}
for name, cls in classes.items():
    value = int(re.search(rf'#define {name}\s+(0x[0-9A-F]+)u', source).group(1), 16)
    col = pe.u32(value - 4)
    td = pe.u32(col + 12)
    mangled = pe.cstr(td + 8)
    assert mangled.split('@')[0] == f'.?AV{cls}', f'{name} {value:#x} is {mangled}'

# The token singleton constructor (0xB66DA0) names each field: push name; lea ecx,[esi+offset]; call 0x4E81C0.
names = {}
start, end = pe.va2off(0xB66DF7), pe.va2off(0xB670A0)
code = pe.d[start:end]
for m in re.finditer(rb'\x68(....)\x8d\x4e(.)\xe8|\x68(....)\x8d\x8e(....)\xe8', code, re.S):
    if m.group(1):
        names[m.group(2)[0]] = pe.cstr(struct.unpack('<I', m.group(1))[0])
    else:
        names[struct.unpack('<I', m.group(4))[0]] = pe.cstr(struct.unpack('<I', m.group(3))[0])
names[0x10] = pe.cstr(0x1947C80)
# Each mapped token's name in orders.h is the one the constructor gives that field.
mapped = re.findall(r'\{(0x[0-9A-F]+),OD_[A-Z_]+,"(\w+)"\}', source)
assert len(mapped) >= 24
for offset, name in mapped:
    o = int(offset, 16)
    assert names.get(o) == name, f'token +{o:#x} is {names.get(o)}, not {name}'
assert '#define OD_TOKEN_MOVE 0x18' in source and names[0x18] == 'Move'

# The road policy enum the fast-move test relies on: MayUseRoad 2, CannotUseRoad 1, MustUseRoad 0.
for at, name, value in ((0x1D85038, 'MayUseRoad', 2), (0x1D85040, 'CannotUseRoad', 1), (0x1D85048, 'MustUseRoad', 0)):
    assert pe.cstr(pe.u32(at)) == name and pe.u32(at + 4) == value, f'road policy {name}'

# The singleton global and the getter pattern (mov eax,[203AF20]; mov ecx,[eax+...]) the tokens are read through.
off = pe.va2off(0xB66DE9)
assert pe.d[off:off + 6] == bytes.fromhex('89 35 20 af 03 02')
print(f'orders: {len(guards)} fingerprints, {len(classes)} class vtables and {len(mapped)} order token names match')
