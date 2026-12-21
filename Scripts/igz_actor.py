"""Skinned actor IGZ (+ its Havok .hka bundle) -> one animated, textured GLB.

Why this exists
---------------
`IgzModelConverter` writes actors as FBX with no skeleton, no skin weights, no
materials and no animation. This reads all four straight from the game data:

    actors/**/<Name>.igz           mesh, skin weights, bone palette, bone names
    anims/**/<Name>.hka            Havok skeleton + every clip   (hka_anim.py)
    materialInstances/<...>.igz    material slot -> texture refs (igz_material.py)
    textures/<ref>.igz             BC1/BC3 pixels                (igz_texture.py)

Facts this relies on (all checked against Rat_Melee, then the other actors)
-------------------------------------------------------------------------
* Vertex slot 6 = 4 x u8 blend weights (sum 255), slot 8 = 4 x u8 blend indices.
* Blend indices are relative to a PER-DRAW-CALL palette: `igModelDrawCallData`
  +0x60 holds (u16 palette offset, u16 palette count) into one int array owned
  by `igModelData` (count at +0xB8, pointer at +0xC8). Palette values are
  "blend matrix indices", which each `igSkeletonBone` carries at +0x1C
  (name string index at +0x10, parent at +0x18, translation at +0x20).
* `igModelDrawCallData` +0x40 is a material handle (index | 0x80000000) into
  EXNM, whose entries are (name string index, namespace string index).
* The IGZ is in INCHES, Havok is in METRES (x 0.0254). Z is up, +X is forward.
  The Havok reference pose equals the mesh bind pose: the IGZ's own inverse
  bind matrices are the inverse Havok reference world matrices, scaled.
* A second `hkaSkeleton` named `animTable` is not a skeleton at all: its "bone"
  names are the clip names, in clip order.

Output is glTF 2.0 binary, Y-up, metres, facing +Z, with PNGs embedded and also
written alongside. Blender/Unreal (Interchange) both read it.

Usage
-----
    python Scripts/igz_actor.py <outDir> <actor.igz> [--hka file.hka]
                                [--root <.../nx/Output>] [--fps 30]
                                [--clips idle,run,attack]   (substring filter)
                                [--bolt-ons auto|none|list|name,name,...]

Bolt-ons (2026-12-20)
---------------------
An actor IGZ is not always the whole character. Rigid parts are separate STATIC
models under `models/Characters/**`, attached to a bone at runtime by
`Scripts.BoltOnData` objects in `Characters/**/<Name>_CharacterData.igz`
(Spyro's horns and tail tip, Stealth Elf's daggers, Chompy Mage's staff).
The static model's vertices are in the bone's local space. `read_bolt_ons`
finds them and `build` skins each one 100% to its bone, so no bone is added.
  auto   every entry that names a default model; when several different models
         share one bone (upgrade variants) none is taken and a note says so
  list   print what the character data offers and exit
  a,b    exactly these model file names (default or alternate models)
"""

import glob as globmod
import json
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from igz_mesh import MeshReader, MeshError, _half          # noqa: E402
import igz_material                                        # noqa: E402
import hka_anim                                            # noqa: E402

INCH = 0.0254
SLOT_POS, SLOT_NRM, SLOT_UV, SLOT_WEIGHT, SLOT_INDEX = 0, 1, 5, 6, 8
# Z-up/+X-forward  ->  Y-up/+Z-forward  (x->z, y->x, z->y), a proper rotation.
ROOT_QUAT = [-0.5, -0.5, -0.5, 0.5]


def find_root(path):
    p = os.path.abspath(path)
    while True:
        parent = os.path.dirname(p)
        if os.path.basename(p).lower() == 'actors':
            return parent
        if parent == p:
            raise SystemExit('cannot find the Output root above %s' % path)
        p = parent


def find_hka(root, igz_path):
    """anims/<same relative path>.hka; else the largest same-named .hka."""
    rel = os.path.relpath(os.path.abspath(igz_path), os.path.join(root, 'actors'))
    cand = os.path.join(root, 'anims', os.path.splitext(rel)[0] + '.hka')
    best = cand if os.path.isfile(cand) else None
    name = os.path.splitext(os.path.basename(igz_path))[0]
    for p in globmod.glob(os.path.join(root, 'anims', '**', name + '.hka'), recursive=True):
        if best is None or os.path.getsize(p) > os.path.getsize(best):
            best = p
    return best


