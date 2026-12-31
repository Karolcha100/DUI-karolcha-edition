"""Run the game's own obstacle walk (0xAEDCB0) over made-up stretches and ground, and compare what it finds along each ray
with src/los_fan.h, which answers the same for the sight fan. Needs the unicorn emulator; without it only says so."""
import ctypes
import random
import struct
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root.parent / 're'))
from pe import PE, EXE

try:
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_FPCW, UC_X86_REG_MXCSR
except ImportError:
    print("fan: unicorn is not installed; the game's own obstacle walk was not run (pip install unicorn)")
    sys.exit()

import re
STEPS, KINDS = int(re.search(r"LOS_FAN_STEPS\s+(\d+)", (root / "src/los_fan.h").read_text())[1]), 6
source = '''
typedef unsigned int u32; typedef unsigned char u8;
static float wg_sqrt(float v) { return __builtin_sqrtf(v); }
#include "../src/los_fan.h"
u32 fan_runs(const los_fan_zone *z, u32 n, const float *profile, float spacing, const los_fan_kind *kind, float eye, int relief,
             float distance, float at, los_fan_run *run)
{
    los_fan_ray r = {z,n,profile,spacing,spacing,kind,eye,0,0,relief};
    return los_fan_runs(&r,distance,at,run);
}
'''
(root / 'build').mkdir(exist_ok=True)
(root / 'build/check-fan.c').write_text(source)
subprocess.run(['clang', '-O2', '-shared', '-fPIC', '-fno-math-errno', '-Wall', '-Wno-unused-function', '-DLOS_FAN_RULES_ONLY',
                'build/check-fan.c', '-o', 'build/check-fan.so'], cwd=root, check=True)
lib = ctypes.CDLL(str(root / 'build/check-fan.so'))
class Zone(ctypes.Structure): _fields_ = [('end', ctypes.c_float), ('kind', ctypes.c_uint32)]
class Kind(ctypes.Structure): _fields_ = [('type', ctypes.c_uint32), ('height', ctypes.c_float), ('cost', ctypes.c_float), ('hard', ctypes.c_uint8), ('costs', ctypes.c_uint8)]
class Run(ctypes.Structure): _fields_ = [('length', ctypes.c_float), ('kind', ctypes.c_uint32)]
F = ctypes.c_float

pe = PE(EXE)
f32 = lambda *v: struct.pack(f'<{len(v)}f', *v)
u32 = lambda *v: struct.pack(f'<{len(v)}I', *v)
OBJ, STACK, STOP, HEAP = 0x30000000, 0x40000000, 0x50000000, 0x31000000
uc = Uc(UC_ARCH_X86, UC_MODE_32)
uc.mem_map(0x400000, 0x1E70000)
for name, va, vsize, offset, size in pe.secs:
    uc.mem_write(va, pe.d[offset:offset + min(size, 0x400000 + 0x1E70000 - va)])
for base, size in ((OBJ, 0x10000), (STACK, 0x40000), (STOP, 0x1000), (HEAP, 0x100000), (0, 0x1000)):
    uc.mem_map(base, size)
uc.reg_write(UC_X86_REG_FPCW, 0x27F); uc.reg_write(UC_X86_REG_MXCSR, 0x1F80)

# The zone map with its line query, the terrain object with its heights, a descriptor per type: only what the walk uses.
ZONES, TERRAIN, TYPES, WORLD, LINE, HEIGHTS = (OBJ + 0x1000 * i for i in range(1, 7))
KIND = OBJ + 0x8000
uc.mem_write(ZONES, u32(ZONES + 0x100)); uc.mem_write(ZONES + 0x100 + 8, u32(LINE))
uc.mem_write(TERRAIN, u32(TERRAIN + 0x100)); uc.mem_write(TERRAIN + 0x100 + 0x58, u32(HEIGHTS))
uc.mem_write(WORLD + 0x1C, u32(WORLD + 0x40)); uc.mem_write(WORLD + 0x40 + 0x2C, u32(TERRAIN))
uc.mem_write(0x2026E74, u32(ZONES)); uc.mem_write(0x2026174, u32(TYPES)); uc.mem_write(0x201D318, u32(WORLD))
HEIGHT = [0, 0, 700.0, 1500.0, 2600.0, 0.0]
for k in range(KINDS): uc.mem_write(KIND + 0x80 * k + 0x48, f32(HEIGHT[k]))
state = {}
heap = [HEAP]

def back(sp, drop, eax=None):
    uc.reg_write(UC_X86_REG_EIP, struct.unpack('<I', uc.mem_read(sp, 4))[0])
    uc.reg_write(UC_X86_REG_ESP, sp + 4 + drop)
    if eax is not None: uc.reg_write(UC_X86_REG_EAX, eax)

def ground(x):
    p, s = state['profile'], state['spacing']
    i = int(x / s)
    return p[STEPS] if i >= STEPS else p[i] + (p[i + 1] - p[i]) * (x / s - i)

