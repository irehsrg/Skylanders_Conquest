"""Stage ability props (static models) and VFX sprite textures from the dump.

Why this exists
---------------
The playable characters' abilities play their animations but spawn coloured
placeholder shapes. The game ships the real props as small static models under
`models/Characters/...` (Trigger Happy's pot of gold, Hex's skulls and bone
wall, Spyro's bolt-on horns...) and the rest as particle effects under
`vfx/Characters/Skylanders/<Name>/` which only reference sprite textures.

`stage_static_materials.py` does the same join for level statics but is wired
to the level_505 folder and keeps only the colour map. This one takes any model
path, keeps every texture of every material (RGBA), keeps vertex colours, and
writes measurements so nobody has to guess units or pivots.

Per prop, into <out>/<Character>/<PropName>/:
    <model>.obj + .mtl   native coordinates (inches, Z-up), one usemtl per slot
    <model>.json         same geometry + vertex colours, read by the Blender
                         step (blender_prop_export.py) to make FBX + preview
    *.png                every texture the material instance references (RGBA)
    <model>_stats.json   triangles, bounds, pivot, materials, vertex-colour use

Per character, into <out>/<Character>/_vfx/:
    *.png                every sprite texture its effects reference (RGBA)
    effects.json         effect -> [texture, role, additive flag, draw ops]

Usage
-----
    python Scripts/stage_ability_props.py <outDir>            # everything
    python Scripts/stage_ability_props.py <outDir> --props    # models only
    python Scripts/stage_ability_props.py <outDir> --vfx      # effects only

SKY_NX_DIR overrides the dump root.
"""

import glob as globmod
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import igz_material   # noqa: E402
import igz_mesh       # noqa: E402
import igz_texture    # noqa: E402
from igz_parse import Igz  # noqa: E402

NX = os.environ.get(
    'SKY_NX_DIR', 'D:/SkylandersExtract/full/Temporary/BuildServer/nx/Output')
MODELS = NX + '/models'
MATINST = NX + '/materialInstances'
TEXTURES = NX + '/textures'
VFX = NX + '/vfx/Characters/Skylanders'

SLOT_COLOR = 4

TH = 'Characters/Skylanders/TriggerHappy/'
HX = 'Characters/Skylanders/Hex/'
SP = 'Characters/Skylanders/Spyro/'
TR = 'Characters/Giants/TreeRex/'

