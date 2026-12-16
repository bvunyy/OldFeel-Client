"""Minimal PNG / TGA decoder (stdlib only) -> (width, height, RGBA bytes)."""
import struct
import zlib


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def png(data):
    assert data[:8] == b'\x89PNG\r\n\x1a\n', 'not png'
    pos, idat, plte, trns = 8, b'', None, None
    while pos < len(data):
        ln, typ = struct.unpack_from('>I4s', data, pos)
        body = data[pos + 8: pos + 8 + ln]
        pos += 12 + ln
        if typ == b'IHDR':
            w, h, depth, ctype, _, _, interlace = struct.unpack('>IIBBBBB', body)
        elif typ == b'PLTE':
            plte = body
        elif typ == b'tRNS':
            trns = body
        elif typ == b'IDAT':
            idat += body
        elif typ == b'IEND':
            break
    if interlace:
        raise ValueError('interlaced png')
    if depth != 8:
        raise ValueError(f'bit depth {depth}')
    ch = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(idat)
    stride = w * ch
    out = bytearray(h * stride)
    prev = bytearray(stride)
    i = 0
    for y in range(h):
        f = raw[i]; i += 1
        line = bytearray(raw[i:i + stride]); i += stride
        if f == 1:
            for x in range(ch, stride): line[x] = (line[x] + line[x - ch]) & 255
        elif f == 2:
            for x in range(stride): line[x] = (line[x] + prev[x]) & 255
        elif f == 3:
            for x in range(stride): line[x] = (line[x] + ((line[x - ch] if x >= ch else 0) + prev[x]) // 2) & 255
        elif f == 4:
            for x in range(stride):
                line[x] = (line[x] + _paeth(line[x - ch] if x >= ch else 0, prev[x], prev[x - ch] if x >= ch else 0)) & 255
        out[y * stride:(y + 1) * stride] = line
        prev = line
    rgba = bytearray(w * h * 4)
    for p in range(w * h):
        if ctype == 6:
            rgba[p * 4:p * 4 + 4] = out[p * 4:p * 4 + 4]
        elif ctype == 2:
            rgba[p * 4:p * 4 + 3] = out[p * 3:p * 3 + 3]; rgba[p * 4 + 3] = 255
        elif ctype == 0:
            v = out[p]; rgba[p * 4:p * 4 + 4] = bytes((v, v, v, 255))
        elif ctype == 4:
            v = out[p * 2]; rgba[p * 4:p * 4 + 4] = bytes((v, v, v, out[p * 2 + 1]))
        elif ctype == 3:
            k = out[p]
            rgba[p * 4:p * 4 + 3] = plte[k * 3:k * 3 + 3]
            rgba[p * 4 + 3] = trns[k] if trns and k < len(trns) else 255
    return w, h, bytes(rgba)


def tga(data):
    idlen, cmtype, itype = data[0], data[1], data[2]
    w, h, bpp, desc = struct.unpack_from('<HHBB', data, 12)
    if cmtype or itype not in (2, 10) or bpp not in (24, 32):
        raise ValueError(f'tga type {itype}/{bpp}')
    px = bpp // 8
    pos = 18 + idlen
    pixels = bytearray()
    if itype == 2:
        pixels = bytearray(data[pos:pos + w * h * px])
    else:
        while len(pixels) < w * h * px:
            hdr = data[pos]; pos += 1
            n = (hdr & 127) + 1
            if hdr & 128:
                pixels += data[pos:pos + px] * n; pos += px
            else:
                pixels += data[pos:pos + px * n]; pos += px * n
    rgba = bytearray(w * h * 4)
    top = bool(desc & 0x20)
    for y in range(h):
        sy = y if top else h - 1 - y
        for x in range(w):
            s = (sy * w + x) * px
            b, g, r = pixels[s], pixels[s + 1], pixels[s + 2]
            a = pixels[s + 3] if px == 4 else 255
            d = (y * w + x) * 4
            rgba[d:d + 4] = bytes((r, g, b, a))
    return w, h, bytes(rgba)


def decode(path):
    data = open(path, 'rb').read()
    if data[:8] == b'\x89PNG\r\n\x1a\n':
        return png(data)
    if path.lower().endswith('.tga'):
        return tga(data)
    raise ValueError('unknown format')


def decode_bytes(data, name):
    if data[:8] == b'\x89PNG\r\n\x1a\n':
        return png(data)
    if name.lower().endswith('.tga'):
        return tga(data)
    raise ValueError('unknown format')


def encode_png(w, h, rgba):
    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    raw = b''.join(b'\x00' + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
            + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def encode_tga(w, h, rgba):
    hdr = struct.pack('<BBBHHBHHHHBB', 0, 0, 2, 0, 0, 0, 0, 0, w, h, 32, 0x28)  # top-left origin, 8 alpha bits
    px = bytearray(w * h * 4)
    for i in range(w * h):
        r, g, b, a = rgba[i * 4:i * 4 + 4]
        px[i * 4:i * 4 + 4] = bytes((b, g, r, a))
    return hdr + bytes(px)