def on_code(uc, address, size, _):
    sp = uc.reg_read(UC_X86_REG_ESP)
    args = lambda n: struct.unpack(f'<{n}I', uc.mem_read(sp + 4, 4 * n))
    if address == LINE:                       # (scratch, ray, mask, circles): where each stretch ends, as a share of the ray
        scratch, ray, mask, circles = args(4)
        length = struct.unpack('<f', uc.mem_read(ray + 0x14, 4))[0]
        rows, out = [], b''
        for end, kind in state['zones']:
            rows.append((min(end / length, 1.0), kind))
            if end >= length: break
        data = HEAP
        uc.mem_write(data, b''.join(f32(t) + u32(k) for t, k in rows))
        uc.mem_write(scratch + 0x80, u32(1024)); uc.mem_write(scratch + 0x88, u32(data, len(rows)))
        back(sp, 0x10)
    elif address == HEIGHTS:                  # (span of XYZ, 0)
        _, data, n = struct.unpack('<3I', uc.mem_read(args(1)[0], 12))
        for i in range(n):
            x = struct.unpack('<f', uc.mem_read(data + 12 * i, 4))[0]
            uc.mem_write(data + 12 * i + 8, f32(ground(x)))
        back(sp, 8)
    elif address == 0xAB06F0: back(sp, 4, KIND + 0x80 * args(1)[0])
    elif address == 0x6B2930:                 # world XY to the terrain's own: the same here
        to, source = args(2)
        uc.mem_write(to, bytes(uc.mem_read(source, 16))); back(sp, 8, to)

for a in (LINE, HEIGHTS, 0xAB06F0, 0x6B2930): uc.hook_add(UC_HOOK_CODE, on_code, begin=a, end=a)

def walk(eye, distance, z, relief):
    scratch, runs, start, to = STACK + 0x100, STACK + 0x800, STACK + 0xC00, STACK + 0xC20
    uc.mem_write(scratch, bytes(0x300)); uc.mem_write(runs, bytes(0x400))
    uc.mem_write(runs + 0x80, u32(0x60)); uc.mem_write(runs + 0x88, u32(HEAP + 0x40000))
    uc.mem_write(start, f32(0, 0, eye)); uc.mem_write(to, f32(distance, 0, z))
    sp = STACK + 0x38000
    uc.mem_write(sp, u32(STOP, scratch, start, to, runs, relief, 1, 0, 2, 0, 0))
    uc.reg_write(UC_X86_REG_ESP, sp)
    uc.emu_start(0xAEDCB0, STOP, count=2000000)
    assert uc.reg_read(UC_X86_REG_EIP) == STOP
    data, n = struct.unpack('<2I', uc.mem_read(runs + 0x88, 8))
    return [struct.unpack('<fI', uc.mem_read(data + 8 * i, 8)) for i in range(n)]

def merged(runs):
    out = []
    for length, kind in runs:
        if length < 2.5: continue             # rounding leaves crumbs on either side
        if out and out[-1][1] == kind: out[-1][0] += length
        else: out.append([length, kind])
    return out

rng = random.Random(1)
rays = different = 0
worst = 0.0
for world in range(60):
    spacing = 260000 / STEPS
    state['spacing'] = spacing
    z, profile = 20000.0, []
    for i in range(STEPS + 1): profile.append(z); z += rng.uniform(-1, 1) * rng.choice((60, 300, 900))
    state['profile'] = profile
    zones, at = [], 0.0
    while at < 260000:
        at += rng.choice((rng.uniform(200, 4000), rng.uniform(3000, 90000)))
        zones.append((at, rng.choice((0, 0, 0, 1, 2, 3, 4, 5))))
    state['zones'] = zones
    zs = (Zone * len(zones))(*zones)
    pr = (F * (STEPS + 1))(*profile)
    ks = (Kind * KINDS)(*[Kind(k, HEIGHT[k], 0, 0, 0) for k in range(KINDS)])
    eye = profile[0] + rng.choice((520, 520, 2000, 9000))
    for _ in range(40):
        distance = rng.choice((rng.uniform(300, 60000), rng.uniform(40000, 259000)))
        top, relief = ground(distance) + 520, rng.random() > .1
        theirs = walk(eye, distance, top, relief)
        out = (Run * 160)()
        n = lib.fan_runs(zs, len(zones), pr, F(spacing), ks, F(eye), relief, F(distance), F(top), out)
        # the walk measures along the ray, the fan on the map
        k3 = (1 + ((top - eye) / distance) ** 2) ** .5 if relief else 1
        a, b = merged(theirs), merged([(out[i].length * k3, out[i].kind) for i in range(n)])
        rays += 1
        if [k for _, k in a] != [k for _, k in b]:
            different += 1
            if different < 4: print('ray', world, round(distance), relief, '\n game', [(round(x), k) for x, k in a], '\n fan ', [(round(x), k) for x, k in b])
        else: worst = max([worst] + [abs(x[0] - y[0]) for x, y in zip(a, b)])
assert different == 0 and worst < 30, (different, worst)
print(f"fan: {rays} rays through the game's own obstacle walk give the fan's stretches, lengths within {worst:.1f} units")
