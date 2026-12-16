"""Dumps a .material.bin: every shader's pass / flags / stage / platform, its bgfx uniform table and
(Direct3D 11 builds) the disassembly, via Windows' d3dcompiler_47.

usage: python shaderdump.py <file.material.bin> [platform filter, default Direct3D_SM50]
"""
import ctypes, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from materialbin import MaterialBin

d3d = ctypes.WinDLL('d3dcompiler_47.dll')
d3d.D3DDisassemble.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint, ctypes.c_char_p, ctypes.POINTER(ctypes.c_void_p)]

def _blob_bytes(blob):
    vtbl = ctypes.cast(ctypes.cast(blob, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
    ptr = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(vtbl[3])(blob.value)
    n = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(vtbl[4])(blob.value)
    return ctypes.string_at(ptr, n)

def disassemble(dxbc):
    out = ctypes.c_void_p()
    if d3d.D3DDisassemble(dxbc, len(dxbc), 0, None, ctypes.byref(out)) != 0: return '(disassembly failed)'
    return _blob_bytes(out).decode('latin1').replace('\x00', '')

if __name__ == '__main__':
    m = MaterialBin(open(sys.argv[1], 'rb').read())
    plat = sys.argv[2] if len(sys.argv) > 2 else 'Direct3D_SM50'
    print('material', m.name, 'uniforms', m.uniforms)
    for s in m.shaders:
        if s.platform != plat: continue
        print('=' * 100)
        print(f'#{s.index} pass={s.pass_name} flags={s.flags} {s.stage} {s.platform} inputs={s.inputs}')
        for u in s.bgfx.uniforms:
            print(f'   uniform {u.name:40s} type={u.type_bits:#04x} count={u.count} reg={u.reg_index} regs={u.reg_count}')
        if s.platform.startswith('Direct3D_SM4') or s.platform.startswith('Direct3D_SM5'):
            print('\n'.join(l for l in disassemble(s.bgfx.code).splitlines() if not l.startswith('//') or 'cbuffer' in l or 'Name' in l or 'SV_' in l or 'TEXCOORD' in l or 'COLOR' in l or 'POSITION' in l))