# (character, prop folder name, model path under models/, what it is for)
PROPS = [
    ('TriggerHappy', 'PotOfGold', TH + 'TriggerHappy_Pot', 'Pot O\' Gold lob projectile'),
    ('TriggerHappy', 'Safe', TH + 'TriggerHappy_Safe', 'upgraded lob projectile (safe instead of pot)'),
    ('TriggerHappy', 'Coin', TH + 'TriggerHappy_Coin', 'gold coin bullet (auto attack)'),
    ('TriggerHappy', 'CoinBig', TH + 'TriggerHappy_CoinBig', 'big heads-or-tails coin'),
    # authored ~430 units away from its own pivot; RECENTER moves the bbox
    # centre to the origin (the offset is recorded in the stats)
    ('TriggerHappy', 'MachineGun', TH + 'TriggerHappy_MachineGun', 'Yamato / machine gun: body'),
    ('TriggerHappy', 'MachineGun_Barrel', TH + 'TriggerHappy_MachineGun_Barrel', 'Yamato / machine gun: spinning barrels'),
    ('TriggerHappy', 'MachineGun_Base', TH + 'TriggerHappy_MachineGun_Base', 'Yamato / machine gun: base'),
    ('TriggerHappy', 'SuperMachineGun', TH + 'triggerhappy_supermgun', 'upgraded machine gun, one piece'),
    ('TriggerHappy', 'YamatoBlast', TH + 'triggerhappy_yamato', 'FX mesh used by the Golden Yamato blast effect'),
    ('TriggerHappy', 'Pistol', TH + 'TriggerHappy_Gun', 'standard golden pistol'),
    ('TriggerHappy', 'Pistol_Upgrade1', TH + 'TriggerHappy_Gun_Upgrade1', 'pistol, upgrade 1'),
    ('TriggerHappy', 'Pistol_Upgrade2', TH + 'TriggerHappy_Gun_Upgrade2', 'pistol, upgrade 2'),
    ('TriggerHappy', 'Rocket', TH + 'triggerhappy_rocket', 'Series 3 rocket projectile'),

    ('Hex', 'Skull', HX + 'bonesskullcentered', 'Rain of Skulls / Skull Storm skull (orbits, then falls)'),
    ('Hex', 'Skull_Troll', HX + 'bones_skull_troll', 'Troll Skulls upgrade of the same'),
    ('Hex', 'Bone01', HX + 'hexbone01', 'Wall of Bones piece'),
    ('Hex', 'Bone02', HX + 'hexbone02', 'Wall of Bones piece'),
    ('Hex', 'Bone03', HX + 'hexbone03', 'Wall of Bones piece'),
    ('Hex', 'BoneSpikes01', HX + 'hexbonespikes01', 'Wall of Bones piece, spiked upgrade'),
    ('Hex', 'BoneSpikes02', HX + 'hexbonespikes02', 'Wall of Bones piece, spiked upgrade'),
    ('Hex', 'BoneSpikes03', HX + 'hexbonespikes03', 'Wall of Bones piece, spiked upgrade'),
    ('Hex', 'BoneOutRock', HX + 'hex_boneoutrock', 'rock debris thrown up when the wall spawns'),

    ('Spyro', 'Horn_Standard', SP + 'spyro_standardhorn', 'BOLT-ON horns (the body actor has none)'),
    ('Spyro', 'TailStart_Standard', SP + 'spyro_standardtailstart', 'BOLT-ON tail spikes'),
    ('Spyro', 'TailEnd_Standard', SP + 'spyro_standardtailend', 'BOLT-ON tail tip'),
    ('Spyro', 'Horn_Repose', SP + 'spyro_reposehorn', 'bolt-on horns, Series 2+ repose variant'),
    ('Spyro', 'TailStart_Repose', SP + 'spyro_reposetailstart', 'bolt-on tail spikes, repose variant'),
    ('Spyro', 'TailEnd_Repose', SP + 'spyro_reposetailend', 'bolt-on tail tip, repose variant'),
    ('Spyro', 'HornsFX', SP + 'spyro_hornsfx', 'FX horns drawn over the head during the horn charge'),
    ('Spyro', 'BigHeadFX', SP + 'spyro_BigHeadfx', 'FX head used by an upgraded charge'),

    ('TreeRex', 'Stampede', TR + 'treerex_stampede', 'Sequoia Stampede FX mesh'),
    ('TreeRex', 'SuperStampede', TR + 'treerex_superstampede', 'Sequoia Stampede FX mesh, upgrade'),
    ('TreeRex', 'UltimateStampede', TR + 'treerex_ultimatestampede', 'Sequoia Stampede FX mesh, final upgrade'),
    ('TreeRex', 'FootstepCrater', TR + 'treerex_footstepcrater', 'ground crater for footsteps / landing / slam'),
    ('TreeRex', 'Bludgeon', TR + 'treerex_bludgeon', 'arm bludgeon bolt-on'),
    ('TreeRex', 'Pod', TR + 'treerex_pod_l1', 'arm cannon pod (Photosynthesis Cannon)'),
]

RECENTER = {'TriggerHappy_MachineGun'}

VFX_CHARS = ['TriggerHappy', 'Hex', 'Spyro', 'TreeRex']


# --------------------------------------------------------------------------
def tex_name(ref):
    return ref.split('!')[-1].split('`')[0]


def convert_texture(ref, out_dir, done):
    """-> png filename or None. `done` caches ref -> filename."""
    if ref in done:
        return done[ref]
    src = igz_material.texture_file(ref, TEXTURES)
    png = None
    if src:
        msg = igz_texture.convert(src, out_dir, keep_alpha=True)
        name = tex_name(os.path.basename(src))
        if os.path.isfile(os.path.join(out_dir, name + '.png')):
            png = name + '.png'
        else:
            print('     texture failed: %s' % msg)
    else:
        print('     texture missing from dump: %s' % ref)
    done[ref] = png
    return png


def read_colors(reader, mesh):
    vb = mesh['vb']
    a = [x for x in vb['attrs'] if x['slot'] == SLOT_COLOR and x['size'] == 4]
    if not a:
        return None
    off = a[0]['offset']
    return [struct.unpack_from('<4B', reader.d, vb['data'] + i * vb['stride'] + off)
            for i in range(vb['count'])]


