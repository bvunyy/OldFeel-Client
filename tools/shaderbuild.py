"""Builds replacement .material.bin files: compiles one HLSL source per material for every Direct3D
build in the original (SM4.0 / SM5.0 with d3dcompiler_47, SM6.0 / SM6.5 with the Windows SDK's dxc
+ dxil.dll signing) and splices the bytecode into a copy of the game's file, keeping its binding
tables. The HLSL must keep the original constant-buffer layout and input / output signature.

Defines per variant: VERTEX or FRAGMENT, PASS_<pass name>, FLAG_<flag>_<value> for every flag,
INSTANCING when Instancing=On, SM4 on the 4.0 build.

    python shaderbuild.py <game materials dir> <out dir> <Material> <source.hlsl> [...]
"""
import ctypes, glob, os, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from materialbin import MaterialBin

PROFILE = {'Direct3D_SM40': '4_0', 'Direct3D_SM50': '5_0', 'Direct3D_SM60': '6_0', 'Direct3D_SM65': '6_5'}

d3d = ctypes.WinDLL('d3dcompiler_47.dll')

class D3D_SHADER_MACRO(ctypes.Structure):
    _fields_ = [('Name', ctypes.c_char_p), ('Definition', ctypes.c_char_p)]

d3d.D3DCompile.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.POINTER(D3D_SHADER_MACRO), ctypes.c_void_p,
                           ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint, ctypes.c_uint, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(ctypes.c_void_p)]

