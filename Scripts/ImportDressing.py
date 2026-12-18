"""Import staged level statics WITH their real textures.

Input is a folder made by Scripts/stage_static_materials.py: one single-group
OBJ per model, an MTL naming a material slot per mesh group, and the colour
textures as PNG (with alpha).

For each texture this makes a material instance of M_Prop (opaque) or
M_PropMasked (alpha cut-out, two-sided: leaves, grass cards), then assigns the
instances to each mesh's slots by the slot names in its MTL.

Run inside the editor (materials cannot compile headless):
    exec(open('<project>/Scripts/ImportDressing.py').read())
Env: SKY_DRESS_DIR (source folder), SKY_DRESS_DEST (content path).
"""
import os
import re
import unreal

SRC = os.environ.get("SKY_DRESS_DIR", "D:/SkylandersExtract/converted/dress505")
DEST = os.environ.get("SKY_DRESS_DEST", "/Game/Environment/Dress")
MASKED_HINTS = ("leaf", "grasscard", "card", "fern", "frond", "foliage", "vine", "flower", "petal")

atools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def safe(name):
    return re.sub(r"[^A-Za-z0-9_]", "_", name)


def import_file(path, dest, name):
    t = unreal.AssetImportTask()
    t.filename = path
    t.destination_path = dest
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    atools.import_asset_tasks([t])
    return [str(p) for p in t.get_editor_property("imported_object_paths")]


def master(name, masked):
    path = "/Game/Environment/" + name
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    mat = atools.create_asset(name, "/Game/Environment", unreal.Material, unreal.MaterialFactoryNew())
    if masked:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("two_sided", True)
    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -600, 0)
    tex.set_editor_property("parameter_name", "Texture")
    tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 300)
    tint.set_editor_property("parameter_name", "Tint")
    tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
    mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -250, 100)
    mel.connect_material_expressions(tex, "RGB", mul, "A")
    mel.connect_material_expressions(tint, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -250, 300)
    rough.set_editor_property("r", 0.9)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -250, 400)
    spec.set_editor_property("r", 0.15)
    mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
    if masked:
        mel.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


M_OPAQUE = master("M_Prop", False)
M_MASKED = master("M_PropMasked", True)

# --- textures -> material instances
instances = {}
for f in sorted(os.listdir(SRC)):
    if not f.lower().endswith(".png"):
        continue
    base = os.path.splitext(f)[0]
    tname = "T_" + safe(base)
    import_file(os.path.join(SRC, f), DEST + "/Textures", tname)
    tex = unreal.load_asset("%s/Textures/%s" % (DEST, tname))
    if not tex:
        unreal.log_warning("DRESS texture failed " + f)
        continue
    masked = any(h in base.lower() for h in MASKED_HINTS)
    mi_name = "MI_" + safe(base)
    mi_path = "%s/Materials/%s" % (DEST, mi_name)
    mi = unreal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else atools.create_asset(
        mi_name, DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, M_MASKED if masked else M_OPAQUE)
    mel.set_material_instance_texture_parameter_value(mi, "Texture", tex)
    eal.save_loaded_asset(mi)
    instances[f.lower()] = mi

plain_path = DEST + "/Materials/MI_Untextured"
plain = unreal.load_asset(plain_path) if eal.does_asset_exist(plain_path) else atools.create_asset(
    "MI_Untextured", DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
mel.set_material_instance_parent(plain, M_OPAQUE)
mel.set_material_instance_texture_parameter_value(plain, "Texture",
                                                  unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
mel.set_material_instance_vector_parameter_value(plain, "Tint", unreal.LinearColor(0.55, 0.52, 0.48, 1))
eal.save_loaded_asset(plain)


def read_mtl(path):
    slots, cur = {}, None
    if not os.path.isfile(path):
        return slots
    for line in open(path):
        parts = line.strip().split(None, 1)
        if len(parts) < 2:
            continue
        if parts[0] == "newmtl":
            cur = parts[1]
            slots[cur] = None
        elif parts[0] == "map_Kd" and cur:
            slots[cur] = parts[1].lower()
    return slots


done = 0
for f in sorted(os.listdir(SRC)):
    if not f.lower().endswith(".obj"):
        continue
    model = os.path.splitext(f)[0]
    paths = import_file(os.path.join(SRC, f), DEST, model)
    mesh = None
    for p in paths:
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            mesh = a
            break
    if not mesh:
        unreal.log_warning("DRESS no mesh from %s (%s)" % (f, paths))
        continue
    slots = read_mtl(os.path.join(SRC, model + ".mtl"))
    by_safe = {safe(k).lower(): v for k, v in slots.items()}
    mats = mesh.static_materials
    used = []
    for i, sm in enumerate(mats):
        slot = str(sm.material_slot_name)
        png = slots.get(slot, by_safe.get(safe(slot).lower()))
        mi = instances.get(png) if png else None
        mesh.set_material(i, mi or plain)
        used.append("%s=%s" % (slot, mi.get_name() if mi else "plain"))
    eal.save_loaded_asset(mesh)
    b = mesh.get_bounds()
    unreal.log("DRESS mesh %s -> %s ext=(%.0f,%.0f,%.0f) %s" % (
        model, mesh.get_path_name(), b.box_extent.x, b.box_extent.y, b.box_extent.z, ", ".join(used)))
    done += 1

unreal.log("DRESS done: meshes=%d textures=%d" % (done, len(instances)))
