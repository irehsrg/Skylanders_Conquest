# Imports the attack / ability / hit-react / death clips the AI gods, lane
# minions and jungle camps play (SkylandersCombatAnims.cpp holds the matching
# table). ImportGodCharacters.py only brought in locomotion, so these units
# attacked, flinched and died in their idle/run pose.
#
# Run headless with the editor CLOSED:
#   .\Scripts\RunEditorPython.ps1 -Script Scripts\ImportCombatAnims.py
#
# Skips clips that are already imported, so it is safe to re-run.

import os

import unreal

# The model rip is cloned inside the project (gitignored).
REPO = os.path.join(unreal.Paths.project_content_dir(), "Skylanders-Models").replace("\\", "/")

HIT = "takehit_groundfront"
DEATH = "knockaway_back"

# character -> (attack, ability). Keep in sync with SkylandersCombatAnims.cpp.
CLIPS = {
    # AI gods
    "StealthElf":     ("attack_doubleslice_partial", "attack_finisherattack360"),
    "KaosSensei":     ("attack_primary_magic_staff", "attack_doomsharkcast"),
    "ChompyMage":     ("attack_chompzooka_partial", "attack_chargedshot"),
    "Cynder":         ("spectrallightning_attack_partial", "spectrallightning_attack_partial"),
    # Lane minions
    "CrockWarrior":   ("attack_smashattack", None),
    "Scorpion":       ("attack_poisonlob_l_partial", None),
    # Jungle camps
    "Shaman":         ("attack_wolf_partial", None),
    "GoldenQueen":    ("attack_primary_a", None),
    "BadJuju":        ("attack_blades_01", None),
    "GraveClobberer": ("attack_lariat", None),
}

# Interchange raises on these rips; use the legacy FBX importer.
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def import_anim(fbx_path, dest_path, skeleton):
    task = unreal.AssetImportTask()
    task.set_editor_property('automated', True)
    task.set_editor_property('destination_path', dest_path)
    task.set_editor_property('filename', fbx_path)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)

    options = unreal.FbxImportUI()
    options.set_editor_property('import_mesh', False)
    options.set_editor_property('import_animations', True)
    options.set_editor_property('import_materials', False)
    options.set_editor_property('import_textures', False)
    options.set_editor_property('import_as_skeletal', False)
    options.set_editor_property('skeleton', skeleton)
    options.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_ANIMATION)
    anim_options = options.get_editor_property('anim_sequence_import_data')
    if anim_options:
        anim_options.set_editor_property('import_bone_tracks', True)
        anim_options.set_editor_property('remove_redundant_keys', False)
    task.set_editor_property('options', options)
    try:
        asset_tools.import_asset_tasks([task])
    except RuntimeError as e:
        msg = str(e)
        # These rips throw benign bone-remap warnings.
        if "BehaviorHack" not in msg and "Unable to retrieve bone index" not in msg:
            unreal.log_warning("  import raised: {}".format(msg))


imported, skipped, missing = 0, 0, []
for name, (attack, ability) in CLIPS.items():
    base = "/Game/Characters/" + name
    skeleton = unreal.load_asset("{}/Models/{}_Skeleton".format(base, name))
    if not skeleton:
        unreal.log_error("COMBATANIM no skeleton for " + name)
        missing.append(name + "/<skeleton>")
        continue

    for clip in sorted(set(c for c in (attack, ability, HIT, DEATH) if c)):
        asset_path = "{}/Animations/{}".format(base, clip)
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            skipped += 1
            continue
        fbx = "{}/Assets/Skylanders/Animations/{}/{}.fbx".format(REPO, name, clip)
        if not os.path.isfile(fbx):
            unreal.log_error("COMBATANIM missing FBX: " + fbx)
            missing.append(name + "/" + clip)
            continue
        import_anim(fbx, base + "/Animations", skeleton)
        if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
            imported += 1
            unreal.log("COMBATANIM imported " + asset_path)
        else:
            # The importer names the asset after the FBX take on some rips; list
            # what landed so a rename pass (FixImportedAnimNames.py) can be aimed.
            unreal.log_error("COMBATANIM import produced no asset at " + asset_path)
            missing.append(name + "/" + clip)

unreal.log("COMBATANIM done: imported={} skipped={} missing={}".format(imported, skipped, missing))
