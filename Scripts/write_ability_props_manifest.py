import json, os
from PIL import Image
ROOT = 'D:/SkylandersExtract/converted/ability_props'
props = json.load(open(ROOT + '/_props.json'))
HERO_H = {'TriggerHappy': 77.1, 'Hex': 82.9, 'Spyro': 70.6, 'TreeRex': 251.1}   # bind-pose bbox height, native units
# orientation (NATIVE axes, read off the previews), pivot, blending, extra note
A = {
 'PotOfGold': ('Lies on its side: mouth opens toward +X, +Z up. Tumbles in flight anyway.', 'centre of the pot', 'opaque'),
 'Safe': ('Door faces +X, feet toward -Z.', 'centre of the box', 'opaque'),
 'Coin': ('Flat disc, faces are +Z / -Z. No forward.', 'centre', 'opaque'),
 'CoinBig': ('Flat disc, faces are +Z / -Z. No forward.', 'centre', 'opaque'),
 'MachineGun': ('+Z up; round plate faces +X (inferred from preview).', 'RECENTRED by the script to the bbox centre; the source mesh sat ~430 units from its own origin, so how it lines up with Barrel/Base is NOT known', 'opaque'),
 'MachineGun_Barrel': ('Long axis = X, muzzles toward +X. Spin about X.', 'centre (on the spin axis)', 'opaque'),
 'MachineGun_Base': ('+Z up, rotationally symmetric post.', 'ground centre (z=0 is the foot)', 'opaque'),
 'SuperMachineGun': ('Barrels point toward +X, +Z up.', 'on the ground below the gun: the gun body spans z 51..112, i.e. it floats where the top of MachineGun_Base (z 60) would be', 'opaque; vertex colour is baked shading (multiply) - optional'),
 'YamatoBlast': ('A beam: column along +Z, 338 long, starting at the pivot. Rotate so +Z points down the shot.', 'at the start (pointed end) of the beam', 'ADDITIVE / translucent. Vertex alpha fades it (0..255) - keep vertex colours. Outer shell uses FireFlameTiling.png (meant to scroll); inner core has no texture (flat white-yellow).'),
 'Pistol': ('Muzzle toward -Y, grip toward +Y, +Z up.', 'near the grip/cylinder (hand attach point)', 'opaque'),
 'Pistol_Upgrade1': ('Muzzle toward -Y, grip toward +Y, +Z up.', 'near the grip/cylinder', 'opaque; vertex colour is baked shading - optional'),
 'Pistol_Upgrade2': ('Muzzle toward -Y, grip toward +Y, +Z up.', 'near the grip/cylinder', 'opaque; vertex colour is baked shading - optional'),
 'Rocket': ('Nose toward +X, horns sideways.', 'centre', 'opaque (vertex alpha 52..255 present; purpose unknown, ignore)'),
 'Skull': ('Beak/face toward +Y (checked with front/back renders), horns up-and-back, +Z up.', 'centre of the skull ("centered")', 'opaque'),
 'Skull_Troll': ('Same mesh as Skull at 1.5x. Face toward +Y.', 'centre', 'opaque'),
 'Bone01': ('Stands along +Z.', 'at the foot, ~9 units above the bottom (so it is slightly buried at z=0)', 'opaque'),
 'Bone02': ('Stands along +Z (double bone).', 'at the foot, ~4 units above the bottom', 'opaque'),
 'Bone03': ('Stands along +Z.', 'at the foot, ~9 units above the bottom', 'opaque'),
 'BoneSpikes01': ('Stands along +Z.', 'at the foot, ~10 units above the bottom', 'opaque'),
 'BoneSpikes02': ('Stands along +Z.', 'at the foot, ~11 units above the bottom', 'opaque'),
 'BoneSpikes03': ('Stands along +Z.', 'at the foot, ~11 units above the bottom', 'opaque'),
 'BoneOutRock': ('+Z up: a dirt mound with four loose chunks around it.', 'ground centre', 'opaque'),
 'Horn_Standard': ('Both horns in one mesh, in Bone_Head space.', 'the Bone Head joint (bolt point: no offset, scale 1)', 'opaque'),
 'TailStart_Standard': ('In Bone_Tail3 space, hangs along -Z.', 'the Bone Tail3 joint', 'opaque'),
 'TailEnd_Standard': ('In Bone_Tail4 space, hangs along -Z.', 'the Bone Tail4 joint', 'opaque'),
 'Horn_Repose': ('Both horns in one mesh, in Bone_Head space.', 'the Bone Head joint', 'opaque'),
 'TailStart_Repose': ('In Bone_Tail3 space.', 'the Bone Tail3 joint', 'opaque'),
 'TailEnd_Repose': ('In Bone_Tail4 space.', 'the Bone Tail4 joint', 'opaque'),
 'HornsFX': ('Big ram horns; drawn by the Spyro_Charge_IbexHornRibbon effects.', 'at the base between the horns', 'TRANSLUCENT overlay: constant vertex alpha 191/255. Effect layers around it are additive.'),
 'BigHeadFX': ('A horned head, floating 29..85 above the pivot.', 'on the ground below it', 'unclear - previews show a blue/green texture (SpyroBigHorns_C + an _E emissive map); probably a glowing overlay. Not used by any Spyro vfx file.'),
 'Stampede': ('A rough fist-sized shell (92 tris).', 'centre', 'FX shell, likely ADDITIVE/translucent with a scrolling texture (material is "textureTransform"); vertex colour constant 127 grey. Blend mode not decoded.'),
 'SuperStampede': ('Flat swirl disc in the XY plane (8 units thick).', 'centre, on the ground plane', 'ADDITIVE/alpha: white caustic swirl texture with alpha. Blend mode not decoded.'),
 'UltimateStampede': ('Spiked shell.', 'centre', 'FX shell like Stampede; vertex colour 63..127 grey. Blend mode not decoded.'),
 'FootstepCrater': ('Flat ground decal mesh in the XY plane, +Z up. HUGE (1086 units across) - scaled down by the effect.', 'roughly the centre, on the ground', 'ALPHA BLEND. Texture alpha + vertex alpha (0..255) cut out the ragged edge - keep vertex colours.'),
 'Bludgeon': ('Spiked club head.', 'near the centre (arm stump attach)', 'opaque'),
 'Pod': ('Sunflower growing out of a pod, +Z up.', 'ground centre', 'ALPHA TEST (petals/leaves are cards). Has 6 extra 16-byte vertex streams (slots 517..1797) that were NOT decoded - probably vertex animation; exported as a static mesh.'),
}
def alpha_of(path):
    try:
        im = Image.open(path)
        if im.mode != 'RGBA': return 'no alpha'
        lo, hi = im.getchannel('A').getextrema()
        return '%dx%d, alpha %d..%d' % (im.size[0], im.size[1], lo, hi)
    except Exception as e:
        return 'unreadable'
