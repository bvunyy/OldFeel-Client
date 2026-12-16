"""Test helper: makes fake game Content folders that stand in for other game versions, from the
installed game's materials (kept on this PC only).

    python fake_versions.py <out root> [game Content folder]

  recode   every Direct3D shader's bytecode changed (container checksum bytes), interface the same:
           the client must take all of it, with the same result as on the real game
  shifted  RenderChunk Opaque fragment shaders: FogColor moved to another offset: those variants
           (and their vertex shaders) keep the game's own, the rest take ours
  sky      LegacyCubemap fragment shaders gained a constant where our FogColor goes: all keep the game's
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from materialbin import MaterialBin

MATS = ('Sky', 'SunMoon', 'Stars', 'Clouds', 'RenderChunk', 'LegacyCubemap')

def table(unis):
    out = struct.pack('<H', len(unis))
    for name, t, num, reg, cnt in unis:
        nb = name.encode()
        out += struct.pack('<B', len(nb)) + nb + struct.pack('<BBHH', t, num, reg, cnt)
    return out

def blob(bg, unis=None, code=None):
    head = bg.head if unis is None else bg.head[:8] + table(unis)
    code = bg.code if code is None else code
    return head + struct.pack('<I', len(code)) + code + bg.tail

def rows(bg):
    return [(u.name, u.type_bits, u.count, u.reg_index, u.reg_count) for u in bg.uniforms]

def d3d(s):
    return s.platform.startswith('Direct3D_') and s.stage in ('Vertex', 'Fragment')

def make(root, game, case, change):
    dst = os.path.join(root, case, 'data', 'renderer', 'materials')
    os.makedirs(dst, exist_ok=True)
    for m in MATS:
        data = open(os.path.join(game, 'data', 'renderer', 'materials', m + '.material.bin'), 'rb').read()
        mb = MaterialBin(data)
        blobs = {}
        for s in mb.shaders:
            if d3d(s):
                b = change(m, s)
                if b is not None: blobs[s.index] = b
        out = mb.patch(blobs, {}) if blobs else data
        MaterialBin(out)
        open(os.path.join(dst, m + '.material.bin'), 'wb').write(out)
    print(case, 'ok')

def recode(m, s):
    c = bytearray(s.bgfx.code)
    c[4] ^= 0xFF                      # DXBC checksum: different bytes, same shader
    return blob(s.bgfx, code=bytes(c))

def shifted(m, s):
    if m != 'RenderChunk' or s.pass_name != 'Opaque' or s.stage != 'Fragment': return None
    u = [(n, t, k, reg + 16 if n == 'FogColor' else reg, c) for n, t, k, reg, c in rows(s.bgfx)]
    return blob(s.bgfx, unis=u)

def sky(m, s):
    if m != 'LegacyCubemap' or s.stage != 'Fragment': return None
    u = rows(s.bgfx)
    end = max([reg + 16 * max(c, 1) for n, t, k, reg, c in u if (t & 0x0F) in (2, 3, 4)] or [0])
    return blob(s.bgfx, unis=u + [('NewThing', 0x12, 0, end, 1)])

if __name__ == '__main__':
    root = sys.argv[1]
    game = sys.argv[2] if len(sys.argv) > 2 else r'C:\XboxGames\Minecraft for Windows_1\Content'
    for case, f in (('recode', recode), ('shifted', shifted), ('sky', sky)):
        make(root, game, case, f)