def stage_prop(char, prop, rel, purpose, out_root):
    igz = os.path.join(MODELS, rel + '.igz')
    model = os.path.basename(rel)
    if not os.path.isfile(igz):
        return None, 'no such model: ' + rel
    out_dir = os.path.join(out_root, char, prop)
    os.makedirs(out_dir, exist_ok=True)

    hits = globmod.glob(os.path.join(MATINST, '*,' + model + ',*'))
    mi = hits[0] if hits else None
    mats = igz_material.read_materials(mi)['materials'] if mi else []
    by_slot = {m['slot']: m for m in mats}
    order = igz_material.model_slot_names(igz, valid=set(by_slot))
    note = ''
    if order:
        ordered = [by_slot.get(nm, {'slot': nm, 'textures': []}) for nm in order]
    else:
        ordered, note = mats, 'no draw-call names in model; material order is list order'

    done = {}
    slots, mat_info = [], []
    for m in ordered:
        pngs = []
        for ref in m.get('textures', []):
            pngs.append({'role': igz_material.texture_role(ref), 'ref': ref,
                         'png': convert_texture(ref, out_dir, done)})
        color = done.get(m.get('color')) if m.get('color') else None
        slots.append((m['slot'], color))
        mat_info.append({'slot': m['slot'], 'color_png': color,
                         'normal_png': done.get(m.get('normal')) if m.get('normal') else None,
                         'textures': pngs})

    reader = igz_mesh.MeshReader(open(igz, 'rb').read())
    meshes = reader.buffers()
    good = [m for m in meshes if reader.mesh_is_sane(m)]
    bad = len(meshes) - len(good)
    if not good:
        return None, 'no readable meshes: ' + rel
    data = [reader.read_mesh(m) for m in good]
    recentred = None
    if model in RECENTER:
        allp = [p for d in data for p in d[0]]
        recentred = [(min(p[k] for p in allp) + max(p[k] for p in allp)) / 2 for k in range(3)]
        data = [([tuple(p[k] - recentred[k] for k in range(3)) for p in d[0]],) + tuple(d[1:])
                for d in data]
    colors = [read_colors(reader, m) for m in good]
    if not slots:
        slots = [(model + '_Mat', None)]

    igz_mesh.write_mtl(os.path.join(out_dir, model + '.mtl'), slots)
    igz_mesh.write_obj(os.path.join(out_dir, model + '.obj'), model, data,
                       single_group=True, slots=slots)

    lo = [1e30] * 3
    hi = [-1e30] * 3
    tris = verts = 0
    groups = []
    vc = None
    for n, (pos, nrm, uvs, tr) in enumerate(data):
        for p in pos:
            for k in range(3):
                lo[k] = min(lo[k], p[k])
                hi[k] = max(hi[k], p[k])
        tris += len(tr)
        verts += len(pos)
        col = colors[n]
        if col:
            cl = [min(c[k] for c in col) for k in range(4)]
            ch = [max(c[k] for c in col) for k in range(4)]
            vc = vc or {'min': cl, 'max': ch}
            vc['min'] = [min(a, b) for a, b in zip(vc['min'], cl)]
            vc['max'] = [max(a, b) for a, b in zip(vc['max'], ch)]
        groups.append({'material': slots[min(n, len(slots) - 1)][0],
                       'positions': pos, 'normals': nrm, 'uvs': uvs,
                       'tris': tr, 'colors': col})
    with open(os.path.join(out_dir, model + '.json'), 'w') as fh:
        json.dump({'name': model, 'materials': mat_info, 'groups': groups}, fh)

    size = [hi[k] - lo[k] for k in range(3)]
    stats = {
        'character': char, 'prop': prop, 'purpose': purpose, 'model': model,
        'source': igz.replace('\\', '/'),
        'material_instance': mi.replace('\\', '/') if mi else None,
        'mesh_groups': len(good), 'mesh_groups_rejected': bad,
        'vertices': verts, 'triangles': tris,
        'bbox_min_in': [round(x, 3) for x in lo],
        'bbox_max_in': [round(x, 3) for x in hi],
        'size_in': [round(x, 3) for x in size],
        'size_cm': [round(x * 2.54, 2) for x in size],
        'center_in': [round((lo[k] + hi[k]) / 2, 3) for k in range(3)],
        'materials': mat_info, 'vertex_color': vc, 'note': note,
        'recentred_by_in': [round(x, 3) for x in recentred] if recentred else None,
        'skinned': any(a['slot'] in (6, 8) for m in good for a in m['vb']['attrs']),
        'extra_vertex_slots': sorted(set(a['slot'] for m in good for a in m['vb']['attrs'])
                                     - {0, 1, 2, 4, 5}),
    }
    with open(os.path.join(out_dir, model + '_stats.json'), 'w') as fh:
        json.dump(stats, fh, indent=1)
    for junk in globmod.glob(os.path.join(out_dir, '*.dds')):
        os.remove(junk)
    return stats, 'OK   %-14s %-20s %5d tris  %s in  %d mats%s' % (
        char, prop, tris, 'x'.join('%.1f' % s for s in size), len(mat_info),
        ('  [%d groups rejected]' % bad) if bad else '')


