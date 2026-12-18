// Skylanders Conquest - Player preferences implementation

#include "SkylandersGameSettings.h"
#include "Misc/App.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "SkylandersSoundLibrary.h"

USkylandersGameSettings::USkylandersGameSettings()
{
	for (int32& Override : AbilityCastOverride)
	{
		Override = CastUseGlobal;
	}
}

USkylandersGameSettings* USkylandersGameSettings::Get()
{
	// The CDO loads its Config properties on startup, so it works as the single
	// settings instance without anything having to own or tick it.
	return GetMutableDefault<USkylandersGameSettings>();
}

ESkylandersCastMode::Type USkylandersGameSettings::GetCastModeFor(int32 Index) const
{
	int32 Mode = CastingMode;
	if (Index >= 0 && Index < 4 && AbilityCastOverride[Index] != CastUseGlobal)
	{
		Mode = AbilityCastOverride[Index];
	}
	// A hand-edited ini must not produce a mode the character does not handle
	return static_cast<ESkylandersCastMode::Type>(FMath::Clamp(Mode, 0, ESkylandersCastMode::Count - 1));
}

void USkylandersGameSettings::ApplyAll()
{
	CastingMode = FMath::Clamp(CastingMode, 0, ESkylandersCastMode::Count - 1);
	for (int32& Override : AbilityCastOverride)
	{
		Override = FMath::Clamp(Override, CastUseGlobal, ESkylandersCastMode::Count - 1);
	}

	MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
	MusicVolume = FMath::Clamp(MusicVolume, 0.0f, 1.0f);
	SfxVolume = FMath::Clamp(SfxVolume, 0.0f, 1.0f);
	UIVolume = FMath::Clamp(UIVolume, 0.0f, 1.0f);

	MouseSensitivity = FMath::Clamp(MouseSensitivity, MinSensitivity, MaxSensitivity);
	VerticalSensitivityScale = FMath::Clamp(VerticalSensitivityScale, MinVerticalSensitivity, MaxVerticalSensitivity);
	CameraDistanceScale = FMath::Clamp(CameraDistanceScale, MinCameraDistance, MaxCameraDistance);
	CameraHeightScale = FMath::Clamp(CameraHeightScale, MinCameraHeight, MaxCameraHeight);
	CameraFOV = FMath::Clamp(CameraFOV, MinCameraFOV, MaxCameraFOV);
	CameraShakeScale = FMath::Clamp(CameraShakeScale, 0.0f, MaxCameraShake);

	HUDScale = FMath::Clamp(HUDScale, MinHUDScale, MaxHUDScale);
	MinimapScale = FMath::Clamp(MinimapScale, MinMinimapScale, MaxMinimapScale);

	// SfxVolume and UIVolume need no push: SkylandersSound reads them per play.
	FApp::SetVolumeMultiplier(MasterVolume);
	FApp::SetUnfocusedVolumeMultiplier(bMuteWhenUnfocused ? 0.0f : 1.0f);
	SkylandersSound::SetMusicVolume(MusicVolume);

	// The FPS readout is per viewport, so it is re-asserted on every apply (each
	// level's BeginPlay calls this). SetEngineStat only toggles on a mismatch.
	if (GEngine && GEngine->GameViewport)
	{
		UGameViewportClient* Viewport = GEngine->GameViewport.Get();
		GEngine->SetEngineStat(Viewport->GetWorld(), Viewport, TEXT("FPS"), bShowFPS);
	}
}

void USkylandersGameSettings::SaveAndApply()
{
	ApplyAll();
	SaveConfig();
}

void USkylandersGameSettings::ResetGameplay()
{
	CastingMode = ESkylandersCastMode::Quick;
	for (int32& Override : AbilityCastOverride)
	{
		Override = CastUseGlobal;
	}
	bAutoLevelAbilities = false;
	bShowDamageNumbers = true;
}

void USkylandersGameSettings::ResetAudio()
{
	MasterVolume = 1.0f;
	MusicVolume = 0.4f;
	SfxVolume = 1.0f;
	UIVolume = 1.0f;
	bMuteWhenUnfocused = true;
}

void USkylandersGameSettings::ResetControls()
{
	MouseSensitivity = 1.0f;
	VerticalSensitivityScale = 1.0f;
	bInvertY = false;
}

void USkylandersGameSettings::ResetCamera()
{
	CameraDistanceScale = 1.0f;
	CameraHeightScale = 1.0f;
	CameraFOV = 90.0f;
	CameraShakeScale = 1.0f;
}

void USkylandersGameSettings::ResetInterface()
{
	HUDScale = 1.0f;
	MinimapScale = 1.0f;
	bShowKillFeed = true;
	bShowFPS = false;
}
