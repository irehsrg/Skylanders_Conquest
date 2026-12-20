"""Blender side of the actor pipeline: GLB (from igz_actor.py) -> FBX + previews.

    blender -b --factory-startup -P Scripts/blender_actor_export.py -- \
        <actor.glb> <outDir> [--clips idle,run,attack,death] [--no-fbx]

Writes
    <outDir>/<Name>.fbx                    skinned mesh + skeleton, no animation
    <outDir>/anims/<Name>@<clip>.fbx       skeleton + one baked clip each
    <outDir>/preview/<Name>_<pose>.png     flat-lit renders: bind pose + one frame
                                           from the middle of each preview clip

The previews are the point: they show the mesh skinned by the DECODED Havok
animation, so a wrong bone mapping, a wrong clip name or a bad quaternion decode
is visible at a glance.
"""

import math
import os
import sys

import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:]
glb, out_dir = argv[0], argv[1]
want = None
if '--clips' in argv:
    want = [s.strip().lower() for s in argv[argv.index('--clips') + 1].split(',')]
do_fbx = '--no-fbx' not in argv
name = os.path.splitext(os.path.basename(glb))[0]
os.makedirs(os.path.join(out_dir, 'preview'), exist_ok=True)
os.makedirs(os.path.join(out_dir, 'anims'), exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.render.fps = 30          # igz_actor.py samples clips at 30 fps
bpy.ops.import_scene.gltf(filepath=glb)
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
meshes = [o for o in bpy.data.objects if o.type == 'MESH'
          and any(m.type == 'ARMATURE' for m in o.modifiers)]
# the glTF importer adds an unskinned icosphere as a custom bone shape; drop it
for o in [o for o in bpy.data.objects if o.type == 'MESH' and o not in meshes]:
    bpy.data.objects.remove(o, do_unlink=True)
actions = list(bpy.data.actions)
print('IMPORTED %s: %d mesh objects, %d bones, %d actions' % (
    name, len(meshes), len(arm.data.bones), len(actions)))


def set_action(act):
    if arm.animation_data is None:
        arm.animation_data_create()
    # Reset the pose FIRST, every time. A channel the next clip does not animate
    # keeps whatever the previous clip left in it, so one clip's bone scaling
    # (Kaos' big-head move: head x26) was baked into every clip exported after it.
    arm.animation_data.action = None
    for pb in arm.pose.bones:
        pb.location = (0, 0, 0)
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.rotation_euler = (0, 0, 0)
        pb.scale = (1, 1, 1)
    arm.animation_data.action = act
    if act is not None and hasattr(arm.animation_data, 'action_slot') and getattr(act, 'slots', None):
        try:
            arm.animation_data.action_slot = act.slots[0]
        except Exception as e:
            print('slot assign failed', e)
    if act is None:
        for pb in arm.pose.bones:
            pb.location = (0, 0, 0)
            pb.rotation_quaternion = (1, 0, 0, 0)
            pb.rotation_euler = (0, 0, 0)
            pb.scale = (1, 1, 1)


def world_bbox():
    dg = bpy.context.evaluated_depsgraph_get()
    lo, hi = Vector((1e9,) * 3), Vector((-1e9,) * 3)
    for o in meshes:
        ev = o.evaluated_get(dg)
        me = ev.to_mesh()
        for v in me.vertices:
            w = ev.matrix_world @ v.co
            for i in range(3):
                lo[i], hi[i] = min(lo[i], w[i]), max(hi[i], w[i])
        ev.to_mesh_clear()
    return lo, hi


# ---- render setup ------------------------------------------------------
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

set_action(None)
bpy.context.view_layer.update()
lo0, hi0 = world_bbox()
size0 = hi0 - lo0
print('BBOX bind (blender Z-up, m): %s .. %s' % (
    [round(x, 3) for x in lo0], [round(x, 3) for x in hi0]))


def render(tag, lo, hi):
    c = (lo + hi) / 2
    span = max((hi - lo).length, 0.01)
    # three-quarter front view; the model faces -Y in Blender after glTF import
    d = Vector((0.75, -1.0, 0.45)).normalized()
    cam.location = c + d * span * 3
    cam.rotation_euler = (c - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cam_data.ortho_scale = span * 1.05
    cam_data.clip_end = span * 10
    scene.render.filepath = os.path.join(out_dir, 'preview', '%s_%s.png' % (name, tag))
    bpy.ops.render.render(write_still=True)


render('bind', lo0, hi0)

by_name = dict((a.name.lower(), a) for a in actions)
preview = []
for key in (want or ['idle', 'run', 'walk', 'attack', 'death', 'takehit']):
    # exact name first, then the shortest action containing the key
    hit = by_name.get(key) or next(iter(sorted(
        (a for n, a in by_name.items() if key in n), key=lambda a: len(a.name))), None)
    if hit and hit not in preview:
        preview.append(hit)

for act in preview:
    set_action(act)
    f0, f1 = act.frame_range
    for tag, fr in (('mid', (f0 + f1) / 2), ('end', f1)):
        if tag == 'end' and 'death' not in act.name.lower():
            continue
        scene.frame_set(int(round(fr)))
        bpy.context.view_layer.update()
        lo, hi = world_bbox()
        print('POSE %s@%s frame %d bbox %s .. %s' % (
            act.name, tag, int(round(fr)), [round(x, 2) for x in lo], [round(x, 2) for x in hi]))
        # frame on the union with the bind box so scale is comparable
        lo2 = Vector([min(a, b) for a, b in zip(lo, lo0)])
        hi2 = Vector([max(a, b) for a, b in zip(hi, hi0)])
        render('%s_%s' % (act.name, tag), lo2, hi2)

# ---- FBX ---------------------------------------------------------------
if do_fbx:
    common = dict(use_selection=True, add_leaf_bones=False, apply_scale_options='FBX_SCALE_ALL',
                  bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
                  bake_anim_simplify_factor=0.0, path_mode='COPY', embed_textures=False,
                  mesh_smooth_type='FACE')
    set_action(None)
    scene.frame_set(0)
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(filepath=os.path.join(out_dir, name + '.fbx'),
                             object_types={'ARMATURE', 'MESH'}, bake_anim=False, **common)
    print('FBX mesh -> %s.fbx' % name)
    export = actions if want is None else [a for a in actions if any(k in a.name.lower() for k in want)]
    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    for act in export:
        set_action(act)
        f0, f1 = act.frame_range
        scene.frame_start, scene.frame_end = int(f0), int(math.ceil(f1))
        bpy.ops.export_scene.fbx(
            filepath=os.path.join(out_dir, 'anims', '%s@%s.fbx' % (name, act.name)),
            object_types={'ARMATURE'}, bake_anim=True, **common)
    print('FBX anims: %d' % len(export))
print('DONE')