# --------------------------------------------------------------------------
# IGZ side
# --------------------------------------------------------------------------
def read_actor(path):
    data = open(path, 'rb').read()
    r = MeshReader(data)
    g, d = r.igz, data
    sec0 = g.descriptors[1][0]
    u32 = lambda o: struct.unpack_from('<I', d, o)[0]

    bones, palette, calls, ibm_at = [], [], [], None
    for off, tn, _, _ in g.objects():
        if tn == 'igSkeletonBone':
            nm, _, par, bm = struct.unpack_from('<IIii', d, off + 0x10)
            bones.append({'name': g.strings[nm] if nm < len(g.strings) else '?',
                          'parent': par, 'bm': bm})
        elif tn == 'igSkeleton2':
            ibm_at = sec0 + (u32(off + 0x28) & 0x07FFFFFF)
        elif tn == 'igModelData':
            n = u32(off + 0xB8)
            at = sec0 + (u32(off + 0xC8) & 0x07FFFFFF)
            if n and n < 100000:
                palette = list(struct.unpack_from('<%di' % n, d, at))
        elif tn == 'igModelDrawCallData':
            h = u32(off + 0x40)
            po, pc = struct.unpack_from('<2H', d, off + 0x60)
            calls.append({'handle': h & 0x7FFFFFFF if h & 0x80000000 else None,
                          'pal_off': po, 'pal_count': pc})

    exnm = g.fixups.get('EXNM')
    handles = []
    if exnm:
        at = exnm.offset + exnm.start_of_data
        for i in range(exnm.count):
            nm = u32(at + 8 * i)
            handles.append(g.strings[nm] if nm < len(g.strings) else '')
    # only material handles: EXNM can also name other externals
    mat_file = None
    dep = g.fixups.get('TDEP')
    if dep:
        for s in dep.strings:
            if '_materials' in s or 'materials' in s.lower():
                mat_file = s
                break

    meshes = []
    bufs = r.buffers()
    for i, m in enumerate(bufs):
        if not r.mesh_is_sane(m):
            print('   ! mesh %d failed the normal check, skipped' % i)
            continue
        vb, ib = m['vb'], m['ib']
        a = {x['slot']: x for x in vb['attrs']}
        n, stride, base = vb['count'], vb['stride'], vb['data']
        raw = np.frombuffer(d, dtype=np.uint8, count=n * stride, offset=base).reshape(n, stride)

        def col(slot, dtype, comps):
            o = a[slot]['offset']
            size = np.dtype(dtype).itemsize * comps
            return raw[:, o:o + size].copy().view(dtype).reshape(n, comps)

        pos = col(SLOT_POS, '<f4', 3)
        nrm = col(SLOT_NRM, '<f4', 3) if SLOT_NRM in a and a[SLOT_NRM]['size'] >= 12 else None
        uv = None
        if SLOT_UV in a and a[SLOT_UV]['size'] == 4:
            uv = col(SLOT_UV, '<f2', 2).astype(np.float32)
        elif SLOT_UV in a and a[SLOT_UV]['size'] == 8:
            uv = col(SLOT_UV, '<f4', 2)
        wts = col(SLOT_WEIGHT, 'u1', 4) if SLOT_WEIGHT in a and a[SLOT_WEIGHT]['size'] == 4 else None
        idx = col(SLOT_INDEX, 'u1', 4) if SLOT_INDEX in a and a[SLOT_INDEX]['size'] == 4 else None
        tris = np.zeros((0, 3), np.uint32)
        if ib is not None and ib['count'] >= 3:
            k = ib['count'] - ib['count'] % 3
            tris = np.frombuffer(d, dtype='<u2', count=k, offset=ib['data']).astype(np.uint32).reshape(-1, 3)
        call = calls[i] if i < len(calls) else {'handle': None, 'pal_off': 0, 'pal_count': 0}
        mat = handles[call['handle']] if call['handle'] is not None and call['handle'] < len(handles) else ''
        meshes.append({'pos': pos, 'nrm': nrm, 'uv': uv, 'wts': wts, 'idx': idx,
                       'tris': tris, 'call': call, 'material': mat})
    ibms = None
    if ibm_at is not None and bones:
        nb = max(b['bm'] for b in bones) + 1
        if nb > 0 and ibm_at + 64 * nb <= len(d):
            ibms = np.frombuffer(d, dtype='<f4', count=16 * nb, offset=ibm_at).reshape(nb, 4, 4).copy()
    return {'bones': bones, 'palette': palette, 'meshes': meshes, 'ibms': ibms,
            'mat_file': mat_file, 'strings': g.strings}


