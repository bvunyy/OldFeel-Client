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
