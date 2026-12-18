"""Import the staged Imaginators effect textures and build the two sprite
materials the C++ effect actor (SkylandersSpriteFX) drives.

Source PNGs: D:/SkylandersExtract/converted/fx_stage (made from the vfx
textures in the game dump; opaque-on-black sheets get luminance as alpha so
every texture can be used the same way).

Run inside the editor (MCP execute_python or Scripts/RunEditorPython.ps1).
"""
import os
import unreal

STAGE = "D:/SkylandersExtract/converted/fx_stage"
DEST = "/Game/VFX/Textures"

atools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

tasks = []
for f in sorted(os.listdir(STAGE)):
    if not f.lower().endswith(".png"):
        continue
    t = unreal.AssetImportTask()
    t.filename = os.path.join(STAGE, f)
    t.destination_path = DEST
    t.automated = True
    t.replace_existing = True
    t.save = True
    tasks.append(t)
atools.import_asset_tasks(tasks)

count = 0
for f in sorted(os.listdir(STAGE)):
    name = os.path.splitext(f)[0]
    tex = unreal.load_asset("%s/%s" % (DEST, name))
    if not tex:
        unreal.log_warning("FXIMPORT missing " + name)
        continue
    tex.set_editor_property("srgb", True)
    tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    eal.save_loaded_asset(tex)
    count += 1

FLIP = ("float f = floor(Frame); float c = fmod(f, Cols); float r = floor(f / Cols); "
        "return (UV + float2(c, r)) / float2(Cols, Rows);")


def build(name, additive):
    path = "/Game/VFX/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mat = atools.create_asset(name, "/Game/VFX", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode",
                            unreal.BlendMode.BLEND_ADDITIVE if additive else unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)

    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 0)

    def scalar(pname, default, y):
        e = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1100, y)
        e.set_editor_property("parameter_name", pname)
        e.set_editor_property("default_value", default)
        return e

    frame = scalar("Frame", 0.0, 150)
    cols = scalar("Cols", 1.0, 250)
    rows = scalar("Rows", 1.0, 350)
    opacity = scalar("Opacity", 1.0, 600)

    flip = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -800, 100)
    flip.set_editor_property("code", FLIP)
    flip.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    ins = []
    for n in ("UV", "Frame", "Cols", "Rows"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    flip.set_editor_property("inputs", ins)
    mel.connect_material_expressions(uv, "", flip, "UV")
    mel.connect_material_expressions(frame, "", flip, "Frame")
    mel.connect_material_expressions(cols, "", flip, "Cols")
    mel.connect_material_expressions(rows, "", flip, "Rows")

    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -500, 100)
    tex.set_editor_property("parameter_name", "Texture")
    tex.set_editor_property("texture", unreal.load_asset(DEST + "/T_FX_Glow"))
    mel.connect_material_expressions(flip, "", tex, "UVs")

    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 400)
    color.set_editor_property("parameter_name", "Color")
    color.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))

    rgb = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 100)
    mel.connect_material_expressions(tex, "RGB", rgb, "A")
    mel.connect_material_expressions(color, "", rgb, "B")

    alpha = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 350)
    mel.connect_material_expressions(tex, "A", alpha, "A")
    mel.connect_material_expressions(opacity, "", alpha, "B")

    if additive:
        out = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, 0, 200)
        mel.connect_material_expressions(rgb, "", out, "A")
        mel.connect_material_expressions(alpha, "", out, "B")
        mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        mel.connect_material_property(rgb, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mel.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)

    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    return mat


build("M_FXAdd", True)
build("M_FXAlpha", False)
unreal.log("FXIMPORT done: textures=%d materials=2" % count)