# --------------------------------------------------------------------------
# bolt-ons: rigid static models the game attaches to a bone at runtime
# --------------------------------------------------------------------------
def _norm(name):
    return re.sub(r'[^a-z0-9]', '', (name or '').lower())


def list_bolt_ons(root, name):
    """Every Scripts.BoltOnData in <Name>_CharacterData.igz, in file order.

    BoltOnData: +0x18 default model (string index), +0x30 alternate model
    (repose / upgrade), +0x20 pointer to a CBoltPoint.
    CBoltPoint: +0x10 rotation (3 x f32, degrees), +0x20 uniform scale,
    +0x24 offset (3 x f32, inches), +0x60 bone name (string index, with '_'
    where the skeleton has spaces).
    """
    from igz_parse import Igz
    hits = globmod.glob(os.path.join(root, 'Characters', '**', name + '_CharacterData.igz'),
                        recursive=True)
    if not hits:
        return []
    d = open(hits[0], 'rb').read()
    g = Igz(d)
    sec0 = g.descriptors[1][0]
    objs = dict((o[0], o[1]) for o in g.objects())
    u32 = lambda o: struct.unpack_from('<I', d, o)[0]

    def model(i):
        s = g.strings[i] if 0 < i < len(g.strings) else ''
        s = s.replace('\\', '/')
        return s if s.lower().startswith('models/') else None

    out = []
    for off in sorted(objs):
        if objs[off] != 'Scripts.BoltOnData':
            continue
        bp = sec0 + (u32(off + 0x20) & 0x07FFFFFF)
        if objs.get(bp) != 'CBoltPoint':
            continue
        bi = u32(bp + 0x60)
        e = {'model': model(u32(off + 0x18)), 'alt': model(u32(off + 0x30)),
             'bone': g.strings[bi] if 0 < bi < len(g.strings) else None,
             'rot': struct.unpack_from('<3f', d, bp + 0x10),
             'scale': struct.unpack_from('<f', d, bp + 0x20)[0],
             'offset': struct.unpack_from('<3f', d, bp + 0x24)}
        if (e['model'] or e['alt']) and e['bone'] and e not in out:
            out.append(e)
    return out


def read_bolt_ons(root, name, select='auto'):
    """-> (meshes ready to append to actor['meshes'], notes).

    Each mesh keeps its bone-local vertices and gets 'rigid' (the entry) and
    'mat_file'; `build` moves it onto the bone once the skeleton is known.
    """
    entries = list_bolt_ons(root, name)
    notes, picked = [], []
    if select == 'none' or not entries:
        return [], notes
    base = lambda p: os.path.basename(p).lower()
    if select == 'auto':
        by_bone = {}
        for e in entries:
            if e['model']:
                by_bone.setdefault(_norm(e['bone']), []).append(e)
        for es in by_bone.values():
            models = sorted(set(base(e['model']) for e in es))
            if len(models) > 1:
                notes.append('bolt-on: %s has %d candidate models (%s): none taken, choose with --bolt-ons'
                             % (es[0]['bone'], len(models), ', '.join(models)))
                continue
            picked.append((es[0], es[0]['model']))
    else:
        want = [w.strip().lower() for w in select.split(',') if w.strip()]
        seen = set()
        for e in entries:
            for path in (e['model'], e['alt']):
                key = (base(path), _norm(e['bone'])) if path else None
                if path and base(path) in want and key not in seen:
                    seen.add(key)
                    picked.append((e, path))
        for w in want:
            if w not in set(k[0] for k in seen):
                notes.append('bolt-on: %s is not in the character data' % w)
    meshes = []
    for e, path in picked:
        f = os.path.join(root, path + '.igz')
        if not os.path.isfile(f):
            notes.append('bolt-on: %s missing from the dump' % path)
            continue
        if any(abs(x) > 1e-3 for x in e['rot']):
            notes.append('bolt-on: %s has a bolt-point rotation %s, which is not decoded: skipped'
                         % (base(path), [round(x, 1) for x in e['rot']]))
            continue
        try:
            part = read_actor(f)
        except (MeshError, Exception) as ex:        # noqa: B014 - report, keep going
            notes.append('bolt-on: %s unreadable (%r)' % (base(path), ex))
            continue
        for m in part['meshes']:
            m['rigid'] = dict(e, file=os.path.basename(path))
            m['mat_file'] = part['mat_file']
            m['wts'] = m['idx'] = None
            meshes.append(m)
    return meshes, notes


