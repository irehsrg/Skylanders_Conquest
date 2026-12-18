"""Stage real Imaginators sound effects as WAVs for Scripts/ImportPlaceholderSFX.py.

The game's sounds sit in the dump as one file per clip under
  <dump>/Intermediate/sounds/Compressed/wavs/...
named `<clip>.wav,<flags...>`. Each is a one-sample FMOD FSB5 bank whose payload
is plain MPEG audio (mode 11), so decoding is: skip the FSB header, hand the rest
to ffmpeg.

This writes <Project>/Saved/SFXStaging/<name>.wav for every entry in SOUNDS,
using the names the game code looks up in /Game/Audio/SFX:

  generic    hit_light, hit_heavy, death, levelup, ...   (replace the placeholders)
  per unit   <Key>_attack_1..3, <Key>_hit_1..3, <Key>_ability, <Key>_ult
             where Key is the character folder name (TriggerHappy, Hex, ...)

Usage:  python Scripts/stage_game_sfx.py            (needs ffmpeg on PATH)
        python Scripts/stage_game_sfx.py --find coin   (search clip names)
Env:    SKY_SOUND_DIR overrides the wavs folder.
"""
import os
import struct
import subprocess
import sys

SRC = os.environ.get(
    "SKY_SOUND_DIR",
    "D:/SkylandersExtract/full/Temporary/BuildServer/nx/Intermediate/sounds/Compressed/wavs")
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Saved", "SFXStaging")
MAX_SECONDS = 3.5   # loops and long tails are cut here with a short fade


def three(prefix, fmt):
    return {"%s_%d" % (prefix, i): fmt % i for i in (1, 2, 3)}


SOUNDS = {
    # ---- generic cues (same names as the placeholders they replace)
    "hit_light": "fx_golden_cheat_impact_light",
    "hit_heavy": "fx_golden_cheat_impact_heavy",
    "death": "COM_Minion_Death_Impact_02",
    "kill": "fx_treasure_collect_large",
    "levelup": "UI_Skylander_LevelUp_01",
    "buy_item": "UI_Purchase_Global_01",
    "ui_click": "ui_menu_confirm_global",
    "respawn": "UI_MagicMoment_Respawn_Light_01",
    "recall": "EVENT_Teleport_Out",
    "tower_shot": "FX_DTHappy_Cannon_Shoot_Basic_01",
    "ability_cast": "fx_golden_cheat_heavy_projectile_launch",
    "ability_ult": "fx_golden_cheat_charge_blast",
    "explosion": "fx_golden_cheat_heavy_projectile_explode",
    "minion_death_1": "COM_Minion_Death_Impact_01",
    "minion_death_2": "COM_Minion_Death_Impact_02",
    "minion_death_3": "COM_Minion_Death_Impact_03",
    # ---- Trigger Happy
    "TriggerHappy_ability": "fx_golden_cheat_heavy_projectile_launch",
    "TriggerHappy_ult": "fx_golden_cheat_charge_blast",
    # ---- Hex
    "Hex_ability": "fx_hex_skull_launch",
    "Hex_ult": "fx_hex_skull_explode_01",
    # ---- Tree Rex
    "TreeRex_hit_1": "fx_titan_life_laser_hit",
    "TreeRex_ability": "fx_titan_life_smash_impact_01",
    "TreeRex_ult": "fx_life_titan_tree_explode",
    # ---- Spyro
    "Spyro_ability": "fx_spyro_charge_turbo",
    "Spyro_ult": "fx_spyro_fireball_huge_shoot",
    # ---- AI-only gods and camps
    "GoldenQueen_attack_1": "fx_goldenqueen_basicattack_shoot_01",
    "GoldenQueen_attack_2": "fx_goldenqueen_basicattack_shoot_02",
    "GoldenQueen_attack_3": "fx_goldenqueen_basicattack_shoot_03",
}
SOUNDS.update(three("TriggerHappy_attack", "fx_golden_cheat_coin_shoot_%02d"))
SOUNDS.update(three("TriggerHappy_hit", "fx_golden_cheat_coin_riccochet_%02d"))
SOUNDS.update(three("Hex_attack", "fx_hex_orb_shoot_%02d"))
SOUNDS.update(three("Hex_hit", "fx_hex_orb_hit_%02d"))
SOUNDS.update(three("TreeRex_attack", "fx_titan_life_laser_shoot_%02d"))
SOUNDS.update(three("Spyro_attack", "fx_spyro_fireball_launch_%02d"))
SOUNDS.update(three("Spyro_hit", "fx_spyro_fireball_hit_%02d"))
SOUNDS.update(three("StealthElf_attack", "fx_stealth_elf_knife_attack_%02d"))
SOUNDS.update(three("StealthElf_hit", "fx_stealth_elf_knife_hit_%02d"))
SOUNDS.update(three("KaosSensei_attack", "fx_kaos_sensei_primary_attack_a_%02d"))
SOUNDS.update(three("KaosSensei_hit", "fx_kaos_sensei_primary_attack_a_impact_%02d"))
SOUNDS.update(three("Cynder_attack", "fx_cynder_lightning_attack_%02d"))
SOUNDS.update(three("Cynder_hit", "fx_cynder_lightning_hit_%02d"))
SOUNDS.update(three("ChompyMage_hit", "fx_chompy_mage_TEMP_staff_impact_%02d"))
SOUNDS["ChompyMage_attack_1"] = "fx_chompy_mage_TEMP_staff_whoosh_01"
SOUNDS["ChompyMage_attack_2"] = "fx_chompy_mage_TEMP_staff_whoosh_02"


