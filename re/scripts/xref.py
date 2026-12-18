"""Quick cross-references in a PE x64 exe without Ghidra.

    python xref.py <exe> ptr <va>...      8-byte pointers to these addresses (in any section)
    python xref.py <exe> code <va>...     rip-relative code references (lea/mov/cmp [rip+disp32]) -> function
    python xref.py <exe> calls <va>...    direct call/jmp rel32 to these addresses -> function
    python xref.py <exe> str <text>...    where these ASCII strings are (VA)
Function starts come from .pdata (chained unwind fragments are followed to their primary entry).
"""
import struct, sys, bisect

def load(path):
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    nsec = struct.unpack_from('<H', d, pe + 6)[0]
    opt = struct.unpack_from('<H', d, pe + 20)[0]
    base = struct.unpack_from('<Q', d, pe + 24 + 24)[0]
    secs = []
    for i in range(nsec):
        o = pe + 24 + opt + i * 40
        name = d[o:o + 8].rstrip(b'\0').decode()
        vs, va, rs, ro = struct.unpack_from('<IIII', d, o + 8)
        secs.append((name, va, vs, ro, rs))
    return d, base, secs

class PE:
    def __init__(self, path):
        self.d, self.base, self.secs = load(path)
        self.sec = {s[0]: s for s in self.secs}
        self._pdata()

    def off(self, va):
        rva = va - self.base
        for name, sva, vs, ro, rs in self.secs:
            if sva <= rva < sva + max(vs, rs): return rva - sva + ro
        return None

    def va(self, sec, off_in_sec):
        name, sva, vs, ro, rs = self.sec[sec]
        return self.base + sva + off_in_sec

    def _pdata(self):
        name, sva, vs, ro, rs = self.sec['.pdata']
        n = vs // 12
        ent = [struct.unpack_from('<III', self.d, ro + i * 12) for i in range(n)]
        ent.sort()
        self.pb = [e[0] for e in ent]
        self.pe = ent

    def func(self, va):
        rva = va - self.base
        i = bisect.bisect_right(self.pb, rva) - 1
        if i < 0: return None
        b, e, u = self.pe[i]
        if not (b <= rva < e): return None
        # follow chained unwind info (UNW_FLAG_CHAININFO = 4) back to the primary function
        for _ in range(8):
            uo = self.off(self.base + (u & ~1))
            if uo is None: break
            flags = self.d[uo] >> 3
            if not flags & 4: break
            cnt = self.d[uo + 2]
            co = uo + 4 + ((cnt + 1) & ~1) * 2
            b, e, u = struct.unpack_from('<III', self.d, co)
        return self.base + b

def main():
    exe, mode, args = sys.argv[1], sys.argv[2], sys.argv[3:]
    p = PE(exe)
    if mode == 'str':
        for s in args:
            pat = s.encode(); i = p.d.find(pat)
            while i >= 0:
                for name, sva, vs, ro, rs in p.secs:
                    if ro <= i < ro + rs: print(f'{s!r} at 0x{p.base + sva + i - ro:x} ({name})')
                i = p.d.find(pat, i + 1)
        return
    targets = {int(a, 16) for a in args}
    if mode == 'ptr':
        for t in targets:
            pat = struct.pack('<Q', t); i = p.d.find(pat)
            while i >= 0:
                for name, sva, vs, ro, rs in p.secs:
                    if ro <= i < ro + rs: print(f'ptr to 0x{t:x} at 0x{p.base + sva + i - ro:x} ({name})')
                i = p.d.find(pat, i + 1)
        return
    name, sva, vs, ro, rs = p.sec['.text']
    text = p.d[ro:ro + rs]
    tva = p.base + sva
    import array
    hits = []
    if mode == 'code':
        for i in range(2, len(text) - 4):
            m = text[i - 1]
            if (m & 0xC7) != 0x05: continue            # modrm: [rip+disp32]
            disp = struct.unpack_from('<i', text, i)[0]
            t = tva + i + 4 + disp
            if t in targets:
                op = text[i - 2]
                if op in (0x8D, 0x8B, 0x89, 0x3B, 0x39, 0x83, 0x80, 0xC7, 0x0F, 0x10, 0x11, 0x28, 0x29, 0xFF):
                    hits.append((tva + i - 3, t))
    elif mode == 'calls':
        for i in range(len(text) - 5):
            if text[i] not in (0xE8, 0xE9): continue
            disp = struct.unpack_from('<i', text, i + 1)[0]
            t = tva + i + 5 + disp
            if t in targets: hits.append((tva + i, t))
    for at, t in hits:
        f = p.func(at)
        print(f'ref to 0x{t:x} at 0x{at:x} -> function {("0x%x" % f) if f else "?"}')

if __name__ == '__main__':
    main()