# --------------------------------------------------------------------------
# materials / textures
# --------------------------------------------------------------------------
def resolve_textures(root, actor, out_dir):
    """-> {material slot name: png path or None}; converts what it needs.

    Bolt-on meshes bring their own material instance file, so resolve per file.
    """
    out, notes = {}, []
    files = []
    for m in actor['meshes']:
        mf = m.get('mat_file', actor['mat_file'])
        if mf not in files:
            files.append(mf)
    for mf in files:
        slots = sorted(set(m['material'] for m in actor['meshes']
                           if m.get('mat_file', actor['mat_file']) == mf and m['material'] not in out))
        o, n = _resolve_textures(root, mf, slots, out_dir)
        out.update(o)
        notes += n
    return out, notes


def _resolve_textures(root, mat_file, slots, out_dir):
    import igz_texture
    out = dict((s, None) for s in slots)
    if not mat_file:
        return out, []
    mpath = os.path.join(root, 'materialInstances', mat_file + '.igz')
    if not os.path.isfile(mpath):
        print('   ! material instance missing: %s' % mpath)
        return out, []
    info = igz_material.read_materials(mpath)
    tex_dir = os.path.join(root, 'textures')
    by_slot = dict((m['slot'], m) for m in info['materials'])
    colors = [m for m in info['materials'] if m['color']]
    notes = []

    def convert(ref, alpha=False):
        f = igz_material.texture_file(ref, tex_dir)
        if not f:
            return None
        msg = igz_texture.convert(f, out_dir, keep_alpha=alpha)
        if not msg.startswith('OK'):
            notes.append(msg)
            return None
        name = os.path.splitext(os.path.basename(f))[0].split('!')[-1].split('`')[0]
        return os.path.join(out_dir, name + '.png')

    def stem(m):
        return re.sub(r'_[a-zA-Z]$', '', m['asset']).lower()

    for s in slots:
        m = by_slot.get(s)
        pick = m if (m and m['color']) else None
        how = 'object order'
        # A slot with no textures of its own, or an unknown slot: fall back to
        # the colour map whose asset name is the longest one inside the slot name.
        named = [c for c in colors if stem(c) and stem(c).split('_', 1)[-1] in s.lower()]
        if named:
            best = max(named, key=lambda c: len(stem(c)))
            if pick is None or stem(pick).split('_', 1)[-1] not in s.lower():
                pick, how = best, 'name match'
        if pick is None and colors:
            pick, how = colors[0], 'FALLBACK first colour map'
        if pick is None:
            notes.append('slot %s: no colour map' % s)
            continue
        out[s] = convert(pick['color'])
        if pick.get('normal'):
            convert(pick['normal'])
        notes.append('slot %-40s -> %s (%s)' % (s, os.path.basename(out[s] or 'MISSING'), how))
    return out, notes


# --------------------------------------------------------------------------
# math
# --------------------------------------------------------------------------
def trs(t, q, s):
    x, y, z, w = q
    m = np.eye(4)
    m[:3, :3] = np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(s)
    m[:3, 3] = t
    return m


def mat_to_trs(m):
    t = m[:3, 3]
    r = m[:3, :3]
    tr = r[0, 0] + r[1, 1] + r[2, 2]
    if tr > 0:
        s = np.sqrt(tr + 1.0) * 2
        q = [(r[2, 1] - r[1, 2]) / s, (r[0, 2] - r[2, 0]) / s, (r[1, 0] - r[0, 1]) / s, 0.25 * s]
    elif r[0, 0] > r[1, 1] and r[0, 0] > r[2, 2]:
        s = np.sqrt(1.0 + r[0, 0] - r[1, 1] - r[2, 2]) * 2
        q = [0.25 * s, (r[0, 1] + r[1, 0]) / s, (r[0, 2] + r[2, 0]) / s, (r[2, 1] - r[1, 2]) / s]
    elif r[1, 1] > r[2, 2]:
        s = np.sqrt(1.0 + r[1, 1] - r[0, 0] - r[2, 2]) * 2
        q = [(r[0, 1] + r[1, 0]) / s, 0.25 * s, (r[1, 2] + r[2, 1]) / s, (r[0, 2] - r[2, 0]) / s]
    else:
        s = np.sqrt(1.0 + r[2, 2] - r[0, 0] - r[1, 1]) * 2
        q = [(r[0, 2] + r[2, 0]) / s, (r[1, 2] + r[2, 1]) / s, 0.25 * s, (r[1, 0] - r[0, 1]) / s]
    return list(map(float, t)), list(map(float, q))


