"""Minimal PE32 helper for WarGame3.exe: VA<->file mapping, MSVC RTTI lookup, xref search."""
import struct, re, sys, os

class PE:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        d = self.d
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        nsec = struct.unpack_from('<H', d, pe + 6)[0]
        optsz = struct.unpack_from('<H', d, pe + 20)[0]
        self.base = struct.unpack_from('<I', d, pe + 24 + 28)[0]
        self.secs = []
        o = pe + 24 + optsz
        for i in range(nsec):
            name = d[o:o+8].rstrip(b'\0').decode()
            vsz, va, rsz, roff = struct.unpack_from('<IIII', d, o + 8)
            self.secs.append((name, self.base + va, vsz, roff, rsz))
            o += 40

    def sec(self, name):
        return next(s for s in self.secs if s[0] == name)

    def off2va(self, off):
        for n, va, vsz, roff, rsz in self.secs:
            if roff <= off < roff + rsz:
                return va + off - roff
    def va2off(self, va):
        for n, sva, vsz, roff, rsz in self.secs:
            if sva <= va < sva + rsz:
                return roff + va - sva
    def u32(self, va):
        return struct.unpack_from('<I', self.d, self.va2off(va))[0]
    def cstr(self, va):
        o = self.va2off(va); e = self.d.index(b'\0', o)
        return self.d[o:e].decode('latin1')

    def find_all(self, needle):
        return [m.start() for m in re.finditer(re.escape(needle), self.d)]

    def refs(self, va, section=None):
        """File offsets of 4-byte little-endian occurrences of va (optionally limited to a section)."""
        offs = self.find_all(struct.pack('<I', va))
        if section:
            n, sva, vsz, roff, rsz = self.sec(section)
            offs = [o for o in offs if roff <= o < roff + rsz]
        return offs

    def type_descriptor(self, mangled):
        offs = self.find_all(mangled.encode() + b'\0')
        return [self.off2va(o) - 8 for o in offs]

    def vtables(self, mangled):
        """Return [(vtable_va, col_va, offset)] for the class's complete object locators."""
        out = []
        for td in self.type_descriptor(mangled):
            for o in self.refs(td, '.rdata'):
                col = self.off2va(o) - 12
                sig, off, cdoff = struct.unpack_from('<III', self.d, o - 12)
                if sig != 0: continue
                for r in self.refs(col, '.rdata'):
                    out.append((self.off2va(r) + 4, col, off))
        return out

    def vtable_entries(self, vt, maxn=200):
        tlo = self.sec('.text')[1]; thi = tlo + self.sec('.text')[2]
        ents = []
        for i in range(maxn):
            v = self.u32(vt + 4 * i)
            if not (tlo <= v < thi): break
            ents.append(v)
        return ents

EXE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Wargame Red Dragon', 'WarGame3.exe')

if __name__ == '__main__':
    pe = PE(EXE)
    cmd = sys.argv[1]
    if cmd == 'vt':
        for name in sys.argv[2:]:
            for vt, col, off in pe.vtables(name):
                ents = pe.vtable_entries(vt)
                print(f'{name} vtable {vt:#x} (this-offset {off}) {len(ents)} entries')
                for i, e in enumerate(ents):
                    print(f'  [{i:3}] +{4*i:#05x} {e:#x}')
    elif cmd == 'str':
        for s in sys.argv[2:]:
            for o in pe.find_all(s.encode() + b'\0'):
                va = pe.off2va(o)
                xr = [pe.off2va(r) for r in pe.refs(va, '.text')]
                print(f'{s!r} @ {va:#x}  code refs: {", ".join(f"{x:#x}" for x in xr[:20])}')
    elif cmd == 'xref':
        for a in sys.argv[2:]:
            va = int(a, 16)
            print(a, [f'{pe.off2va(r):#x}' for r in pe.refs(va)][:40])

def call_refs(pe, targets):
    """{target: [(va, 'call'|'jmp')]} for E8/E9 rel32 in .text (byte scan, may include false positives)."""
    n, sva, vsz, roff, rsz = pe.sec('.text')
    d = pe.d; targets = set(targets); out = {t: [] for t in targets}
    for m in re.finditer(rb'[\xe8\xe9]', d[roff:roff + rsz]):
        i = m.start()
        rel = int.from_bytes(d[roff + i + 1:roff + i + 5], 'little', signed=True)
        dest = sva + i + 5 + rel
        if dest in targets:
            out[dest].append((sva + i, 'call' if d[roff + i] == 0xE8 else 'jmp'))
    return out