L = []
w = L.append
w('# Ability props converted from the Imaginators (Switch) dump\n')
w('Generated 2026-12-20 by `Scripts/stage_ability_props.py` + `Scripts/blender_prop_export.py`; this file by hand-annotated script.')
w('Source root: `D:/SkylandersExtract/full/Temporary/BuildServer/nx/Output/` (`models/`, `materialInstances/`, `textures/`, `vfx/`).\n')
w('## Read this first\n')
w('**Units (measured, not guessed).** Model files use the same native unit as the actor files, the one `igz_actor.py` calls inches. '
  'Measured against the heroes\' own bind-pose heights in that unit: Trigger Happy 77.1, Hex 82.9, Spyro 70.6, Tree Rex 251.1. '
  'Trigger Happy\'s pistol is 51.6 long and Spyro\'s standard horns span 47.4, which fits those bodies, so hand-held and bolt-on parts are 1:1 with the hero meshes. '
  'Projectiles and FX meshes are NOT 1:1 - they are authored at arbitrary sizes and scaled by entity/effect data that was not decoded '
  '(the pot of gold is 6.4 units, 8% of Trigger Happy\'s height; Hex\'s skull is 103 units, wider than Hex is tall; the footstep crater is 1086). '
  'The "x hero" column gives the largest dimension as a fraction of the owner\'s height so you can pick a scale by eye.\n')
w('**Files per prop.**')
w('- `<model>.fbx` - use this in Unreal. Built exactly like the hero FBX (native x0.0254 into Blender metres, FBX_SCALE_ALL), so at import scale 1 it is **native x 2.54 cm** and shares the hero FBX frame. Apply the owning hero\'s mesh Scale to bolt-ons / hand-held guns.')
w('- `<model>.obj` + `.mtl` - raw native coordinates (Z-up), no vertex colours. Reference copy.')
w('- `<model>.json` - geometry + RGBA vertex colours (input of the Blender step). `<model>_stats.json` - the numbers in this table.')
w('- `*.png` - every texture the material instance references, RGBA. `_C`/`_D` = colour, `_N` = normal, others (`_G`, `_E`, composite) = gloss/emissive masks.')
w('- `<model>_preview.png`, `<model>_preview_top.png` - renders. **Red/green/blue bars = native +X/+Y/+Z, meeting at the pivot.**\n')
w('**Axes.** The table gives orientation in NATIVE axes (Z up). The FBX goes through the same chain as the heroes '
  '(native (x,y,z) -> Blender (y,-x,z) -> Unreal), so in Unreal expect **UE +X = native +Y, UE +Y = native +X, UE +Z = native +Z** '
  '(the heroes\' native +X forward shows up as +Y in Unreal, which is why they carry mesh yaw -90). '
  'That mapping follows from the documented hero result; it was NOT checked in the editor for these props.\n')
w('**None of these meshes is skinned or animated.** All are rigid static meshes (no blend weight/index streams). Motion (spin, lob arc, bones sliding out of the ground) is done by game code.\n')
w('**Vertex colours** are kept in the FBX (attribute `Col`) where the source has them. They matter for the FX meshes (alpha fade); on solid props they are baked shading and can be ignored.\n')