# --------------------------------------------------------------------------
# GLB
# --------------------------------------------------------------------------
class Glb(object):
    def __init__(self):
        self.bin = bytearray()
        self.j = {'asset': {'version': '2.0', 'generator': 'igz_actor.py'},
                  'bufferViews': [], 'accessors': [], 'nodes': [], 'meshes': [],
                  'skins': [], 'animations': [], 'materials': [], 'textures': [],
                  'images': [], 'samplers': [{'magFilter': 9729, 'minFilter': 9987}],
                  'scenes': [{'nodes': []}], 'scene': 0}

    def view(self, raw, target=None):
        while len(self.bin) % 4:
            self.bin.append(0)
        v = {'buffer': 0, 'byteOffset': len(self.bin), 'byteLength': len(raw)}
        if target:
            v['target'] = target
        self.bin += raw
        self.j['bufferViews'].append(v)
        return len(self.j['bufferViews']) - 1

    def acc(self, arr, ctype, typ, target=None, minmax=False, normalized=False):
        arr = np.ascontiguousarray(arr)
        a = {'bufferView': self.view(arr.tobytes(), target), 'componentType': ctype,
             'count': int(arr.shape[0]), 'type': typ}
        if normalized:
            a['normalized'] = True
        if minmax:
            flat = arr.reshape(arr.shape[0], -1)
            a['min'] = [float(x) for x in flat.min(axis=0)]
            a['max'] = [float(x) for x in flat.max(axis=0)]
        self.j['accessors'].append(a)
        return len(self.j['accessors']) - 1

    def save(self, path):
        j = dict((k, v) for k, v in self.j.items() if v or k in ('asset', 'scene'))
        while len(self.bin) % 4:
            self.bin.append(0)
        j['buffers'] = [{'byteLength': len(self.bin)}]
        js = json.dumps(j, separators=(',', ':')).encode()
        js += b' ' * (-len(js) % 4)
        with open(path, 'wb') as fh:
            fh.write(struct.pack('<4sII', b'glTF', 2, 28 + len(js) + len(self.bin)))
            fh.write(struct.pack('<I4s', len(js), b'JSON') + js)
            fh.write(struct.pack('<I4s', len(self.bin), b'BIN\0') + bytes(self.bin))


