# Imports real Skylanders ENEMIES (converted straight from the game dump by
# Scripts/igz_actor.py + blender_actor_export.py) as skeletal meshes with their
# own decoded animations and textures.
#
#   <SRC>/<Name>/<Name>.fbx              skinned mesh + skeleton
#   <SRC>/<Name>/anims/<Name>@<clip>.fbx one clip each
#   <SRC>/<Name>/*_C.png, *_N.png        textures
#   <SRC>/<Name>/<Name>_report.json      slot -> texture mapping
#
# -> /Game/Characters/<Name>/{Models,Animations,Textures,Materials}
#
# Must run inside the live editor (materials need the renderer to compile):
#   exec(open(r"<project>/Scripts/ImportEnemies.py").read())
# Env SKY_ENEMIES="A,B" limits which ones; SKY_ENEMY_SRC overrides the source dir.
import json
import os

import unreal

SRC = os.environ.get("SKY_ENEMY_SRC", "D:/SkylandersExtract/converted/enemies")
NAMES = [n for n in os.environ.get(
    "SKY_ENEMIES",
    "Chompy_Minion,Troll_Blaster,Rat_Brute,Troll_Brute,CastleHeavy,Zapper_Heavy,Rat_Melee").split(",") if n.strip()]
MASTER_DIR = "/Game/Characters/Enemies"
MASTER = MASTER_DIR + "/M_EnemyBody"

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def master_material():
    """Lit, skinned, one colour texture + one normal map, both parameters."""
    if eal.does_asset_exist(MASTER):
        return eal.load_asset(MASTER)
    mat = tools.create_asset("M_EnemyBody", MASTER_DIR, unreal.Material, unreal.MaterialFactoryNew())
    col = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -500, -200)
    col.set_editor_property("parameter_name", "Color")
    mel.connect_material_property(col, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    nrm = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -500, 200)
    nrm.set_editor_property("parameter_name", "Normal")
    nrm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    flat = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
    if flat:
        nrm.set_editor_property("texture", flat)
    mel.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 420)
    rough.set_editor_property("r", 0.75)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mat.set_editor_property("used_with_skeletal_mesh", True)  # else it renders gray on characters
    mel.recompile_material(mat)
    eal.save_asset(MASTER)
    return mat


def fbx_task(path, dest, options):
    task = unreal.AssetImportTask()
    task.set_editor_property("automated", True)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("filename", path)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", options)
    return task


def import_mesh(path, dest):
    o = unreal.FbxImportUI()
    o.set_editor_property("import_mesh", True)
    o.set_editor_property("import_as_skeletal", True)
    o.set_editor_property("import_animations", False)
    o.set_editor_property("import_materials", False)
    o.set_editor_property("import_textures", False)
    o.set_editor_property("create_physics_asset", True)
    o.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    tools.import_asset_tasks([fbx_task(path, dest, o)])


def import_anim(path, dest, skeleton, clip):
    o = unreal.FbxImportUI()
    o.set_editor_property("import_mesh", False)
    o.set_editor_property("import_animations", True)
    o.set_editor_property("import_materials", False)
    o.set_editor_property("import_textures", False)
    o.set_editor_property("import_as_skeletal", False)
    o.set_editor_property("skeleton", skeleton)
    o.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    data = o.get_editor_property("anim_sequence_import_data")
    if data:
        data.set_editor_property("import_bone_tracks", True)
        data.set_editor_property("remove_redundant_keys", False)
    task = fbx_task(path, dest, o)
    task.set_editor_property("destination_name", clip)
    try:
        tools.import_asset_tasks([task])
    except RuntimeError as e:
        unreal.log_warning("ENEMY anim %s: %s" % (clip, e))
    made = [str(p) for p in task.get_editor_property("imported_object_paths")]
    # The importer may name the asset after the FBX take instead; put it at <clip>.
    want = dest + "/" + clip
    for p in made:
        pkg = p.split(".")[0]
        if pkg != want and not eal.does_asset_exist(want):
            eal.rename_asset(pkg, want)
    return eal.does_asset_exist(want)


