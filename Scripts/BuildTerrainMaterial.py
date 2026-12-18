"""Rebuild /Game/Environment/M_Terrain: rock on the sides, grass on top.

The old material projected one texture straight down in world XY, so every
vertical wall smeared it into brown vertical streaks. This one picks the
projection plane from the surface normal (top = XY, walls = XZ or YZ), uses the
game's own level_505 rock texture on walls and the map's grass on tops.

Unlit like the ground, with walls a little darker than tops so blocks keep
their shape. Run inside the editor (materials cannot compile headless).
"""
import unreal

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

ROCK = "/Game/Environment/Dress/Textures/T_l505_rockFake_01_D"
GRASS = "/Game/Environment/Textures/Grass_C"
ROCK_TILE = 900.0
GRASS_TILE = 700.0

mat = unreal.load_asset("/Game/Environment/M_Terrain")
mel.delete_all_material_expressions(mat)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

wp = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1200, 0)
nrm = mel.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 200)


def custom(code, out_type, names, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    e.set_editor_property("code", code)
    e.set_editor_property("output_type", out_type)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    e.set_editor_property("inputs", ins)
    return e


F2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1

wall_uv = custom("float3 n = abs(N); float2 uv = n.x > n.y ? float2(P.y, -P.z) : float2(P.x, -P.z); return uv / %f;" % ROCK_TILE,
                 F2, ["P", "N"], -900, 0)
top_uv = custom("return P.xy / %f;" % GRASS_TILE, F2, ["P"], -900, 200)
top_mask = custom("return saturate((N.z - 0.45) * 8.0);", F1, ["N"], -900, 400)
for node in (wall_uv,):
    mel.connect_material_expressions(wp, "", node, "P")
    mel.connect_material_expressions(nrm, "", node, "N")
mel.connect_material_expressions(wp, "", top_uv, "P")
mel.connect_material_expressions(nrm, "", top_mask, "N")

rock = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, 0)
rock.set_editor_property("texture", unreal.load_asset(ROCK))
mel.connect_material_expressions(wall_uv, "", rock, "UVs")
grass = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, 250)
grass.set_editor_property("texture", unreal.load_asset(GRASS))
mel.connect_material_expressions(top_uv, "", grass, "UVs")


def tinted(sample, rgb, y):
    c = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -600, y)
    c.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))
    m = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -350, y - 100)
    mel.connect_material_expressions(sample, "RGB", m, "A")
    mel.connect_material_expressions(c, "", m, "B")
    return m


rock_t = tinted(rock, (0.78, 0.72, 0.66), 150)     # warm it toward the lane's palette
grass_t = tinted(grass, (0.80, 0.85, 0.75), 450)   # a touch darker than the playable ground

lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -100, 100)
mel.connect_material_expressions(rock_t, "", lerp, "A")
mel.connect_material_expressions(grass_t, "", lerp, "B")
mel.connect_material_expressions(top_mask, "", lerp, "Alpha")
mel.connect_material_property(lerp, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
mel.recompile_material(mat)
eal.save_loaded_asset(mat)

# The small rock's only texture is a snow decal; give it the same stone as the others
small = unreal.load_asset("/Game/Environment/Dress/l505_rock04")
stone = unreal.load_asset("/Game/Environment/Dress/Materials/MI_l505_rockFake_01_D")
if small and stone:
    for i in range(len(small.static_materials)):
        small.set_material(i, stone)
    eal.save_loaded_asset(small)

unreal.log("TERRAINMAT done")