def build(out_dir, igz_path, hka_path=None, root=None, fps=30.0, clip_filter=None, bolt_ons='auto'):
    name = os.path.splitext(os.path.basename(igz_path))[0]
    root = root or find_root(igz_path)
    os.makedirs(out_dir, exist_ok=True)
    report = {'name': name, 'source': igz_path}
    actor = read_actor(igz_path)
    if not actor['meshes']:
        raise SystemExit('%s: no readable meshes' % name)
    bolt_meshes, bolt_notes = read_bolt_ons(root, name, bolt_ons)
    # a bolt-on slot that shares a name with a body slot is a different material
    taken = set(m['material'] for m in actor['meshes'])
    for m in bolt_meshes:
        if m['material'] in taken or not m['material']:
            m['material'] = '%s_%s' % (os.path.splitext(m['rigid']['file'])[0], m['material'] or 'mat')
    if hka_path is None:
        hka_path = find_hka(root, igz_path)
    report['hka'] = hka_path

    # ---- skeleton -------------------------------------------------------
    bundle, skel = None, None
    clip_names = []
    if hka_path:
        bundle = hka_anim.Bundle(hka_path)
        real = [s for s in bundle.skeletons if s.name != 'animTable' and s.ref]
        table = [s for s in bundle.skeletons if s.name == 'animTable']
        if real:
            skel = max(real, key=lambda s: len(s.bones))
        if table:
            clip_names = table[0].bones
    igz_named = [b for b in actor['bones'] if b['bm'] >= 0]
    if skel is not None:
        names = list(skel.bones)
        parents = list(skel.parents)
        local = [trs(t, q, s) for t, q, s in skel.ref]
        local_trs = [(list(t), list(q), list(s)) for t, q, s in skel.ref]
        report['skeleton_source'] = 'havok'
    else:
        # No Havok bundle: rebuild the bind pose from the IGZ inverse bind matrices.
        names = [b['name'] for b in actor['bones']]
        parents = [b['parent'] for b in actor['bones']]
        world = []
        for b in actor['bones']:
            if b['bm'] >= 0 and actor['ibms'] is not None:
                m = np.linalg.inv(actor['ibms'][b['bm']].T.astype(np.float64))
                m[:3, 3] *= INCH
            else:
                m = np.eye(4)
            world.append(m)
        local = [world[i] if parents[i] < 0 else np.linalg.inv(world[parents[i]]) @ world[i]
                 for i in range(len(names))]
        local_trs = []
        for m in local:
            t, q = mat_to_trs(m)
            local_trs.append((t, q, [1, 1, 1]))
        report['skeleton_source'] = 'igz inverse bind matrices (no .hka found)'
    world = []
    for i, m in enumerate(local):
        world.append(m if parents[i] < 0 else world[parents[i]] @ m)
    name_to_joint = dict((n, i) for i, n in enumerate(names))
    bm_to_joint = {}
    missing = []
    for b in actor['bones']:
        if b['bm'] < 0:
            continue
        if b['name'] in name_to_joint:
            bm_to_joint[b['bm']] = name_to_joint[b['name']]
        else:
            missing.append(b['name'])
    report['bones'] = len(names)
    report['igz_bones'] = len(igz_named)
    report['igz_bones_missing_in_hka'] = missing

    # ---- bolt-ons: bone-local static meshes -> model space, rigid on one bone
    norm_joint = dict((_norm(n), i) for i, n in enumerate(names))
    report['body_vertices'] = int(sum(len(m['pos']) for m in actor['meshes']))
    report['body_triangles'] = int(sum(len(m['tris']) for m in actor['meshes']))
    for m in bolt_meshes:
        e = m['rigid']
        j = norm_joint.get(_norm(e['bone']))
        if j is None:
            bolt_notes.append('bolt-on: %s: bone %s is not in the skeleton, skipped' % (e['file'], e['bone']))
            continue
        bolt_notes.append('bolt-on: %s on %s, %d verts, %d tris (scale %.2f, offset %s)' % (
            e['file'], names[j], len(m['pos']), len(m['tris']), e['scale'],
            [round(x, 2) for x in e['offset']]))
        w = world[j]
        rot = w[:3, :3]
        local = m['pos'].astype(np.float64) * e['scale'] + np.array(e['offset'], np.float64)
        m['pos'] = (local @ rot.T + w[:3, 3] / INCH).astype(np.float32)     # back to inches
        if m['nrm'] is not None:
            m['nrm'] = (m['nrm'].astype(np.float64) @ rot.T).astype(np.float32)
        m['fixed_joint'] = j
        actor['meshes'].append(m)
    report['bolt_ons'] = [n for i, n in enumerate(bolt_notes) if n not in bolt_notes[:i]]

    # cross-check: IGZ inverse bind == inverse Havok reference world
    if skel is not None and actor['ibms'] is not None:
        worst = 0.0
        for b in igz_named:
            j = bm_to_joint.get(b['bm'])
            if j is None:
                continue
            ig = actor['ibms'][b['bm']].T.astype(np.float64)
            ig[:3, 3] *= INCH
            worst = max(worst, float(np.abs(ig - np.linalg.inv(world[j])).max()))
        report['bind_pose_max_abs_diff_vs_igz'] = round(worst, 5)

    g = Glb()
    J = g.j
    # node 0 = armature wrapper, 1..N = bones, N+1 = mesh
    J['nodes'].append({'name': name + '_Armature', 'rotation': ROOT_QUAT, 'children': []})
    for i, n in enumerate(names):
        t, q, s = local_trs[i]
        node = {'name': n, 'translation': [float(x) for x in t],
                'rotation': [float(x) for x in q]}
        if any(abs(float(x) - 1.0) > 1e-4 for x in s):
            node['scale'] = [float(x) for x in s]
        J['nodes'].append(node)
    for i, p in enumerate(parents):
        J['nodes'][0 if p < 0 else p + 1].setdefault('children', []).append(i + 1)
    ibm = np.stack([np.linalg.inv(w).T for w in world]).astype(np.float32)   # column-major
    J['skins'].append({'joints': list(range(1, len(names) + 1)),
                       'inverseBindMatrices': g.acc(ibm.reshape(-1, 16), 5126, 'MAT4'),
                       'skeleton': 0})

    # ---- materials ------------------------------------------------------
    tex, notes = resolve_textures(root, actor, out_dir)
    report['materials'] = notes
    mat_index = {}
    for slot in sorted(tex):
        m = {'name': slot or 'Default', 'doubleSided': True,
             'pbrMetallicRoughness': {'metallicFactor': 0.0, 'roughnessFactor': 0.8}}
        png = tex[slot]
        if png and os.path.isfile(png):
            raw = open(png, 'rb').read()
            J['images'].append({'bufferView': g.view(raw), 'mimeType': 'image/png',
                                'name': os.path.splitext(os.path.basename(png))[0]})
            J['textures'].append({'source': len(J['images']) - 1, 'sampler': 0})
            m['pbrMetallicRoughness']['baseColorTexture'] = {'index': len(J['textures']) - 1}
        mat_index[slot] = len(J['materials'])
        J['materials'].append(m)

    # ---- mesh -----------------------------------------------------------
    prims = []
    total_v = total_t = 0
    lo, hi = np.full(3, 1e30), np.full(3, -1e30)
    pal = actor['palette']
    unweighted = 0
    for mi, m in enumerate(actor['meshes']):
        n = len(m['pos'])
        pos = (m['pos'].astype(np.float64) * INCH).astype(np.float32)
        lo, hi = np.minimum(lo, pos.min(axis=0)), np.maximum(hi, pos.max(axis=0))
        tris = m['tris']
        call = m['call']
        if 'fixed_joint' in m:
            joints = np.full((n, 4), 0, np.int64)
            joints[:, 0] = m['fixed_joint']
            w = np.zeros((n, 4), np.float32)
            w[:, 0] = 1.0
        elif m['idx'] is not None and m['wts'] is not None and pal:
            if int(m['idx'].max()) >= max(1, call['pal_count']):
                print('   ! mesh %d: blend index %d outside its %d-entry palette' % (
                    mi, int(m['idx'].max()), call['pal_count']))
            w = m['wts'].astype(np.float32)
            gi = np.clip(m['idx'].astype(np.int64) + call['pal_off'], 0, len(pal) - 1)
            bm = np.array(pal, dtype=np.int64)[gi]
            lut = np.zeros(max(max(pal), max(bm_to_joint) if bm_to_joint else 0) + 2, dtype=np.int64)
            for k, v in bm_to_joint.items():
                lut[k] = v
            joints = lut[bm]
            joints[w == 0] = 0
            s = w.sum(axis=1, keepdims=True)
            unweighted += int((s == 0).sum())
            s[s == 0] = 1
            w = w / s
        else:
            joints = np.zeros((n, 4), np.int64)
            if pal and call['pal_count']:
                joints[:, 0] = bm_to_joint.get(pal[call['pal_off']], 0)
            w = np.zeros((n, 4), np.float32)
            w[:, 0] = 1.0
        # winding: make geometric normals agree with the stored vertex normals
        if m['nrm'] is not None and len(tris):
            a, b, c = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
            fn = np.cross(b - a, c - a)
            vn = m['nrm'][tris[:, 0]] + m['nrm'][tris[:, 1]] + m['nrm'][tris[:, 2]]
            if float((np.einsum('ij,ij->i', fn, vn) < 0).mean()) > 0.5:
                tris = tris[:, ::-1]
        attrs = {'POSITION': g.acc(pos, 5126, 'VEC3', 34962, minmax=True),
                 'JOINTS_0': g.acc(joints.astype(np.uint16), 5123, 'VEC4', 34962),
                 'WEIGHTS_0': g.acc(w.astype(np.float32), 5126, 'VEC4', 34962)}
        if m['nrm'] is not None:
            nr = m['nrm'].astype(np.float32)
            ln = np.linalg.norm(nr, axis=1, keepdims=True)
            ln[ln == 0] = 1
            attrs['NORMAL'] = g.acc(nr / ln, 5126, 'VEC3', 34962)
        if m['uv'] is not None:
            attrs['TEXCOORD_0'] = g.acc(m['uv'].astype(np.float32), 5126, 'VEC2', 34962)
        prim = {'attributes': attrs, 'material': mat_index[m['material']],
                'indices': g.acc(tris.reshape(-1, 1).astype(np.uint32), 5125, 'SCALAR', 34963)}
        prims.append(prim)
        total_v += n
        total_t += len(tris)
    J['meshes'].append({'name': name, 'primitives': prims})
    J['nodes'].append({'name': name, 'mesh': 0, 'skin': 0})
    J['scenes'][0]['nodes'] = [0, len(J['nodes']) - 1]
    report.update({'vertices': total_v, 'triangles': total_t, 'draw_calls': len(prims),
                   'unweighted_vertices': unweighted,
                   'bbox_min_m_zup': [round(float(x), 3) for x in lo],
                   'bbox_max_m_zup': [round(float(x), 3) for x in hi]})

    # ---- animation ------------------------------------------------------
    clips = []
    if bundle is not None and skel is not None:
        for ci, a in enumerate(bundle.animations):
            cname = clip_names[ci] if ci < len(clip_names) else 'clip_%02d' % ci
            if clip_filter and not any(f in cname.lower() for f in clip_filter):
                continue
            if a.cls != 'hkaSplineCompressedAnimation' or not a.track_to_bone:
                continue
            if a.n_tracks <= 2:
                continue                # 2-track stubs: an unused placeholder clip
            try:
                times, tracks = a.sample(fps)
            except Exception as e:          # keep going; report it
                clips.append({'name': cname, 'error': repr(e)})
                continue
            tacc = g.acc(np.array(times, np.float32).reshape(-1, 1), 5126, 'SCALAR', minmax=True)
            samplers, channels = [], []
            seen = set()
            for ti, bone in enumerate(a.track_to_bone[:a.n_tracks]):
                if bone < 0 or bone >= len(names) or bone in seen:
                    continue
                seen.add(bone)
                keys = tracks[ti]
                T = np.array([k[0] for k in keys], np.float32)
                R = np.array([k[1] for k in keys], np.float32)
                S = np.array([k[2] for k in keys], np.float32)
                for i in range(1, len(R)):              # keep quaternions on one hemisphere
                    if float(np.dot(R[i], R[i - 1])) < 0:
                        R[i] = -R[i]
                for path, arr, typ in (('translation', T, 'VEC3'), ('rotation', R, 'VEC4'),
                                       ('scale', S, 'VEC3')):
                    if path == 'scale' and float(np.abs(S - 1.0).max()) < 1e-3:
                        continue
                    samplers.append({'input': tacc, 'output': g.acc(arr, 5126, typ),
                                     'interpolation': 'LINEAR'})
                    channels.append({'sampler': len(samplers) - 1,
                                     'target': {'node': bone + 1, 'path': path}})
            J['animations'].append({'name': cname, 'samplers': samplers, 'channels': channels})
            clips.append({'name': cname, 'duration': round(a.duration, 3),
                          'tracks': a.n_tracks, 'full_body': a.n_tracks >= len(names) * 0.8})
    report['clips'] = clips
    out = os.path.join(out_dir, name + '.glb')
    g.save(out)
    report['glb'] = out
    with open(os.path.join(out_dir, name + '_report.json'), 'w') as fh:
        json.dump(report, fh, indent=1)
    return report


