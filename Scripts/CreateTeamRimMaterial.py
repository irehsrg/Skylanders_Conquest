# Creates /Game/VFX/M_TeamRim: an unlit additive fresnel rim used as an overlay
# material on minions and AI gods so each unit glows its team colour at the
# silhouette (SkylandersTeam::ApplyRim). Emissive = Fresnel^Exponent * "Color".
#
# Must run inside the live editor (headless has no renderer to compile with):
#   exec(open(r"<project>/Scripts/CreateTeamRimMaterial.py").read())
# Idempotent: rebuilds the graph in place if the asset already exists.
import unreal

PKG = "/Game/VFX"
NAME = "M_TeamRim"
PATH = PKG + "/" + NAME
mel = unreal.MaterialEditingLibrary

if unreal.EditorAssetLibrary.does_asset_exist(PATH):
    mat = unreal.EditorAssetLibrary.load_asset(PATH)
    mel.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, PKG, unreal.Material, unreal.MaterialFactoryNew())

mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
for prop in ("used_with_skeletal_mesh", "used_with_static_lighting"):
    try:
        mat.set_editor_property(prop, prop == "used_with_skeletal_mesh")
    except Exception as e:
        unreal.log_warning("%s not set: %s" % (prop, e))

# A tight rim: almost nothing facing the camera, bright at grazing angles.
fres = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -420, 0)
fres.set_editor_property("exponent", 2.2)
fres.set_editor_property("base_reflect_fraction", 0.04)

col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -420, 200)
col.set_editor_property("parameter_name", "Color")
col.set_editor_property("default_value", unreal.LinearColor(0.3, 1.2, 3.0, 1.0))

mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, 80)
mel.connect_material_expressions(fres, "", mul, "A")
mel.connect_material_expressions(col, "", mul, "B")
mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

mel.recompile_material(mat)
unreal.EditorAssetLibrary.save_asset(PATH)
unreal.log("TEAMRIM done")
