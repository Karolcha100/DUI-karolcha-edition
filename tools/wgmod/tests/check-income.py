"""Validate the purchase-counter call sites and owning text ABI against build 131544."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 're'))
from pe import PE, EXE, call_refs

pe = PE(EXE)
source = (Path(__file__).resolve().parents[1] / 'src/income.h').read_text()
guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+),(0x[0-9A-F]+)u\}', source)
assert len(guards) >= 17
for address, length, expected in guards:
    at, n, expected = int(address, 16), int(length, 16), int(expected, 16)
    off = pe.va2off(at)
    value = 2166136261
    for byte in pe.d[off:off + n]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    assert value == expected, f'fingerprint differs at {at:#x}'

calls = re.search(r'g_income_calls\[\] = \{([^}]+)\}', source).group(1)
calls = [int(at, 16) for at in re.findall(r'0x[0-9A-F]+', calls)]
native_calls = [at for at, kind in call_refs(pe, [0x1184CB0])[0x1184CB0]
                if kind == 'call' and 0x11DFC50 <= at < 0x11E003D]
assert calls == native_calls == [0x11DFE58, 0x11DFF7F, 0x11DFFD4]
assert pe.u32(0x19FC974) == 0x1187910  # destructor: releases both inputs, frees 0x44
assert pe.u32(0x19FC978) == 0x1174410  # formatter: +8 format, +1C first argument
assert pe.u32(0x197EB2C + 12) == 0x928F00  # retained lstring format
assert pe.u32(0x19FC95C + 12) == 0xBC9BC0  # retained narrow string parameter

print(f'income: {len(guards)} fingerprints, three formatting calls and owning text ABI match')