def main():
    argv = sys.argv[1:]
    if len(argv) < 2:
        print(__doc__)
        return 2
    opts = {'--hka': None, '--root': None, '--fps': '30', '--clips': None, '--bolt-ons': 'auto'}
    pos = []
    i = 0
    while i < len(argv):
        if argv[i] in opts:
            opts[argv[i]] = argv[i + 1]
            i += 2
        else:
            pos.append(argv[i])
            i += 1
    out_dir = pos[0]
    for p in pos[1:]:
        if opts['--bolt-ons'] == 'list':
            nm = os.path.splitext(os.path.basename(p))[0]
            for e in list_bolt_ons(opts['--root'] or find_root(p), nm):
                print('%s: bone %-26s default %-34s alt %-34s scale %.2f offset %s rot %s' % (
                    nm, e['bone'], os.path.basename(e['model'] or '-'), os.path.basename(e['alt'] or '-'),
                    e['scale'], [round(x, 2) for x in e['offset']], [round(x, 1) for x in e['rot']]))
            continue
        filt = [s.strip().lower() for s in opts['--clips'].split(',')] if opts['--clips'] else None
        rep = build(os.path.join(out_dir, os.path.splitext(os.path.basename(p))[0]) if len(pos) > 2 else out_dir,
                    p, opts['--hka'], opts['--root'], float(opts['--fps']), filt, opts['--bolt-ons'])
        ok = [c for c in rep['clips'] if 'error' not in c]
        print('%s: %d verts, %d tris, %d bones (%s), %d clips (%d failed), bind diff %s' % (
            rep['name'], rep['vertices'], rep['triangles'], rep['bones'],
            rep['skeleton_source'], len(ok), len(rep['clips']) - len(ok),
            rep.get('bind_pose_max_abs_diff_vs_igz')))
        print('   bbox (m, Z-up) %s .. %s' % (rep['bbox_min_m_zup'], rep['bbox_max_m_zup']))
        if rep['igz_bones_missing_in_hka']:
            print('   ! IGZ bones with no Havok bone: %s' % rep['igz_bones_missing_in_hka'])
        for n in rep['materials'] + rep.get('bolt_ons', []):
            print('   ' + n)
        print('   -> %s' % rep['glb'])
    return 0


if __name__ == '__main__':
    sys.exit(main())