# Music: name -> (clip, stereo layers interleaved in the file, layer to keep).
# "_MULTI" tracks hold several stereo layers (calm / combat mixes) with their
# MPEG frames interleaved; a plain track has one.
MUSIC = {
    "music_match": ("mu_505_apm_great_adventure_combat_only", 1, 0),
    "music_menu": ("mu_overland_map_apm_lucky_day_MULTI", 3, 0),
}


def index():
    """clip name (lowercase, no extension) -> file path."""
    out = {}
    for root, _dirs, files in os.walk(SRC):
        for f in files:
            low = f.lower()
            cut = low.find(".wav,")
            if cut > 0:
                out.setdefault(low[:cut], os.path.join(root, f))
    return out


def mpeg_payload(path, layers=1, keep=0):
    d = open(path, "rb").read()
    magic, version, count, sample_hdr, name_table, data_size, mode = struct.unpack_from("<4s6I", d, 0)
    if magic != b"FSB5":
        raise ValueError("not FSB5")
    if mode != 11:
        raise ValueError("FSB5 mode %d is not MPEG" % mode)
    start = (60 if version == 1 else 64) + sample_hdr + name_table
    return repack_frames(d[start:start + data_size], layers, keep)


_BITRATES = {
    (1, 3): (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320),
    (2, 3): (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160),
    (1, 2): (0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384),
    (2, 2): (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160),
}
_RATES = {3: (44100, 48000, 32000), 2: (22050, 24000, 16000), 0: (11025, 12000, 8000)}


def repack_frames(data, layers=1, keep=0):
    """FMOD pads every MPEG frame out to a 4-byte boundary. Most decoders cope,
    but on some clips the padding breaks frame sync, so walk the frames and
    drop the padding between them."""
    out = bytearray()
    pos, n, count = 0, len(data), 0
    while pos + 4 <= n:
        b0, b1, b2 = data[pos], data[pos + 1], data[pos + 2]
        if b0 != 0xFF or (b1 & 0xE0) != 0xE0:
            pos += 1
            continue
        ver_bits = (b1 >> 3) & 3
        layer = 4 - ((b1 >> 1) & 3)
        br_idx, sr_idx, pad = b2 >> 4, (b2 >> 2) & 3, (b2 >> 1) & 1
        if ver_bits == 1 or layer not in (2, 3) or br_idx in (0, 15) or sr_idx == 3:
            pos += 1
            continue
        version = 1 if ver_bits == 3 else 2
        rate = _RATES[ver_bits][sr_idx]
        kbps = _BITRATES[(version, layer)][br_idx]
        if layer == 3:
            size = (144000 if version == 1 else 72000) * kbps // rate + pad
        else:
            size = 144000 * kbps // rate + pad
        if size < 24 or pos + size > n:
            break
        if count % layers == keep:
            out += data[pos:pos + size]
        count += 1
        pos += size
    return bytes(out) if out else data


def decode_music(path, wav, layers, keep):
    tmp = wav + ".mp3"
    with open(tmp, "wb") as fh:
        fh.write(mpeg_payload(path, layers, keep))
    r = subprocess.run(
        ["ffmpeg", "-y", "-loglevel", "error", "-i", tmp, "-ac", "2", "-ar", "44100", "-c:a", "pcm_s16le", wav],
        capture_output=True, text=True)
    os.remove(tmp)
    if r.returncode != 0:
        raise RuntimeError(r.stderr.strip()[:200])
    return os.path.getsize(wav)


def decode(path, wav):
    tmp = wav + ".mp3"
    with open(tmp, "wb") as fh:
        fh.write(mpeg_payload(path))
    fade_at = MAX_SECONDS - 0.25
    r = subprocess.run(
        ["ffmpeg", "-y", "-loglevel", "error", "-i", tmp, "-t", str(MAX_SECONDS),
         "-af", "afade=t=out:st=%s:d=0.25" % fade_at, "-ac", "1", "-c:a", "pcm_s16le", wav],
        capture_output=True, text=True)
    os.remove(tmp)
    if r.returncode != 0:
        raise RuntimeError(r.stderr.strip()[:200])
    return os.path.getsize(wav)


def main():
    idx = index()
    if len(sys.argv) > 2 and sys.argv[1] == "--find":
        for name in sorted(n for n in idx if sys.argv[2].lower() in n):
            print(name)
        return 0
    os.makedirs(OUT, exist_ok=True)
    ok = missing = failed = 0
    for name, clip in sorted(SOUNDS.items()):
        src = idx.get(clip.lower())
        if not src:
            print("MISSING %-26s %s" % (name, clip))
            missing += 1
            continue
        try:
            size = decode(src, os.path.join(OUT, name + ".wav"))
            ok += 1
        except Exception as exc:                       # noqa: BLE001
            print("FAILED  %-26s %s: %s" % (name, clip, exc))
            failed += 1
            continue
        if size < 2000:
            print("TINY    %-26s %s (%d bytes)" % (name, clip, size))
    for name, (clip, layers, keep) in sorted(MUSIC.items()):
        src = idx.get(clip.lower())
        if not src:
            print("MISSING %-26s %s" % (name, clip))
            missing += 1
            continue
        try:
            decode_music(src, os.path.join(OUT, name + ".wav"), layers, keep)
            ok += 1
        except Exception as exc:                       # noqa: BLE001
            print("FAILED  %-26s %s: %s" % (name, clip, exc))
            failed += 1
    print("staged %d, missing %d, failed %d -> %s" % (ok, missing, failed, OUT))
    return 0 if not (missing or failed) else 1


if __name__ == "__main__":
    sys.exit(main())