def import_texture(path, dest):
    task = unreal.AssetImportTask()
    task.set_editor_property("automated", True)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("filename", path)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
    if not paths:
        return None
    tex = unreal.load_asset(paths[0])
    if tex and os.path.splitext(path)[0].lower().endswith("_n"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        eal.save_asset(paths[0].split(".")[0])
    return tex


master = master_material()
registry = unreal.AssetRegistryHelpers.get_asset_registry()

for name in NAMES:
    folder = "%s/%s" % (SRC, name)
    base = "/Game/Characters/" + name
    if not os.path.isfile("%s/%s.fbx" % (folder, name)):
        unreal.log_warning("ENEMY %s: no FBX in %s" % (name, folder))
        continue

    import_mesh("%s/%s.fbx" % (folder, name), base + "/Models")
    registry.scan_paths_synchronous([base], True)
    skeleton = mesh = None
    for a in registry.get_assets_by_path(base + "/Models", recursive=True):
        cls = str(a.asset_class_path.asset_name)
        if cls == "Skeleton":
            skeleton = a.get_asset()
        elif cls == "SkeletalMesh":
            mesh = a.get_asset()
    if not skeleton or not mesh:
        unreal.log_warning("ENEMY %s: mesh import produced no skeleton/mesh" % name)
        continue

    # Textures, keyed by lower-case file stem
    textures = {}
    for f in sorted(os.listdir(folder)):
        if f.lower().endswith(".png") and not f.startswith("_"):
            tex = import_texture("%s/%s" % (folder, f), base + "/Textures")
            if tex:
                textures[os.path.splitext(f)[0].lower()] = tex

    # Slot -> colour texture, from the converter's report ("slot <name> -> <file> (...)")
    slot_tex = []
    try:
        report = json.load(open("%s/%s_report.json" % (folder, name)))
        for line in report.get("materials", []):
            left, right = line.split("->", 1)
            slot_tex.append((left.replace("slot", "", 1).strip().lower(),
                             os.path.splitext(right.split()[0])[0].lower()))
    except Exception as e:  # noqa: BLE001
        unreal.log_warning("ENEMY %s: report unreadable: %s" % (name, e))

    new_mats = []
    for i, sm in enumerate(mesh.get_editor_property("materials")):
        slot = str(sm.get_editor_property("material_slot_name"))
        stem = None
        for sname, tstem in slot_tex:
            if sname and (slot.lower().startswith(sname) or sname.startswith(slot.lower())):
                stem = tstem
                break
        if stem is None and i < len(slot_tex):
            stem = slot_tex[i][1]
        if stem is None and slot_tex:
            stem = slot_tex[0][1]
        mi_name = "MI_%s_%d" % (name, i)
        mi_path = base + "/Materials/" + mi_name
        mi = eal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else tools.create_asset(
            mi_name, base + "/Materials", unreal.MaterialInstanceConstant,
            unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property("parent", master)
        col = textures.get(stem) if stem else None
        if col:
            mel.set_material_instance_texture_parameter_value(mi, "Color", col)
            nrm = textures.get(stem[:-2] + "_n") if stem.endswith("_c") else None
            if nrm:
                mel.set_material_instance_texture_parameter_value(mi, "Normal", nrm)
        eal.save_asset(mi_path)
        out = unreal.SkeletalMaterial()
        out.set_editor_property("material_interface", mi)
        out.set_editor_property("material_slot_name", sm.get_editor_property("material_slot_name"))
        new_mats.append(out)
        unreal.log("ENEMY %s slot %d '%s' -> %s" % (name, i, slot, stem))
    mesh.set_editor_property("materials", new_mats)
    eal.save_loaded_asset(mesh)

    clips = 0
    anim_dir = folder + "/anims"
    for f in sorted(os.listdir(anim_dir)) if os.path.isdir(anim_dir) else []:
        if f.lower().endswith(".fbx") and "@" in f:
            clip = os.path.splitext(f)[0].split("@", 1)[1]
            if import_anim("%s/%s" % (anim_dir, f), base + "/Animations", skeleton, clip):
                clips += 1

    b = mesh.get_bounds()
    unreal.log("ENEMY %s done: slots=%d clips=%d origin=(%.0f,%.0f,%.0f) extent=(%.0f,%.0f,%.0f)" % (
        name, len(new_mats), clips, b.origin.x, b.origin.y, b.origin.z,
        b.box_extent.x, b.box_extent.y, b.box_extent.z))

unreal.log("ENEMY import complete")
