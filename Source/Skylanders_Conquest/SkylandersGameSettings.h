// Skylanders Conquest - Player preferences not covered by UGameUserSettings

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SkylandersGameSettings.generated.h"

/** How an ability key turns into a cast (SMITE's three casting modes). */
namespace ESkylandersCastMode
{
	enum Type : int32
	{
		/** Press shows the targeter and it stays up; left click confirms, right click cancels. */
		Normal = 0,
		/** Hold shows the targeter, releasing the key casts. Right click cancels. */
		Quick = 1,
		/** Casts at the aim point on press, no targeter. */
		Instant = 2,

		Count
	};
}

/**
 * Gameplay, audio, look and interface preferences. UGameUserSettings already
 * owns resolution, window mode, quality, vsync and the frame-rate limit, so this
 * only holds what it does not. Values live in the same user-local
 * GameUserSettings.ini, and the class default object doubles as the single
 * instance - no save-game asset required.
 */
UCLASS(Config = GameUserSettings)
class SKYLANDERS_CONQUEST_API USkylandersGameSettings : public UObject
{
	GENERATED_BODY()

public:
	USkylandersGameSettings();

	static constexpr float MinSensitivity = 0.25f;
	static constexpr float MaxSensitivity = 3.0f;
	static constexpr float MinCameraDistance = 0.6f;
	static constexpr float MaxCameraDistance = 1.8f;
	static constexpr float MinCameraHeight = 0.5f;
	static constexpr float MaxCameraHeight = 1.75f;
	static constexpr float MinCameraFOV = 70.0f;
	static constexpr float MaxCameraFOV = 110.0f;
	static constexpr float MinVerticalSensitivity = 0.25f;
	static constexpr float MaxVerticalSensitivity = 2.0f;
	static constexpr float MaxCameraShake = 1.5f;
	static constexpr float MinHUDScale = 0.7f;
	static constexpr float MaxHUDScale = 1.3f;
	static constexpr float MinMinimapScale = 0.75f;
	static constexpr float MaxMinimapScale = 1.75f;

	/** AbilityCastOverride value meaning "use CastingMode". */
	static constexpr int32 CastUseGlobal = -1;

	// ---------- Gameplay ----------

	/** ESkylandersCastMode for every ability without an override. Quick is the game's original behaviour. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Gameplay")
	int32 CastingMode = ESkylandersCastMode::Quick;

	/** Per-ability ESkylandersCastMode, or CastUseGlobal. Set in the constructor. */
	UPROPERTY(Config)
	int32 AbilityCastOverride[4];

	/** Spend skill points as they arrive: the ultimate whenever it can rank up, else the lowest basic. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Gameplay")
	bool bAutoLevelAbilities = false;

	/** Floating damage numbers over whatever was hit. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Gameplay")
	bool bShowDamageNumbers = true;

	// ---------- Audio ----------

	/** 0..1 multiplier applied to all game audio. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	float MasterVolume = 1.0f;

	/** 0..1 volume of the background music, under MasterVolume. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	float MusicVolume = 0.4f;

	/** 0..1 volume of world sounds (attacks, hits, abilities, deaths), under MasterVolume. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	float SfxVolume = 1.0f;

	/** 0..1 volume of 2D interface and announcer cues, under MasterVolume. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	float UIVolume = 1.0f;

	/** Silence the game while its window is not focused (the engine default). */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	bool bMuteWhenUnfocused = true;

	// ---------- Controls ----------

	/** Multiplier applied to mouse look input. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Input")
	float MouseSensitivity = 1.0f;

	/** Extra multiplier on vertical look, on top of MouseSensitivity. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Input")
	float VerticalSensitivityScale = 1.0f;

	UPROPERTY(Config, BlueprintReadOnly, Category = "Input")
	bool bInvertY = false;

	// ---------- Camera ----------
	// Camera options are multipliers on each character's own base framing, so a
	// giant like Tree Rex keeps his wider shot at the same slider positions.

	/** Multiplier on the character's base camera distance. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Camera")
	float CameraDistanceScale = 1.0f;

	/** Multiplier on the character's base camera pivot height. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Camera")
	float CameraHeightScale = 1.0f;

	/** Horizontal field of view in degrees. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Camera")
	float CameraFOV = 90.0f;

	/** 0 disables camera shake entirely. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Camera")
	float CameraShakeScale = 1.0f;

	// ---------- Interface ----------

	/** Scale of the HUD panels, each about its own screen anchor. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Interface")
	float HUDScale = 1.0f;

	/** Scale of the minimap about its top-right corner. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Interface")
	float MinimapScale = 1.0f;

	/** The kill / message feed under the minimap. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Interface")
	bool bShowKillFeed = true;

	/** The engine's FPS readout (development builds; stats are stripped from shipping). */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Interface")
	bool bShowFPS = false;

	static USkylandersGameSettings* Get();

	/** The mode ability Index (0-3) casts with: its override if set, else CastingMode. */
	ESkylandersCastMode::Type GetCastModeFor(int32 Index) const;

	/** Clamps the stored values and pushes them into the engine. */
	void ApplyAll();

	/** ApplyAll, then write to disk. */
	void SaveAndApply();

	// Per-tab "restore defaults". These repeat the initialisers above on purpose:
	// the CDO *is* the live instance, so there is no untouched copy to read from.
	void ResetGameplay();
	void ResetAudio();
	void ResetControls();
	void ResetCamera();
	void ResetInterface();
};
