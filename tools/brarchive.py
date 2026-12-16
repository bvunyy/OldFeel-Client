# Minimal reader for Bedrock .brarchive: magic(8) u32 count u32 version, then count x 256-byte
# entries (u8 nameLen, name[247], u32 offset, u32 size), then the data region.
import struct, sys
def read(path):
    b = open(path, 'rb').read()
    assert b[:8] == bytes.fromhex('7d2725b1a0527026'), 'bad magic'
    count, ver = struct.unpack_from('<II', b, 8)
    data0 = 16 + 256 * count
    out = {}
    for i in range(count):
        e = 16 + 256 * i
        n = b[e]; name = b[e+1:e+1+n].decode()
        off, size = struct.unpack_from('<II', b, e + 248)
        out[name] = b[data0 + off: data0 + off + size].decode('utf-8', 'replace')
    return out
if __name__ == '__main__':
    for name, txt in read(sys.argv[1]).items():
        print(name, len(txt), repr(txt[:80]))


def read_bytes(path):
    """Like read(), but returns raw bytes (for images and other binary entries)."""
    b = open(path, 'rb').read()
    assert b[:8] == bytes.fromhex('7d2725b1a0527026'), 'bad magic'
    count, ver = struct.unpack_from('<II', b, 8)
    data0 = 16 + 256 * count
    out = {}
    for i in range(count):
        e = 16 + 256 * i
        n = b[e]; name = b[e+1:e+1+n].decode()
        off, size = struct.unpack_from('<II', b, e + 248)
        out[name] = b[data0 + off: data0 + off + size]
    return out
