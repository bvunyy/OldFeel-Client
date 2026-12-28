"""Builds the 1.18 first-person pack and the 1.18 sky pack, and updates the 1.18 look pack.

usage: python -I build_118_extras.py <1.18.2 data/resource_packs> <current game data/resource_packs>

firstperson_118 (animation overrides only, so other packs' controllers keep working):
  - idle breathing bob pauses while you swing (1.18 gated it with attack_time <= 0)
  - item-swap dip: the offhand follows the main-hand timer again (1.18), also while blocking
  - shield block raise: 1.18 heights (off hand +4.2 instead of +3.2, main hand -3 instead of -2)
  - bow: 1.18 draw shake from the moment you draw (now only at full charge)
  - crossbow: no charge shake (added after 1.18)
sky_118: 1.18 clouds texture (the cloud layout changed in 1.21.90) + the 70 1.18 fog files
look_118 v1.2.0: fog + clouds moved out to sky_118; third-person attack body twist back to
  1.18's size (the engine variable doubled from x5 to x10, so the animation halves it)
"""
import json, os, shutil, sys, copy
sys.path.insert(0, os.path.dirname(__file__))
import layers
from jl import loads

old_root, new_root = sys.argv[1], sys.argv[2]
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
rp = os.path.join(proj, 'resource_packs')
old, new = layers.merged(old_root), layers.merged(new_root)
A = lambda d, f: loads(layers.data(d[f]))['animations']

def write_json(path, obj):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    json.dump(obj, open(path, 'w', encoding='utf-8'), indent=2)

def manifest(folder, name, desc, version, header_uuid, module_uuid):
    write_json(os.path.join(rp, folder, 'manifest.json'), {
        'format_version': 2,
        'header': {'name': name, 'description': desc, 'uuid': header_uuid, 'version': version, 'min_engine_version': [1, 20, 0]},
        'modules': [{'type': 'resources', 'uuid': module_uuid, 'version': version}]})

# ---------- firstperson_118 ----------
ofp, nfp = A(old, 'animations/player_firstperson.animation.json'), A(new, 'animations/player_firstperson.animation.json')
fp = {}
bob = copy.deepcopy(ofp['animation.player.first_person.breathing_bob'])
y = bob['bones']['rightitem']['position'][1]
bob['bones']['rightitem']['position'][1] = f"({y}) * (variable.attack_time <= 0.0 ? 1.0 : 0.0)"
fp['animation.player.first_person.breathing_bob'] = bob
swap = copy.deepcopy(ofp['animation.player.first_person.swap_item'])
swap['bones']['leftarm']['position'][1] = swap['bones']['leftarm']['position'][1].replace("== 'map'", "== 'filled_map'")
fp['animation.player.first_person.swap_item'] = swap
fp['animation.player.first_person.shield_block'] = copy.deepcopy(swap)   # 1.18 kept the swap dip while blocking

nsh = A(new, 'animations/shield.animation.json')
for ident, frm, to in (('animation.shield.wield_off_hand_first_person_blocking', '+ 3.2', '+ 4.2'),
                       ('animation.shield.wield_main_hand_first_person_blocking', '_pos_y - 2', '_pos_y - 3')):
    s = json.dumps(nsh[ident])
    assert frm in s, (ident, frm)
    fp[ident] = json.loads(s.replace(frm, to))

obow = A(old, 'animations/bow.animation.json')
for ident in ('animation.bow.wield', 'animation.bow.wield_first_person_pull'):
    fp[ident] = obow[ident]
assert 'animation.crossbow.wield_first_person_pull' in A(new, 'animations/crossbow.animation.json')
fp['animation.crossbow.wield_first_person_pull'] = {'loop': True, 'bones': {'rightitem': {'position': [0.0, 0.0, 0.0]}}}

d = os.path.join(rp, 'firstperson_118')
shutil.rmtree(d, ignore_errors=True)
manifest('firstperson_118', 'OldFeel: 1.18 first person',
         '1.18 first-person details: idle bob pauses while swinging, 1.18 item-swap dip, shield raise, bow shake, no crossbow charge shake. Visual only.',
         [1, 0, 0], 'c5f0a2e4-118f-4f00-9a11-0f1d0e1d4c21', 'c5f0a2e4-118f-4f00-9a11-0f1d0e1d4c22')
write_json(os.path.join(d, 'animations', 'oldfeel_118_firstperson.animation.json'), {'format_version': '1.10.0', 'animations': fp})
print('firstperson_118:', len(fp), 'animations')

# ---------- sky_118 ----------
look = os.path.join(rp, 'look_118')
sky = os.path.join(rp, 'sky_118')
shutil.rmtree(sky, ignore_errors=True)
manifest('sky_118', 'OldFeel: 1.18 sky', '1.18 clouds and 1.18 fog / sky tint per biome. Visual only.',
         [1, 0, 0], 'c5f0a2e4-118f-4f00-9a11-0f1d0e1d4c31', 'c5f0a2e4-118f-4f00-9a11-0f1d0e1d4c32')
os.makedirs(os.path.join(sky, 'textures', 'environment'))
open(os.path.join(sky, 'textures', 'environment', 'clouds.png'), 'wb').write(layers.data(old['textures/environment/clouds.png']))
fogs = sorted(k for k in old if k.startswith('fogs/') and k.endswith('.json'))
for k in fogs:
    p = os.path.join(sky, *k.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, 'wb').write(layers.data(old[k]))
print('sky_118: clouds +', len(fogs), 'fogs')

# ---------- look_118 v1.3.0 ----------
# no armour: the pack sits above the player's own packs, so it would replace their armour with 1.18's
for gone in ('textures/models/armor', 'textures/entity/horse2/armor'):
    shutil.rmtree(os.path.join(look, gone), ignore_errors=True)
shutil.rmtree(os.path.join(look, 'fogs'), ignore_errors=True)
c = os.path.join(look, 'textures', 'environment', 'clouds.png')
if os.path.exists(c): os.remove(c)
env = os.path.join(look, 'textures', 'environment')
if os.path.isdir(env) and not os.listdir(env): os.rmdir(env)
tp_path = os.path.join(look, 'animations', 'oldfeel_118_thirdperson.animation.json')
tp = json.load(open(tp_path, encoding='utf-8'))
rot = json.dumps(A(new, 'animations/player.animation.json')['animation.player.attack.rotations'])
assert 'attack_body_rot_y' in rot
rot = rot.replace('variable.attack_body_rot_y', '(variable.attack_body_rot_y * 0.5)').replace('v.attack_body_rot_y', '(v.attack_body_rot_y * 0.5)')
tp['animations']['animation.player.attack.rotations'] = json.loads(rot)
json.dump(tp, open(tp_path, 'w', encoding='utf-8'), indent=2)
m = json.load(open(os.path.join(look, 'manifest.json'), encoding='utf-8'))
m['header']['version'] = m['modules'][0]['version'] = [1, 3, 0]
m['header']['description'] = '1.18.2 textures where Mojang redrew them since (246, not armour: that stays the player\'s own), 1.18 crit / totem / item-break particles, 1.18 third-person movement animations and attack twist. Visual only. (Fog and clouds: the 1.18 sky pack.)'
write_json(os.path.join(look, 'manifest.json'), m)
print('look_118 -> 1.3.0, attack.rotations:', rot[:160])
