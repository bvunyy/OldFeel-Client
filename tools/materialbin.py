"""Reader / patcher for RenderDragon .material.bin files (format version 26, unencrypted), after the
layout in veka0/lazurite. Everything except shader blobs is kept byte for byte: patch() splices new
bgfx shader blobs into the original file.

    m = MaterialBin(open(path, 'rb').read())
    for s in m.shaders: s.pass_name, s.flags, s.stage, s.platform, s.bgfx (BgfxShader)
    new_bytes = m.patch({shader_index: new_bgfx_blob_bytes})
"""
import struct

MAGIC = 168942106


class Reader:
    def __init__(self, b, pos=0):
        self.b, self.p = b, pos
    def take(self, n):
        v = self.b[self.p:self.p + n]
        if len(v) != n: raise EOFError('ran off the end at %d' % self.p)
        self.p += n
        return v
    def u8(self): return self.take(1)[0]
    def u16(self): return struct.unpack('<H', self.take(2))[0]
    def u32(self): return struct.unpack('<I', self.take(4))[0]
    def u64(self): return struct.unpack('<Q', self.take(8))[0]
    def boolean(self): return self.u8() != 0
    def string(self):
        n = self.u32()
        if n > 1 << 20: raise ValueError('bad string length %d at %d' % (n, self.p - 4))
        return self.take(n).decode('utf-8')


class BgfxUniform:
    def __init__(self, r):
        self.name = r.take(r.u8()).decode()
        self.type_bits, self.count = r.u8(), r.u8()
        self.reg_index, self.reg_count = r.u16(), r.u16()


class BgfxShader:
    """bgfx shader binary: magic, hash, uniforms, bytecode (DXBC on Direct3D), attributes."""
    def __init__(self, blob):
        r = Reader(blob)
        self.magic = r.take(3).decode()
        self.version = r.u8()
        if self.magic not in ('VSH', 'FSH', 'CSH'): raise ValueError('not a bgfx shader')
        self.hash = r.u32()
        self.uniforms = [BgfxUniform(r) for _ in range(r.u16())]
        n = r.u32()
        self.code_offset = r.p
        self.code = r.take(n)
        self.tail = blob[r.p:]          # padding byte + attributes + size, kept as is
        self.head = blob[:self.code_offset - 4]

    def with_code(self, code):
        return self.head + struct.pack('<I', len(code)) + code + self.tail


class Shader:
    pass


class MaterialBin:
    def __init__(self, data):
        self.data = data
        self.shaders = []
        r = Reader(data)
        if r.u64() != MAGIC: raise ValueError('not a material.bin')
        if r.string() != 'RenderDragon.CompiledMaterialDefinition': raise ValueError('not a material.bin')
        self.version = r.u64()
        if self.version != 26: raise ValueError('unsupported material version %d' % self.version)
        enc = r.take(4)
        if enc != b'ENON': raise ValueError('encrypted material (%r)' % enc)
        start = r.p
        err = None
        for buffer_extra in (True, False):      # format 26.1+ has an extra u32 per buffer
            try:
                self.shaders = []
                self._read_rest(Reader(data, start), buffer_extra)
                return
            except Exception as e:
                err = err or e
        raise err

    def _read_rest(self, r, buffer_extra):
        self.name = r.string()
        if r.boolean(): self.parent = r.string()
        for _ in range(r.u8()):                       # buffers
            r.string(); r.u16(); r.u8(); r.u8(); r.boolean(); r.u8(); r.string(); r.u32(); r.u8()
            if buffer_extra: r.u32()
            if r.boolean(): r.u8()                    # sampler state
            if r.boolean(): r.string()                # default texture
            if r.boolean(): r.string()                # texture path
            if r.boolean(): r.string(); r.u32()       # custom type info
        self.uniforms = []
        for _ in range(r.u16()):
            name, t = r.string(), r.u16()
            if 2 <= t <= 4:
                r.u32()
                if r.boolean(): r.take({2: 16, 3: 36, 4: 64}[t])
            elif t != 5: raise ValueError('bad uniform type %d' % t)
            self.uniforms.append(name)
        for _ in range(r.u16()):                      # uniform overrides
            r.string(); r.string()
        self.passes = []
        for _ in range(r.u16()):
            pname = r.string()
            r.string()                                # supported platforms bit string
            r.string()                                # fallback pass
            if r.boolean(): r.u16()                   # default blend mode
            domain = {}
            for _ in range(r.u16()):
                k = r.string(); domain[k] = [r.string() for _ in range(r.u16())]
            r.u32()                                   # output binding signature
            self.passes.append((pname, domain))
            for _ in range(r.u16()):                  # variants
                supported = r.boolean()
                nflags, nshaders = r.u16(), r.u16()
                flags = {}
                for _ in range(nflags):
                    k = r.string(); flags[k] = r.string()
                for _ in range(nshaders):
                    s = Shader()
                    s.pass_name, s.flags, s.supported = pname, flags, supported
                    s.stage, s.platform = r.string(), r.string()
                    r.u8(); r.u8()
                    s.inputs = []
                    for _ in range(r.u16()):
                        iname, itype, sem_i, sem_s, per_inst = r.string(), r.u8(), r.u8(), r.u8(), r.boolean()
                        if r.boolean(): r.u8()
                        if r.boolean(): r.u8()
                        s.inputs.append(iname)
                    s.hash = r.u64()
                    s.blob_len_offset = r.p
                    n = r.u32()
                    s.blob = r.take(n)
                    s.bgfx = BgfxShader(s.blob)
                    s.index = len(self.shaders)
                    self.shaders.append(s)
        if r.u64() != MAGIC: raise ValueError('end magic missing')
        if r.p != len(r.b): raise ValueError('trailing bytes')

    def patch(self, new_blobs, new_hashes=None):
        """new_blobs: {shader index: bgfx blob bytes}; new_hashes: {shader index: u64}. Returns the new file."""
        new_hashes = new_hashes or {}
        out, pos = [], 0
        for s in self.shaders:
            if s.index in new_blobs:
                if s.index in new_hashes:
                    out.append(self.data[pos:s.blob_len_offset - 8])
                    out.append(struct.pack('<Q', new_hashes[s.index] & 0xFFFFFFFFFFFFFFFF))
                else:
                    out.append(self.data[pos:s.blob_len_offset])
                b = new_blobs[s.index]
                out.append(struct.pack('<I', len(b)) + b)
                pos = s.blob_len_offset + 4 + len(s.blob)
        out.append(self.data[pos:])
        return b''.join(out)


if __name__ == '__main__':
    import sys, os, collections
    root = sys.argv[1]
    ok = bad = 0
    for f in sorted(os.listdir(root)):
        if not f.endswith('.material.bin'): continue
        data = open(os.path.join(root, f), 'rb').read()
        try:
            m = MaterialBin(data)
            assert m.patch({}) == data
            plat = collections.Counter(s.platform for s in m.shaders)
            if len(sys.argv) > 2 and f.startswith(sys.argv[2]):
                print(f, len(m.shaders), 'shaders', dict(plat), 'passes', [p for p, _ in m.passes])
            ok += 1
        except Exception as e:
            bad += 1
            print('FAIL', f, e)
    print(ok, 'parsed and round-tripped,', bad, 'failed')
