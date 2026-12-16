import json, re
def loads(b):
    if isinstance(b, bytes): b = b.decode('utf-8-sig', 'replace')
    # strip // and /* */ comments outside strings
    out, i, n, ins = [], 0, len(b), False
    while i < n:
        c = b[i]
        if ins:
            out.append(c)
            if c == '\\': out.append(b[i+1]); i += 1
            elif c == '"': ins = False
        elif c == '"': ins = True; out.append(c)
        elif b.startswith('//', i): i = b.find('\n', i); i = n if i < 0 else i; continue
        elif b.startswith('/*', i): i = b.find('*/', i) + 2; continue
        else: out.append(c)
        i += 1
    s = re.sub(r',(\s*[}\]])', r'\1', ''.join(out))
    return json.loads(s)
