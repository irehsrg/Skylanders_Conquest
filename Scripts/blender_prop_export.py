"""Blender side of stage_ability_props.py: <model>.json -> FBX + preview PNG.

    blender -b --factory-startup -P Scripts/blender_prop_export.py -- <outRoot>

Reads <outRoot>/_props.json (written by stage_ability_props.py) and, for every
prop folder, writes

    <model>.fbx           static mesh, materials named after the game's slots,
                          vertex colours kept (attribute "Col", RGBA)
    <model>_preview.png   textured three-quarter view. The red/green/blue bars
                          are the NATIVE +X/+Y/+Z axes and meet at the pivot.
    <model>_preview_top.png   same, from above

Frame. The game's model files are Z-up, +X forward, in the same units as the
actor files (what igz_actor.py calls inches). The hero FBX went
native -> glTF -> Blender, which lands them at Blender (y, -x, z) in metres
(x0.0254). Props get exactly the same transform here so a prop FBX and a hero
FBX share one frame and one scale: native +X (forward) ends up as +Y in Unreal,
the same as the heroes.
"""

import json
import math
import os
import sys

import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:]
out_root = argv[0]
INCH = 0.0254


def to_blender(p):
    return (p[1] * INCH, -p[0] * INCH, p[2] * INCH)


def to_blender_dir(n):
    return (n[1], -n[0], n[2])


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name, png, folder, cache):
    if name in cache:
        return cache[name]
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get('Principled BSDF')
    if png and os.path.isfile(os.path.join(folder, png)):
        tex = mat.node_tree.nodes.new('ShaderNodeTexImage')
        tex.image = bpy.data.images.load(os.path.join(folder, png))
        mat.node_tree.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])
    cache[name] = mat
    return mat


def build(folder, model):
    data = json.load(open(os.path.join(folder, model + '.json')))
    color_of = {m['slot']: m['color_png'] for m in data['materials']}
    verts, faces, uvs, nrms, cols, fmat = [], [], [], [], [], []
    names = []
    for g in data['groups']:
        base = len(verts)
        if g['material'] not in names:
            names.append(g['material'])
        mi = names.index(g['material'])
        n = len(g['positions'])
        verts += [to_blender(p) for p in g['positions']]
        uvs += g['uvs'] if len(g['uvs']) == n else [(0.0, 0.0)] * n
        nrms += ([to_blender_dir(x) for x in g['normals']]
                 if len(g['normals']) == n else [(0.0, 0.0, 1.0)] * n)
        cols += g['colors'] if g['colors'] else [(255, 255, 255, 255)] * n
        for t in g['tris']:
            if len({t[0], t[1], t[2]}) < 3:
                continue
            faces.append((base + t[0], base + t[1], base + t[2]))
            fmat.append(mi)
    me = bpy.data.meshes.new(model)
    me.from_pydata(verts, [], faces)
    me.validate(clean_customdata=False)
    cache = {}
    for nm in names:
        me.materials.append(material(nm, color_of.get(nm), folder, cache))
    # from_pydata may drop duplicate faces; map by polygon vertices
    ok = len(me.polygons) == len(faces)
    uv = me.uv_layers.new(name='UVMap')
    col = me.color_attributes.new(name='Col', type='BYTE_COLOR', domain='CORNER')
    for poly in me.polygons:
        if ok:
            poly.material_index = fmat[poly.index]
        for li in poly.loop_indices:
            vi = me.loops[li].vertex_index
            u, v = uvs[vi]
            uv.data[li].uv = (u, 1.0 - v)
            c = cols[vi]
            col.data[li].color = (c[0] / 255.0, c[1] / 255.0, c[2] / 255.0, c[3] / 255.0)
    try:
        me.normals_split_custom_set_from_vertices(nrms)
    except Exception as exc:                              # noqa: BLE001
        print('   custom normals failed: %s' % exc)
    ob = bpy.data.objects.new(model, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob, any(g['colors'] for g in data['groups'])


def axis_bars(length):
    """Three bars from the pivot along NATIVE +X/+Y/+Z (red/green/blue)."""
    out = []
    for name, native, rgb in (('X', (1, 0, 0), (1, 0.1, 0.1)),
                              ('Y', (0, 1, 0), (0.1, 0.9, 0.1)),
                              ('Z', (0, 0, 1), (0.2, 0.3, 1))):
        d = Vector(to_blender_dir(native))
        bpy.ops.mesh.primitive_cylinder_add(radius=length * 0.012, depth=length,
                                            location=d * length / 2)
        o = bpy.context.active_object
        o.rotation_euler = d.to_track_quat('Z', 'Y').to_euler()
        m = bpy.data.materials.new('axis' + name)
        m.diffuse_color = (rgb[0], rgb[1], rgb[2], 1)
        o.data.materials.append(m)
        out.append(o)
    return out


def setup_render():
    scene = bpy.context.scene
    scene.render.engine = 'BLENDER_WORKBENCH'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'TEXTURE'
    scene.display.shading.show_backface_culling = False
    scene.render.resolution_x = scene.render.resolution_y = 512
    scene.render.film_transparent = False
    scene.world = bpy.data.worlds.new('w')
    scene.world.color = (0.25, 0.27, 0.3)
    cam_data = bpy.data.cameras.new('cam')
    cam_data.type = 'ORTHO'
    cam = bpy.data.objects.new('cam', cam_data)
    scene.collection.objects.link(cam)
    scene.camera = cam
    return scene, cam, cam_data


def shot(scene, cam, cam_data, lo, hi, direction, path):
    c = (lo + hi) / 2
    span = max((hi - lo).length, 0.001)
    d = Vector(direction).normalized()
    cam.location = c + d * span * 3
    cam.rotation_euler = (c - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cam_data.ortho_scale = span * 1.1
    cam_data.clip_start = span * 0.01
    cam_data.clip_end = span * 10
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


props = json.load(open(os.path.join(out_root, '_props.json')))
for p in props:
    folder = os.path.join(out_root, p['character'], p['prop'])
    model = p['model']
    clear()
    ob, has_col = build(folder, model)
    bpy.context.view_layer.update()

    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(
        filepath=os.path.join(folder, model + '.fbx'), use_selection=True,
        object_types={'MESH'}, apply_scale_options='FBX_SCALE_ALL',
        bake_anim=False, path_mode='COPY', embed_textures=False,
        mesh_smooth_type='FACE', colors_type='SRGB' if has_col else 'NONE')

    pts = [Vector(v.co) for v in ob.data.vertices]
    lo = Vector((min(v.x for v in pts), min(v.y for v in pts), min(v.z for v in pts)))
    hi = Vector((max(v.x for v in pts), max(v.y for v in pts), max(v.z for v in pts)))
    # include the pivot so the axis bars are always in frame
    lo2 = Vector((min(lo.x, 0), min(lo.y, 0), min(lo.z, 0)))
    hi2 = Vector((max(hi.x, 0), max(hi.y, 0), max(hi.z, 0)))
    axis_bars(max((hi - lo).length * 0.45, 0.001))
    scene, cam, cam_data = setup_render()
    # native +X (forward) is Blender -Y: look from front-right-above
    shot(scene, cam, cam_data, lo2, hi2, (0.75, -1.0, 0.45),
         os.path.join(folder, model + '_preview.png'))
    shot(scene, cam, cam_data, lo2, hi2, (0.0, -0.001, 1.0),
         os.path.join(folder, model + '_preview_top.png'))
    print('PROP %s/%s -> fbx + previews (bbox m %s .. %s)' % (
        p['character'], p['prop'], [round(x, 3) for x in lo], [round(x, 3) for x in hi]))
print('DONE')