# --------------------------------------------------------------------------
def read_effect(path):
    """One vfx IGZ -> materials [{textures:[{role,ref}], additive, ...}], ops, models."""
    g = Igz(open(path, 'rb').read())
    d = g.d
    ex = g.fixups.get('EXNM')
    handles = []
    if ex:
        at = ex.offset + ex.start_of_data
        for i in range(ex.count):
            a, b = struct.unpack_from('<II', d, at + 8 * i)
            a &= 0x7FFFFFFF
            b &= 0x7FFFFFFF
            handles.append((g.strings[a] if a < len(g.strings) else '',
                            g.strings[b] if b < len(g.strings) else ''))
    mats = []
    ops = set()
    for off, tn, _, _ in sorted(g.objects()):
        if tn == 'igGraphicsMaterial':
            mats.append({'textures': [], 'bools': []})
        elif tn == 'igGraphicsTexture' and mats:
            h = struct.unpack_from('<I', d, off + 0x28)[0]
            if h & 0x80000000 and (h & 0x7FFFFFFF) < len(handles):
                ref = handles[h & 0x7FFFFFFF][1]
                mats[-1]['textures'].append(ref)
        elif tn == 'igShaderConstantValueBool' and mats:
            mats[-1]['bools'].append(struct.unpack_from('<I', d, off + 0x18)[0])
        elif 'Draw' in tn:
            ops.add(tn.replace('igVfxDraw', '').replace('CVfxDraw', '').replace('Operator', ''))
    for m in mats:
        # VfxStandard bools, in declaration order: isSoftParticle,
        # softParticlePalettized, enableHaze, additive, premultiplied.
        # Distortion materials carry none.
        b = m.pop('bools')
        m['additive'] = bool(b[3]) if len(b) == 5 else None
        m['premultiplied'] = bool(b[4]) if len(b) == 5 else None
        m['shader'] = 'VfxStandard' if len(b) == 5 else 'other (distortion/decal)'
    models = [s for s in g.strings if s.lower().startswith('models:')]
    return mats, sorted(ops), models


def stage_vfx(char, out_root):
    out_dir = os.path.join(out_root, char, '_vfx')
    os.makedirs(out_dir, exist_ok=True)
    done = {}
    effects = {}
    for f in sorted(globmod.glob(os.path.join(VFX, char, '*.igz'))):
        name = os.path.splitext(os.path.basename(f))[0]
        try:
            mats, ops, models = read_effect(f)
        except Exception as exc:                          # noqa: BLE001
            print('FAIL vfx %s: %s' % (name, exc))
            continue
        layers = []
        for m in mats:
            for ref in m['textures']:
                layers.append({'png': convert_texture(ref, out_dir, done),
                               'role': igz_material.texture_role(ref),
                               'additive': m['additive'],
                               'premultiplied': m['premultiplied'],
                               'shader': m['shader'], 'ref': ref})
        effects[name] = {'source': f.replace('\\', '/'), 'draw_ops': ops,
                         'models': models, 'layers': layers}
    with open(os.path.join(out_dir, 'effects.json'), 'w') as fh:
        json.dump(effects, fh, indent=1)
    for junk in globmod.glob(os.path.join(out_dir, '*.dds')):
        os.remove(junk)
    ok = sum(1 for v in done.values() if v)
    print('OK   %-14s vfx: %d effects, %d/%d textures' % (char, len(effects), ok, len(done)))
    return effects


def main():
    argv = sys.argv[1:]
    if not argv:
        print(__doc__)
        return 2
    out_root = argv[0]
    do_props = '--vfx' not in argv
    do_vfx = '--props' not in argv
    all_stats = []
    if do_props:
        for char, prop, rel, purpose in PROPS:
            try:
                stats, msg = stage_prop(char, prop, rel, purpose, out_root)
                print(msg if stats else 'FAIL %s %s: %s' % (char, prop, msg))
                if stats:
                    all_stats.append(stats)
            except Exception as exc:                      # noqa: BLE001
                print('FAIL %s %s: %s' % (char, prop, exc))
        with open(os.path.join(out_root, '_props.json'), 'w') as fh:
            json.dump(all_stats, fh, indent=1)
    if do_vfx:
        for char in VFX_CHARS:
            stage_vfx(char, out_root)
    return 0


if __name__ == '__main__':
    sys.exit(main())
