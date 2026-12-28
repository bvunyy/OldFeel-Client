"""Copies the packs the client ships into client_packs/ with their own fixed IDs ("OldFeel Client: ..."
names), so they never clash with the same packs imported by hand, and zips every pack in
resource_packs/ to <project>/OldFeel_*.mcpack for manual import.  usage: python make_client_packs.py"""
import json, os, shutil, uuid, zipfile
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rp = os.path.join(proj, 'resource_packs')
NS = uuid.UUID('6c9f3d8e-0b4a-4d2e-9a51-0f1d0e1d4c11')   # fixed namespace: client pack IDs stay the same across rebuilds
CLIENT = {'hand_bob': 'hand bob', 'hand_bob_javaanims': 'hand bob (Java Anims)', 'swing': 'swing',
          'firstperson_118': '1.18 first person', 'look_118': '1.18 look', 'sky_118': '1.18 sky',
          'hurt_colour': 'stronger hurt colour'}
MCPACK = {'hand_bob': 'OldFeel_1.16_hand_bob', 'hand_bob_javaanims': 'OldFeel_1.16_hand_bob_JavaAnims',
          'hand_bob_javaanims_simple': 'OldFeel_1.16_hand_bob_JavaAnims_simple', 'swing': 'OldFeel_1.16_swing',
          'firstperson_118': 'OldFeel_1.18_first_person', 'look_118': 'OldFeel_1.18_look', 'sky_118': 'OldFeel_1.18_sky',
          'hurt_colour': 'OldFeel_stronger_hurt_colour'}

dst_root = os.path.join(proj, 'client_packs')
shutil.rmtree(dst_root, ignore_errors=True)
for folder, label in CLIENT.items():
    dst = os.path.join(dst_root, folder)
    shutil.copytree(os.path.join(rp, folder), dst)
    mp = os.path.join(dst, 'manifest.json')
    m = json.load(open(mp, encoding='utf-8'))
    m['header']['uuid'] = str(uuid.uuid5(NS, folder + '/header'))
    m['modules'][0]['uuid'] = str(uuid.uuid5(NS, folder + '/module'))
    m['header']['name'] = 'OldFeel Client: ' + label
    json.dump(m, open(mp, 'w', encoding='utf-8'), indent=2)
    print(f'client  {folder:20s} {m["header"]["uuid"]}  v{m["header"]["version"]}')

# ---- everything 1.16 / 1.18 in one pack, in two versions ----
# In client_packs/ a combined pack holds only its merged animations and oldfeel_parts.txt: "copy x" = the
# client adds pack x's files when it installs it, "has x" = already merged in. The .mcpack is complete.
COMBINED = {'all_visuals': ('hand_bob', 'all 1.16 / 1.18 visuals', 'OldFeel_All_in_one',
                            'Hand bob, item swing, first person, look and sky in one pack.'),
            'all_visuals_javaanims': ('hand_bob_javaanims', 'all 1.16 / 1.18 visuals (Java Anims)', 'OldFeel_All_in_one_JavaAnims',
                            'Hand bob, item swing, first person, look and sky in one pack, for use with the Java 1.7 Animations pack (ambient): put this ABOVE it.')}
COPY = ['look_118', 'sky_118']
combined_mcpacks = {}
for folder, (bob, label, mcname, desc) in COMBINED.items():
    merge = ['swing', 'firstperson_118', bob]            # first one wins, like the order the client stacks them in
    version = [1, 0, sum(sum(json.load(open(os.path.join(rp, p, 'manifest.json'), encoding='utf-8'))['header']['version']) for p in merge + COPY)]
    dst = os.path.join(dst_root, folder)
    os.makedirs(os.path.join(dst, 'animations'))
    seen = set()
    for p in COPY:                                       # the merged animations must not clash with the copied packs' either
        for dp, _, fn in os.walk(os.path.join(rp, p, 'animations')):
            for f in fn: seen |= set(json.load(open(os.path.join(dp, f), encoding='utf-8'))['animations'])
    for p in merge:                                      # one file each: they use different format versions
        for f in os.listdir(os.path.join(rp, p, 'animations')):
            j = json.load(open(os.path.join(rp, p, 'animations', f), encoding='utf-8'))
            for name in [n for n in j['animations'] if n in seen]:
                assert p == 'firstperson_118' and name.endswith('breathing_bob'), f'new clash: {name} in {p}'
                del j['animations'][name]
            seen |= set(j['animations'])
            json.dump(j, open(os.path.join(dst, 'animations', f), 'w', encoding='utf-8'), indent=2)
        assert sorted(x for x in os.listdir(os.path.join(rp, p))) == ['animations', 'manifest.json'], f'{p} has more than animations'
    def manifest(kind, name):
        return {'format_version': 2, 'header': {'name': name, 'description': desc + ' Visual only.', 'uuid': str(uuid.uuid5(NS, folder + kind + '/header')),
                'version': version, 'min_engine_version': [1, 20, 0]},
                'modules': [{'type': 'resources', 'uuid': str(uuid.uuid5(NS, folder + kind + '/module')), 'version': version}]}
    json.dump(manifest('', 'OldFeel Client: ' + label), open(os.path.join(dst, 'manifest.json'), 'w', encoding='utf-8'), indent=2)
    with open(os.path.join(dst, 'oldfeel_parts.txt'), 'w', newline='\n') as f:
        f.writelines(f'copy {p}\n' for p in COPY); f.writelines(f'has {p}\n' for p in merge)
    print(f'client  {folder:20s} v{version}')
    combined_mcpacks[mcname] = (dst, json.dumps(manifest('/manual', 'OldFeel: ' + label), indent=2))

for name, (own, man) in combined_mcpacks.items():
    files = {'manifest.json': man.encode()}
    for src in [os.path.join(own)] + [os.path.join(rp, p) for p in COPY]:
        for dp, dn, fn in os.walk(src):
            for f in fn:
                rel = os.path.relpath(os.path.join(dp, f), src).replace('\\', '/')
                if rel in ('manifest.json', 'oldfeel_parts.txt'): continue
                assert rel not in files, f'two parts have {rel}'
                files[rel] = open(os.path.join(dp, f), 'rb').read()
    with zipfile.ZipFile(os.path.join(proj, name + '.mcpack'), 'w', zipfile.ZIP_DEFLATED) as z:
        for rel in sorted(files): z.writestr(rel, files[rel])
    print(f'mcpack  {name}.mcpack  {len(files)} files')

for folder, name in MCPACK.items():
    src = os.path.join(rp, folder)
    out = os.path.join(proj, name + '.mcpack')
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for dp, dn, fn in os.walk(src):
            for f in fn:
                full = os.path.join(dp, f)
                z.write(full, os.path.relpath(full, src).replace('\\', '/'))
    with zipfile.ZipFile(out) as z:
        assert z.testzip() is None
        for n in z.namelist():
            if n.endswith('.json'): json.loads(z.read(n).decode('utf-8-sig'))
    print(f'mcpack  {name}.mcpack  ok')
