"""Check the aircraft markers against the unmodified game: fingerprints, class vtables, and, when the unicorn emulator
is installed, the ballistics and the drop prediction against the game's own machine code run over simulated bomb runs."""
import re
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 're'))
from pe import PE, EXE

pe = PE(EXE)
root = Path(__file__).resolve().parents[1]
source = (root / 'src/aircraft.h').read_text()
guards = re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+|\d+),(0x[0-9A-F]+)u\}', source)
assert len(guards) >= 18
guards += re.findall(r'\{(0x[0-9A-F]+),(0x[0-9A-F]+|\d+),(0x[0-9A-F]+)u\}', (root / 'src/contacts.h').read_text())
for address, length, expected in guards:
    at, n = int(address, 16), int(length, 0)
    value = 2166136261
    for byte in pe.d[pe.va2off(at):pe.va2off(at) + n]:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    assert value == int(expected, 16), f'fingerprint differs at {at:#x}'
for vt, cls in ((0x19BA120, 'TMouvementHandlerAirplane'), (0x19BE148, 'TTargetAirplane'), (0x19BEAC0, 'TTurretBombardier'),
                (0x19BA3FC, 'TMouvementHandlerHelicopter'), (0x19BE2B0, 'TTargetHelico')):
    assert f'{vt:08X}u' in source + (root / 'src/artillery.h').read_text(), cls
    assert pe.cstr(pe.u32(pe.u32(vt - 4) + 12) + 8).startswith(f'.?AV{cls}@'), cls
# The projectile type switch sends type 4 to the falling-bomb solution, and the drop test uses the constants copied here.
assert pe.u32(0xC2BE4C + 4 * 4) == 0xC2BD5F
number = lambda name: float(re.search(rf'#define {name}\s+([\d.]+)f', source)[1])
assert struct.unpack('<f', struct.pack('<I', pe.u32(0x19BA9EC)))[0] == number('AIR_DROP_RADIUS')
assert struct.unpack_from('<f', pe.d, pe.va2off(0xD8A016 + 4))[0] == -number('AIR_GRAVITY')
assert struct.unpack_from('<f', pe.d, pe.va2off(0xD8A003 + 4))[0] == number('AIR_FALL_MAX_S')
assert pe.cstr(pe.u32(pe.u32(0x19B7044 - 4) + 12) + 8).startswith('.?AVTReverseScannerWithIdentification@')
assert pe.d[pe.va2off(0xA7FD40):][:12] == bytes.fromhex('68 b8 00 00 00 6a 00 68 00 77 99 01')   # key +B8, its name
assert pe.cstr(0x1997700) == 'ScannerControllerName'
print(f'aircraft: {len(guards)} fingerprints, 6 class vtables and the drop test\'s constants match')

try:
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
    from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_EAX, UC_X86_REG_ESP, UC_X86_REG_EIP
except ImportError:
    print('aircraft: unicorn is not installed; the game\'s own drop test was not run (pip install unicorn)')
    sys.exit()

uc = Uc(UC_ARCH_X86, UC_MODE_32)
uc.mem_map(0x400000, 0x1E70000)
for name, va, vsize, offset, size in pe.secs:
    uc.mem_write(va, pe.d[offset:offset + min(size, 0x400000 + 0x1E70000 - va)])
HEAP, STACK, STOP = 0x30000000, 0x40000000, 0x50000000
uc.mem_map(HEAP, 0x10000); uc.mem_map(STACK, 0x20000); uc.mem_map(STOP, 0x1000); uc.mem_map(0, 0x1000)   # fs:[0], the exception chain
f32 = lambda *v: struct.pack(f'<{len(v)}f', *v)
u32 = lambda *v: struct.pack(f'<{len(v)}I', *v)

def call(at, args, ecx=0):
    sp = STACK + 0x18000
    uc.mem_write(sp, u32(STOP) + args)
    uc.reg_write(UC_X86_REG_ESP, sp); uc.reg_write(UC_X86_REG_ECX, ecx)
    uc.emu_start(at, STOP, count=2000000)
    assert uc.reg_read(UC_X86_REG_EIP) == STOP, f'{at:#x} did not return'
    return uc.reg_read(UC_X86_REG_EAX)

def ours(lines):
    out = subprocess.run([str(root / 'build/test-aircraft'), 'solve'], input='\n'.join(lines), text=True,
                         capture_output=True, check=True).stdout.split('\n')
    return [tuple(map(float, l.split())) for l in out if l]

