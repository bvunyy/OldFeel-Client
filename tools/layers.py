# Merged view of the vanilla resource pack layers (newest layer containing a path wins).
import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
import brarchive

def _ver(name):
    if name == 'vanilla': return (0,)
    m = re.fullmatch(r'vanilla_(\d+(?:\.\d+)*)', name)
    return tuple(int(x) for x in m.group(1).split('.')) if m else None

def merged(rp_root):
    layers = sorted((l for l in os.listdir(rp_root) if _ver(l) is not None), key=_ver)
    out = {}
    for l in layers:
        root = os.path.join(rp_root, l)
        files = {}
        for dp, dn, fn in os.walk(root):
            for f in fn:
                full = os.path.join(dp, f)
                rel = os.path.relpath(full, root).replace('\\', '/')
                if f.endswith('.brarchive'):
                    pre = rel[:-len('.brarchive')]
                    if pre.startswith('__brarchive/'): pre = pre[len('__brarchive/'):]
                    for name, data in brarchive.read_bytes(full).items():
                        files[pre + '/' + name] = data
                else:
                    files[rel] = full
        for rel, v in files.items():
            out[rel] = (l, v)
    return out

def data(entry):
    l, v = entry
    return open(v, 'rb').read() if isinstance(v, str) else v
