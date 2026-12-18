// Skylanders Conquest - Player preferences implementation

#include "SkylandersGameSettings.h"
#include "Misc/App.h"
#include "SkylandersSoundLibrary.h"

USkylandersGameSettings* USkylandersGameSettings::Get()
{
	// The CDO loads its Config properties on startup, so it works as the single
	// settings instance without anything having to own or tick it.
	return GetMutableDefault<USkylandersGameSettings>();
}

void USkylandersGameSettings::ApplyAll()
{
	MasterVolume = FMath::Clamp(MasterVolume, 0.0f, 1.0f);
	MouseSensitivity = FMath::Clamp(MouseSensitivity, MinSensitivity, MaxSensitivity);
	VerticalSensitivityScale = FMath::Clamp(VerticalSensitivityScale, MinVerticalSensitivity, MaxVerticalSensitivity);
	CameraDistanceScale = FMath::Clamp(CameraDistanceScale, MinCameraDistance, MaxCameraDistance);
	CameraHeightScale = FMath::Clamp(CameraHeightScale, MinCameraHeight, MaxCameraHeight);
	CameraFOV = FMath::Clamp(CameraFOV, MinCameraFOV, MaxCameraFOV);
	CameraShakeScale = FMath::Clamp(CameraShakeScale, 0.0f, MaxCameraShake);

	MusicVolume = FMath::Clamp(MusicVolume, 0.0f, 1.0f);

	FApp::SetVolumeMultiplier(MasterVolume);
	SkylandersSound::SetMusicVolume(MusicVolume);
}

void USkylandersGameSettings::SaveAndApply()
{
	ApplyAll();
	SaveConfig();
}