# 1. The fall: 0xF271B0(&time, &{range, height}, &{vh, vz}, drag, gravity, dz, limit).
cases = [(drag, vh, vz, dz) for drag in (.15, .2, .3, .45) for vh in (31200., 39000., 52000.)
         for vz in (-6000., -500., 0., 4000.) for dz in (-8000., -26000., -39000., -52000., -78000.)]
worst = [0, 0]
for (drag, vh, vz, dz), (fall, reach) in zip(cases, ours('fall %r %r %r %r' % c for c in cases)):
    uc.mem_write(HEAP, f32(-1, 0, 0, vh, vz))
    solved = call(0xF271B0, u32(HEAP, HEAP + 4, HEAP + 12) + f32(drag, -3000, dz, 20)) & 0xFF
    time, distance = struct.unpack('<2f', uc.mem_read(HEAP, 8))
    assert bool(solved) == (fall > 0), (drag, vh, vz, dz, time, fall)
    if solved:
        worst = [max(worst[0], abs(time - fall)), max(worst[1], abs(distance - reach))]
assert worst[0] < .02 and worst[1] < 600, worst     # the game stops at ten halvings and interpolates

# 2. The drop: its whole test 0xD89DD0, once per tick over straight runs, against what we said beforehand.
T, W, S, MOUNT, AMMO, UNIT, POS, KEYS, SPAN, TABLE, VT, CLOCK = (HEAP + 0x400 * i for i in range(1, 13))
# Calls that need the rest of the game: the target object (0xB00690) and the position module's view(out, 0).
uc.mem_write(0xB00690, b'\xb8' + u32(HEAP) + b'\xc3')
uc.mem_write(VT + 0x100, b'\x8b\x44\x24\x04\xc7\x00' + u32(SPAN) + b'\xc7\x40\x04' + u32(8) + b'\xc2\x08\x00')
# The clock is replaced in place: fld dword [CLOCK]; ret. The class accessors 0x4DC2C0 and 0x629650 run as they are.
uc.mem_write(0xBB04D0, b'\xd9\x05' + u32(CLOCK) + b'\xc3')
uc.mem_write(0x201E6A0, u32(KEYS)); uc.mem_write(KEYS + 0xAC, u32(3)); uc.mem_write(0x2026F10 + 12, u32(TABLE))
uc.mem_write(TABLE, u32(VT)); uc.mem_write(VT + 0x3C, u32(VT + 0x100)); uc.mem_write(SPAN + 4 * 2, u32(POS))
uc.mem_write(UNIT + 0x20, u32(2)); uc.mem_write(W + 0x14, u32(MOUNT)); uc.mem_write(W + 0x6C, u32(S)); uc.mem_write(MOUNT + 0xC, u32(AMMO))
uc.mem_write(T + 0x80, u32(W)); uc.mem_write(T + 0xB8, u32(UNIT)); uc.mem_write(T + 0x120, u32(9)); uc.mem_write(T + 0x1F0, f32(-100))
runs = []
for bombs, per, interval in ((1, 1, .2), (4, 1, .2), (12, 2, .2), (18, 1, .2), (28, 4, .2)):
    for speed, height in ((31200., 39000.), (52000., 52000.), (39000., 26000.)):
        for start in (300000., 417000.): runs.append((bombs, per, interval, speed, height, start, .2))
said = ours('run %d %d %r %r %r %r %r' % r for r in runs)
worst = 0
for (bombs, per, interval, speed, height, start, drag), (drop, hit) in zip(runs, said):
    uc.mem_write(AMMO + 0x5C, f32(interval)); uc.mem_write(AMMO + 0xC0, f32(drag))
    uc.mem_write(AMMO + 0xD8, u32(per)); uc.mem_write(AMMO + 0xDC, u32(bombs))
    uc.mem_write(S, u32(0, 0, bombs, 0, 1, bombs)); uc.mem_write(S + 0x28, u32(0))
    uc.mem_write(T + 0xC0, f32(0, 0, 1000))
    dx, dy = .6, .8
    tick = 0
    while True:
        assert tick < 200, 'the game never dropped'
        x = start - speed * .2 * tick
        uc.mem_write(POS + 0x30, f32(-x * dx, -x * dy, 1000 + height, speed * dx, speed * dy, 0))
        uc.mem_write(CLOCK, f32(tick * .2))
        if call(0xD89DD0, f32(0), T) & 0xFF: break
        tick += 1
    worst = max(worst, abs(tick * .2 - drop))
assert worst <= .4, f'the drop was foretold {worst:.2f} s off'
print(f'aircraft: {len(cases)} falls and {len(runs)} bomb runs agree with the game\'s own code (drop within {worst:.2f} s)')
