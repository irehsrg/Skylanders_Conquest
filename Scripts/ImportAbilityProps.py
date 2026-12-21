"""Import the ability props staged by stage_ability_props.py + blender_prop_export.py.

Each prop becomes /Game/VFX/Props/<Character>/SM_<Prop> (static mesh) with a
material instance of /Game/Environment/M_Prop carrying its colour map.
The meshes are used by ASkylandersAbilityProp, which sizes them by their
bounds, so import scale does not matter.

Run inside the editor:
    exec(open('<project>/Scripts/ImportAbilityProps.py').read())
Env: SKY_PROP_SRC (source root), SKY_PROPS ("Char/Prop,Char/Prop" to limit).
"""
import os
import unreal

SRC = os.environ.get("SKY_PROP_SRC", "D:/SkylandersExtract/converted/ability_props")
DEST = "/Game/VFX/Props"
ONLY = [s.strip() for s in os.environ.get("SKY_PROPS", "").split(",") if s.strip()]

# Character/Prop -> colour texture (None = pick the first *_C / *_D png)
PROPS = [
    "TriggerHappy/PotOfGold", "TriggerHappy/Safe", "TriggerHappy/Coin", "TriggerHappy/CoinBig",
    "TriggerHappy/SuperMachineGun", "TriggerHappy/YamatoBlast", "TriggerHappy/Rocket",
    "Hex/Skull", "Hex/Bone01", "Hex/Bone02", "Hex/Bone03",
    "Hex/BoneSpikes01", "Hex/BoneSpikes02", "Hex/BoneSpikes03",
    "Spyro/HornsFX",
    "TreeRex/FootstepCrater", "TreeRex/Bludgeon",
]

atools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
M_PROP = unreal.load_asset("/Game/Environment/M_Prop")


def import_mesh(path, dest, name):
    opts = unreal.FbxImportUI()
    opts.set_editor_property("import_mesh", True)
    opts.set_editor_property("import_as_skeletal", False)
    opts.set_editor_property("import_materials", False)
    opts.set_editor_property("import_textures", False)
    opts.set_editor_property("import_animations", False)
    opts.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = opts.get_editor_property("static_mesh_import_data")
    sm.set_editor_property("combine_meshes", True)
    sm.set_editor_property("auto_generate_collision", False)
    t = unreal.AssetImportTask()
    t.filename = path
    t.destination_path = dest
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    t.options = opts
    atools.import_asset_tasks([t])
    for p in t.get_editor_property("imported_object_paths"):
        a = unreal.load_asset(str(p))
        if isinstance(a, unreal.StaticMesh):
            return a
    return None


def import_texture(path, dest, name):
    t = unreal.AssetImportTask()
    t.filename = path
    t.destination_path = dest
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    atools.import_asset_tasks([t])
    return unreal.load_asset("%s/%s" % (dest, name))


for entry in PROPS:
    if ONLY and entry not in ONLY:
        continue
    char, prop = entry.split("/")
    folder = os.path.join(SRC, char, prop)
    if not os.path.isdir(folder):
        unreal.log_warning("PROP missing folder " + folder)
        continue
    files = os.listdir(folder)
    fbx = [f for f in files if f.lower().endswith(".fbx")]
    if not fbx:
        unreal.log_warning("PROP no fbx in " + folder)
        continue
    dest = "%s/%s" % (DEST, char)
    mesh = import_mesh(os.path.join(folder, fbx[0]), dest, "SM_" + prop)
    if not mesh:
        unreal.log_warning("PROP mesh import failed " + entry)
        continue

    colour = [f for f in files if f.lower().endswith(("_c.png", "_d.png")) and "preview" not in f.lower()]
    mi = None
    if colour and M_PROP:
        tex = import_texture(os.path.join(folder, colour[0]), dest, "T_" + prop)
        mi_name = "MI_" + prop
        mi_path = "%s/%s" % (dest, mi_name)
        mi = unreal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else atools.create_asset(
            mi_name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, M_PROP)
        if tex:
            mel.set_material_instance_texture_parameter_value(mi, "Texture", tex)
        eal.save_loaded_asset(mi)
    if mi:
        for i in range(len(mesh.get_editor_property("static_materials"))):
            mesh.set_material(i, mi)
        eal.save_loaded_asset(mesh)
    b = mesh.get_bounds()
    unreal.log("PROP %s ok slots=%d origin=(%.0f,%.0f,%.0f) extent=(%.0f,%.0f,%.0f) tex=%s" % (
        entry, len(mesh.get_editor_property("static_materials")), b.origin.x, b.origin.y, b.origin.z,
        b.box_extent.x, b.box_extent.y, b.box_extent.z, colour[0] if colour else None))
unreal.log("PROP import complete")
