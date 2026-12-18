// Skylanders Conquest - Player preferences not covered by UGameUserSettings

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "SkylandersGameSettings.generated.h"

/**
 * Audio and look preferences. UGameUserSettings already owns resolution, window
 * mode, quality and vsync, so this only holds what it does not. Values live in
 * the same user-local GameUserSettings.ini, and the class default object doubles
 * as the single instance - no save-game asset required.
 */
UCLASS(Config = GameUserSettings)
class SKYLANDERS_CONQUEST_API USkylandersGameSettings : public UObject
{
	GENERATED_BODY()

public:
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

	/** 0..1 multiplier applied to all game audio. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	float MasterVolume = 1.0f;

	/** 0..1 volume of the background music, under MasterVolume. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Audio")
	float MusicVolume = 0.4f;

	/** Multiplier applied to mouse look input. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Input")
	float MouseSensitivity = 1.0f;

	/** Extra multiplier on vertical look, on top of MouseSensitivity. */
	UPROPERTY(Config, BlueprintReadOnly, Category = "Input")
	float VerticalSensitivityScale = 1.0f;

	UPROPERTY(Config, BlueprintReadOnly, Category = "Input")
	bool bInvertY = false;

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

	static USkylandersGameSettings* Get();

	/** Clamps the stored values and pushes them into the engine. */
	void ApplyAll();

	/** ApplyAll, then write to disk. */
	void SaveAndApply();
};