def _blob(b):
    vtbl = ctypes.cast(ctypes.cast(b, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
    p = ctypes.WINFUNCTYPE(ctypes.c_void_p, ctypes.c_void_p)(vtbl[3])(b.value)
    n = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(vtbl[4])(b.value)
    return ctypes.string_at(p, n)

def compile_dxbc(src, profile, defines, name):
    macros = (D3D_SHADER_MACRO * (len(defines) + 1))(*[D3D_SHADER_MACRO(k.encode(), v.encode()) for k, v in defines.items()], D3D_SHADER_MACRO(None, None))
    code, err = ctypes.c_void_p(), ctypes.c_void_p()
    data = src.encode()
    D3DCOMPILE_OPTIMIZATION_LEVEL3 = 1 << 15
    hr = d3d.D3DCompile(data, len(data), name.encode(), macros, ctypes.c_void_p(1), b'main', profile.encode(), D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                        ctypes.byref(code), ctypes.byref(err))
    if hr != 0:
        raise RuntimeError(f'{name} {profile}: ' + (_blob(err).decode(errors='replace') if err.value else hex(hr & 0xFFFFFFFF)))
    return _blob(code)

def find_dxc():
    hits = sorted(glob.glob(r'C:\Program Files (x86)\Windows Kits\10\bin\10.*\x64\dxc.exe'))
    if not hits: raise RuntimeError('dxc.exe not found (Windows SDK)')
    return hits[-1]

def compile_dxil(src, profile, defines, name, src_path):
    with tempfile.TemporaryDirectory() as td:
        out = os.path.join(td, 'out.bin')
        args = [find_dxc(), '-T', profile, '-E', 'main', '-O3', '-Fo', out, src_path]
        for k, v in defines.items(): args += ['-D', f'{k}={v}']
        r = subprocess.run(args, capture_output=True, text=True)
        if r.returncode != 0: raise RuntimeError(f'{name} {profile}: {r.stderr}')
        if 'warning: DXIL signing library' in r.stderr: raise RuntimeError('dxil.dll missing: output would be unsigned')
        return open(out, 'rb').read()

import re
from shaderdump import disassemble

def _interface(code, dxil):
    """Signature rows (name, index, mask, register, sysvalue, format) + resource binding rows of a shader."""
    if dxil:
        with tempfile.TemporaryDirectory() as td:
            f = os.path.join(td, 's.bin'); open(f, 'wb').write(code)
            text = subprocess.run([find_dxc(), '-dumpbin', f], capture_output=True, text=True).stdout
    else:
        text = disassemble(code)
    sig, binds, section = [], [], None
    for line in text.splitlines():
        l = line.lstrip('/; ').rstrip()
        if l.startswith('Input signature'): section = 'in'; continue
        if l.startswith('Output signature'): section = 'out'; continue
        if l.startswith('Resource Bindings'): section = 'bind'; continue
        cols = l.split()
        if section in ('in', 'out') and len(cols) >= 6 and cols[1].isdigit() and cols[0] not in ('Name',):
            sig.append((section, cols[0].upper(), cols[1], cols[3], cols[4], cols[5]))
        elif section == 'bind' and len(cols) >= 6 and cols[0] not in ('Name',) and not cols[0].startswith('-'):
            binds.append((cols[1], cols[-2]))          # type, HLSL bind (b1 / t0 / s0)
        elif not l: section = None if section == 'bind' and binds else section
    if not dxil:   # the game's DXBC has no reflection: take bindings from the declarations
        binds = []
        for m in re.finditer(r'dcl_constantbuffer CB(\d+)', text): binds.append(('cbuffer', 'cb' + m.group(1)))
        for m in re.finditer(r'dcl_sampler s(\d+)', text): binds.append(('sampler', 's' + m.group(1)))
        for m in re.finditer(r'dcl_resource_\w+ \([^)]*\) t(\d+)', text): binds.append(('texture', 't' + m.group(1)))
    return sorted(set(sig)), sorted(set(binds))

def check_interface(orig_code, new_code, dxil, where, stage, allow=()):
    """The game feeds the vertex inputs and reads the fragment output, and binds the resources: those
    must match. What our vertex stage hands our fragment stage is our own business."""
    a_sig, a_bind = _interface(orig_code, dxil)
    b_sig, b_bind = _interface(new_code, dxil)
    if not a_sig: raise RuntimeError(f'{where}: could not read the original signature')
    keep = 'in' if stage == 'vs' else 'out'
    a_sig = [r for r in a_sig if r[0] == keep]
    b_sig = [r for r in b_sig if r[0] == keep]
    if a_sig != b_sig: raise RuntimeError(f'{where}: signature differs\n  game: {a_sig}\n  ours: {b_sig}')
    extra = [b for b in b_bind if b not in a_bind and b not in allow]
    if extra: raise RuntimeError(f'{where}: binds {extra} that the game shader does not ({a_bind})')

def fnv1a64(b):
    h = 0xcbf29ce484222325
    for x in b:
        h ^= x
        h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h

def BgfxShader_code(bgfx_blob):
    from materialbin import BgfxShader
    return BgfxShader(bgfx_blob).code

def MaterialBin_code(bgfx_blob):
    from materialbin import BgfxShader
    return BgfxShader(bgfx_blob).code

def _extra_uniforms(bg, names):
    """Entries to append to a bgfx fragment shader's uniform table for uniforms the game sets on other
    materials (bgfx keeps the last value): placed after the existing constants. Returns (entry bytes,
    count, {name: offset}, new constant buffer size)."""
    end = 0
    for u in bg.uniforms:
        if (u.type_bits & 0x0F) in (2, 3, 4):
            end = max(end, u.reg_index + 16 * max(u.reg_count, 1))
    out, offs = b'', {}
    for n in names:
        nb = n.encode()
        out += struct.pack('<B', len(nb)) + nb + struct.pack('<BBHH', 0x12, 0, end, 1)
        offs[n] = end
        end += 16
    return out, len(names), offs, end

def _with_extras(bg, code, extra, count, size):
    head = bg.head[:8] + struct.pack('<H', len(bg.uniforms) + count) + bg.head[10:] + extra
    tail = bg.tail[:-2] + struct.pack('<H', size) if size is not None else bg.tail
    return head + struct.pack('<I', len(code)) + code + tail

def _check_offsets(code, offs, where):
    text = disassemble(code)
    for n, want in offs.items():
        m = re.search(r'float4 ' + n + r';\s*// Offset:\s*(\d+)', text)
        if not m or int(m.group(1)) != want:
            raise RuntimeError(f'{where}: {n} must be at offset {want} in the shader, found {m.group(1) if m else "none"}')

def build(materials_dir, out_dir, material, src_path, log=print, check=True, extra_fragment_uniforms=()):
    data = open(os.path.join(materials_dir, material + '.material.bin'), 'rb').read()
    m = MaterialBin(data)
    src = open(src_path, encoding='utf-8').read()
    cache, blobs, hashes, checked, extras = {}, {}, {}, set(), {}
    for s in m.shaders:
        if s.platform not in PROFILE: continue          # only Direct3D builds are used on Windows
        stage = {'Vertex': 'vs', 'Fragment': 'ps'}.get(s.stage)
        if not stage: continue
        prof = PROFILE[s.platform]
        defines = {('VERTEX' if stage == 'vs' else 'FRAGMENT'): '1', 'PASS_' + s.pass_name: '1'}
        for k, v in s.flags.items(): defines[f'FLAG_{k}_{v}'] = '1'
        if s.flags.get('Instancing') == 'On': defines['INSTANCING'] = '1'
        if prof == '4_0': defines['SM4'] = '1'
        key = (prof, stage, tuple(sorted(defines.items())))
        if key not in cache:
            p = f'{stage}_{prof}'
            cache[key] = compile_dxil(src, p, defines, material, src_path) if prof.startswith('6') else compile_dxbc(src, p, defines, os.path.abspath(src_path))
        where = f'{material} #{s.index} {s.pass_name} {s.flags} {s.stage} {s.platform}'
        extra = (b'', 0, {}, None)
        if stage == 'ps' and extra_fragment_uniforms:
            extra = _extra_uniforms(s.bgfx, extra_fragment_uniforms)
        if check and (prof, stage, key[2]) not in checked:
            check_interface(s.bgfx.code, cache[key], prof.startswith('6'), where, stage,
                            allow=[('cbuffer', 'cb1')] if extra[1] else [])
            if extra[1] and not prof.startswith('6'): _check_offsets(cache[key], extra[2], where)
            checked.add((prof, stage, key[2]))
        blobs[s.index] = _with_extras(s.bgfx, cache[key], extra[0], extra[1], extra[3])
        extras[s.index] = (extra[0], extra[1], 0xFFFF if extra[3] is None else extra[3])
        hashes[s.index] = s.hash ^ 0x0Fd0F00D0Fd0F00D        # new key, so no cached pipeline of the original is reused
    if check:   # our vertex outputs must line up with our fragment inputs in every variant
        pairs = {}
        for s in m.shaders:
            if s.index in blobs and s.stage in ('Vertex', 'Fragment'):
                pairs.setdefault((s.pass_name, tuple(sorted(s.flags.items())), s.platform), {})[s.stage] = s
        for (pname, flags, plat), st in pairs.items():
            if len(st) < 2: continue
            dxil = PROFILE[plat].startswith('6')
            vs_code = MaterialBin_code(blobs[st['Vertex'].index]); ps_code = MaterialBin_code(blobs[st['Fragment'].index])
            vs_out = {r[1:4] for r in _interface(vs_code, dxil)[0] if r[0] == 'out'}
            ps_in = {r[1:4] for r in _interface(ps_code, dxil)[0] if r[0] == 'in'}
            if not ps_in <= vs_out:
                raise RuntimeError(f'{material} {pname} {dict(flags)} {plat}: fragment inputs {sorted(ps_in - vs_out)} not produced by the vertex stage')
    out = m.patch(blobs, hashes)
    os.makedirs(out_dir, exist_ok=True)
    # fingerprint of the game file this was built from: the DLL only swaps while the game's file still matches
    open(os.path.join(out_dir, material + '.material.bin.src'), 'w').write('%016x %d\n' % (fnv1a64(data), len(data)))
    open(os.path.join(out_dir, material + '.material.bin'), 'wb').write(out)
    MaterialBin(out)                                      # must parse again
    log(f'{material}: {len(blobs)} shaders replaced ({len(cache)} compiles)')
    # kit entries for the client: (hash of the game's original bytecode, our bytecode). Only our own
    # compiled code goes in the kit; each player's client splices it into their own game's file.
    # The uniform table of the original (count + entries) goes along: on another game version the client
    # accepts a slot whose code changed only if every uniform / sampler we were built against is still
    # there at the same place.
    return [(slot_key(s), fnv1a64(s.bgfx.code), BgfxShader_code(blobs[s.index])) + extras[s.index] + (s.bgfx.head[8:],)
            for s in m.shaders if s.index in blobs]

def slot_key(s):
    """Which shader slot: pass | flags | stage | platform (the client builds the same string)."""
    return '|'.join([s.pass_name, ','.join(f'{k}={v}' for k, v in sorted(s.flags.items())), s.stage, s.platform])

def write_kit(path, materials):
    """materials: {name: [(slot key, orig code hash, code, extra bytes, extra count, cb size, orig table)]}.
    Format: 'OFSK' u32 4, u32 codes, (u32 len, bytes)..., u32 tables, (u32 len, bytes)...,
    u32 materials, per material: u16 name len, name, u32 entries,
    (u16 key len, key, u64 hash of the game's original bytecode, u32 code index,
    u16 extra uniform count, u16 extra bytes, bytes, u16 new constant buffer size or 0xFFFF,
    u32 table index: the original's bgfx uniform table, u16 count + entries)..."""
    codes, index, tables, tindex = [], {}, [], {}
    mats = []
    for name, entries in materials.items():
        rows = []
        for key, h, code, xb, xn, size, table in entries:
            if code not in index: index[code] = len(codes); codes.append(code)
            if table not in tindex: tindex[table] = len(tables); tables.append(table)
            rows.append((key, h, index[code], xb, xn, size, tindex[table]))
        mats.append((name, rows))
    out = [b'OFSK', struct.pack('<II', 4, len(codes))]
    for c in codes: out += [struct.pack('<I', len(c)), c]
    out.append(struct.pack('<I', len(tables)))
    for t in tables: out += [struct.pack('<I', len(t)), t]
    out.append(struct.pack('<I', len(mats)))
    for name, rows in mats:
        nb = name.encode()
        out += [struct.pack('<H', len(nb)), nb, struct.pack('<I', len(rows))]
        for key, h, i, xb, xn, size, ti in rows:
            kb = key.encode()
            out += [struct.pack('<H', len(kb)), kb, struct.pack('<QIHH', h, i, xn, len(xb)), xb, struct.pack('<HI', size, ti)]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, 'wb').write(b''.join(out))
    return len(codes)

if __name__ == '__main__':
    mats, out = sys.argv[1], sys.argv[2]
    pairs = sys.argv[3:]
    for i in range(0, len(pairs), 2):
        build(mats, out, pairs[i], pairs[i + 1])