cur = None
for p in props:
    if p['character'] != cur:
        cur = p['character']
        w('\n## %s (bind height %.1f native units)\n' % (cur, HERO_H[cur]))
        w('Contact sheet: `%s/_contact_%s.png`\n' % (ROOT, cur))
    a = A[p['prop']]
    d = '%s/%s/%s' % (ROOT, p['character'], p['prop'])
    w('### %s / %s - %s\n' % (cur, p['prop'], p['purpose']))
    w('- Source: `%s`' % p['source'].replace('D:/SkylandersExtract/full/Temporary/BuildServer/nx/Output/', ''))
    w('- Material instance: `%s`' % (os.path.basename(p['material_instance']) if p['material_instance'] else 'none found'))
    w('- Output: `%s/` -> `%s.fbx`, `%s.obj`, `%s.mtl`, `%s_preview.png`, `%s_preview_top.png`' % ((d,) + (p['model'],) * 5))
    w('- Triangles: **%d** (%d verts, %d draw call%s)' % (p['triangles'], p['vertices'], p['mesh_groups'], '' if p['mesh_groups'] == 1 else 's'))
    s = p['size_in']
    w('- Bounding box: **%.1f x %.1f x %.1f native units** (X x Y x Z) = %.0f x %.0f x %.0f cm in the FBX at scale 1; largest dimension = **%.2f x %s height**' % (
        s[0], s[1], s[2], s[0] * 2.54, s[1] * 2.54, s[2] * 2.54, max(s) / HERO_H[cur], cur))
    w('- Bounds min %s max %s' % (p['bbox_min_in'], p['bbox_max_in']))
    w('- Orientation: %s' % a[0])
    w('- Pivot: %s' % a[1])
    if p.get('recentred_by_in'):
        w('- Recentred by subtracting %s (native units) from every vertex' % p['recentred_by_in'])
    for m in p['materials']:
        tex = ', '.join('`%s` (%s; %s)' % (t['png'], t['role'], alpha_of(os.path.join(d, t['png']))) if t['png'] else '%s: placeholder `%s` (4x4 default, not converted)' % (t['role'], t['ref'].split('!')[-1].split('`')[0]) for t in m['textures'])
        w('- Material slot `%s`: colour map **%s**; all textures: %s' % (m['slot'], m['color_png'] or 'NONE (untextured)', tex or 'none'))
    w('- Blending: %s' % a[2])
    w('- Vertex colour: %s' % (('RGBA min %s max %s' % (p['vertex_color']['min'], p['vertex_color']['max'])) if p['vertex_color'] else 'none'))
    w('- Skinned/animated: no')
    if p['note']: w('- Note: %s' % p['note'])
    w('')

w('\n## Sprite / particle effects (no mesh exists for these)\n')
w('Every effect under `vfx/Characters/Skylanders/<Name>/` was read; the textures they reference are in `<Character>/_vfx/*.png` (RGBA, alpha kept) and the full machine-readable list is `<Character>/_vfx/effects.json`. '
  'Contact sheets of the main ones: `_contact_vfx_<Character>.png` (top = RGB, bottom = composited over purple using alpha).\n')
w('How to read the list: `+` = the game draws this layer ADDITIVE, `a` = alpha blended (the flag is the `vfxstandard__additive` shader constant, read per material), `d` = distortion/decal shader (no additive flag). '
  'Ops = what the effect draws (Sprite = billboards, Trail = ribbon, Model = one of the meshes above, Decal, Cylinder, PointLight...).\n')
w('Important: **almost all sprite textures are greyscale**. The colour (Hex purple, Spyro orange, Tree Rex green) comes from per-particle colour curves inside the effect, which were NOT decoded - tint them yourself. '
  'Many textures have alpha 255 everywhere and carry their shape in RGB (use additive, or RGB as opacity); others are white RGB with the shape in alpha. The contact sheets show which is which. '
  'Particle counts, sizes, lifetimes, velocities and emitter shapes were not decoded either.\n')
w('Flipbooks (frame grid read off the image, not from the file): `animated_fire01.png` 512x512 = 8x8 frames of flame; `animated_fireSprite01_ADD.png` 256x256 = 8x8; `FXT_ANIM_flag.png` 256x256 = 8x8 (blue, looks like a normal/distortion flipbook).\n')
for c in ['TriggerHappy', 'Hex', 'Spyro', 'TreeRex']:
    E = json.load(open('%s/%s/_vfx/effects.json' % (ROOT, c)))
    w('\n### %s effects (%d)\n' % (c, len(E)))
    for name, e in E.items():
        seen, parts = set(), []
        for l in e['layers']:
            if not l['png']:
                continue
            flag = '+' if l['additive'] else ('a' if l['additive'] is False else 'd')
            k = (l['png'], flag)
            if k in seen: continue
            seen.add(k)
            parts.append('%s`%s`' % (flag, l['png'][:-4]))
        mods = ''.join(' **mesh: %s**' % os.path.basename(m.replace('\\', '/')).replace('.igb', '') for m in e['models'])
        w('- `%s` [%s]%s: %s' % (name, ', '.join(e['draw_ops']), mods, ' '.join(parts) or '(no textures)'))
open(ROOT + '/MANIFEST.md', 'w', encoding='utf-8').write('\n'.join(L) + '\n')
print(len(L), 'lines')
