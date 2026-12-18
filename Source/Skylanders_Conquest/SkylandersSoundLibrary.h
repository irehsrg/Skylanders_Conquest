// Skylanders Conquest - Default sound library
//
// Every USoundBase* UPROPERTY on our actors defaults to null and nothing in the
// Blueprints assigns them, so the game was silent. This resolves the shared SFX
// in /Game/Audio/SFX by short name ("hit_light") so C++ can fill those slots at
// BeginPlay (Blueprint-assigned sounds still win) and play one-off cues that
// have no property at all (hit confirms, kills, UI clicks).

#pragma once

#include "CoreMinimal.h"

class USoundBase;
class UObject;

namespace SkylandersSound
{
	// Loads /Game/Audio/SFX/<Name>.<Name> once and caches it. Returns null (and
	// logs once at Verbose) if the asset is missing.
	SKYLANDERS_CONQUEST_API USoundBase* Get(const TCHAR* Name);

	// World-positioned one-shot. "hit_*" sounds get a small random pitch spread
	// when Pitch is left at 1 so rapid hits don't sound machine-gunned.
	SKYLANDERS_CONQUEST_API void PlayAt(const UObject* WorldContext, const TCHAR* Name, const FVector& Location, float Volume = 1.0f, float Pitch = 1.0f);

	// ---- Category volumes (Settings > Audio) ----
	// 0..1 multipliers from USkylandersGameSettings, read at play time. World
	// sounds use SfxVolume, 2D interface/announcer cues use UIVolume; both sit
	// under the engine-wide master volume. Call sites that play a USoundBase
	// directly through UGameplayStatics pass SfxVolume() as their volume.
	SKYLANDERS_CONQUEST_API float SfxVolume();
	SKYLANDERS_CONQUEST_API float UIVolume();

	// Non-spatialized one-shot (UI, announcer cues).
	SKYLANDERS_CONQUEST_API void Play2D(const UObject* WorldContext, const TCHAR* Name, float Volume = 1.0f);

	// Hit confirm at the target: hit_heavy for big hits, hit_light otherwise.
	// Throttled to one per 0.05 s per instigator so a cone/line ability that hits
	// a whole wave plays one sound, not a dozen stacked ones.
	SKYLANDERS_CONQUEST_API void PlayHit(const UObject* Instigator, const FVector& Location, bool bHeavy);

	// ---- Per-unit sounds (the game's own clips, staged by Scripts/stage_game_sfx.py) ----
	// Assets are named <Key>_<Event>[_1..3], e.g. Hex_attack_2, TreeRex_ult.

	// Random pick among <Base>_1.._3 that exist, else <Base>, else null.
	SKYLANDERS_CONQUEST_API USoundBase* GetVariant(const FString& Base);

	// Which unit an actor sounds like. AI units register theirs (the model folder);
	// player characters are recognised by class.
	SKYLANDERS_CONQUEST_API void SetKey(const UObject* Unit, const FString& Key);
	SKYLANDERS_CONQUEST_API FString KeyFor(const UObject* Unit);

	// Plays <Key>_<Event> for the unit, or Fallback when that unit has no such clip.
	// ---- Music ----
	// Starts a looping 2D track (/Game/Audio/SFX/<Name>) at the saved music volume,
	// replacing whatever track was playing. Keeps playing while the game is paused.
	SKYLANDERS_CONQUEST_API void StartMusic(const UObject* WorldContext, const TCHAR* Name);
	// Live volume change from the settings menu (0..1).
	SKYLANDERS_CONQUEST_API void SetMusicVolume(float Volume);

	SKYLANDERS_CONQUEST_API void PlayUnit(const UObject* Unit, const TCHAR* Event, const FVector& Location,
		USoundBase* Fallback = nullptr, float Volume = 1.0f);
}
