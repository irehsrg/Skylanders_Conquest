"""Import the game's cloud skybox: the far/near cloud-card meshes, their cloud
textures, and an unlit translucent material for them.

Sources (made from the full game dump, see docs/ASSET-EXTRACTION.md):
  D:/SkylandersExtract/converted/sky      OBJ from Scripts/igz_mesh.py --obj
  D:/SkylandersExtract/converted/sky_tex  cloud PNGs with alpha

Headless, editor closed:  .\\Scripts\\RunEditorPython.ps1 -Script Scripts\\ImportSky.py
"""
import os
import unreal

OBJ_DIR = "D:/SkylandersExtract/converted/sky"
TEX_DIR = "D:/SkylandersExtract/converted/sky_tex"
DEST = "/Game/Environment/Sky"

atools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary


def import_file(path, name):
    t = unreal.AssetImportTask()
    t.filename = path
    t.destination_path = DEST
    t.destination_name = name
    t.automated = True
    t.replace_existing = True
    t.save = True
    atools.import_asset_tasks([t])
    return unreal.load_asset("%s/%s" % (DEST, name))


for f in sorted(os.listdir(TEX_DIR)):
    if f.lower().endswith(".png"):
        name = os.path.splitext(f)[0]
        tex = import_file(os.path.join(TEX_DIR, f), name)
        if tex:
            tex.set_editor_property("srgb", True)
            eal.save_loaded_asset(tex)
            unreal.log("SKYIMPORT texture " + name)

mat_path = DEST + "/M_SkyClouds"
if eal.does_asset_exist(mat_path):
    eal.delete_asset(mat_path)
mat = atools.create_asset("M_SkyClouds", DEST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("two_sided", True)

tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -500, 0)
tex.set_editor_property("parameter_name", "Texture")
tex.set_editor_property("texture", unreal.load_asset(DEST + "/T_Sky_CloudMacro"))
tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 300)
tint.set_editor_property("parameter_name", "Tint")
tint.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
op = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 500)
op.set_editor_property("parameter_name", "Opacity")
op.set_editor_property("default_value", 1.0)
rgb = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 100)
mel.connect_material_expressions(tex, "RGB", rgb, "A")
mel.connect_material_expressions(tint, "", rgb, "B")
alpha = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 350)
mel.connect_material_expressions(tex, "A", alpha, "A")
mel.connect_material_expressions(op, "", alpha, "B")
mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)
mel.recompile_material(mat)
eal.save_loaded_asset(mat)

# The OBJ importer makes one static mesh per group, named after the group
# (p15_skybox_far_0, p15_skybox_far_1, ...), not after destination_name.
for f in sorted(os.listdir(OBJ_DIR)):
    if f.lower().endswith(".obj"):
        import_file(os.path.join(OBJ_DIR, f), os.path.splitext(f)[0])

for path in eal.list_assets(DEST, recursive=False):
    mesh = unreal.load_asset(path)
    if not isinstance(mesh, unreal.StaticMesh):
        continue
    for i in range(len(mesh.static_materials)):
        mesh.set_material(i, mat)
    eal.save_loaded_asset(mesh)
    b = mesh.get_bounds()
    unreal.log("SKYIMPORT mesh %s extent=(%.0f,%.0f,%.0f)" % (
        mesh.get_name(), b.box_extent.x, b.box_extent.y, b.box_extent.z))

unreal.log("SKYIMPORT done")
