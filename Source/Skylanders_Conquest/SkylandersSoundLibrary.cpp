// Skylanders Conquest - Default sound library implementation

#include "SkylandersSoundLibrary.h"
#include "SkylandersSmokeTest.h"
#include "Sound/SoundBase.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "UObject/ObjectKey.h"
#include "Components/AudioComponent.h"
#include "SkylandersGameSettings.h"

namespace SkylandersSound
{
	float SfxVolume()
	{
		const USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
		return Prefs ? FMath::Clamp(Prefs->SfxVolume, 0.0f, 1.0f) : 1.0f;
	}

	float UIVolume()
	{
		const USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
		return Prefs ? FMath::Clamp(Prefs->UIVolume, 0.0f, 1.0f) : 1.0f;
	}

	USoundBase* Get(const TCHAR* Name)
	{
		if (!Name || !*Name) return nullptr;

		// Weak refs: the cache must not keep sounds alive across a map change, and
		// a stale entry simply reloads.
		static TMap<FName, TWeakObjectPtr<USoundBase>> Cache;
		static TSet<FName> Missing;

		const FName Key(Name);
		if (TWeakObjectPtr<USoundBase>* Found = Cache.Find(Key))
		{
			if (Found->IsValid()) return Found->Get();
		}
		if (Missing.Contains(Key)) return nullptr;

		const FString Path = FString::Printf(TEXT("/Game/Audio/SFX/%s.%s"), Name, Name);
		USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Sound)
		{
			// Remembered so a missing asset costs one failed load, not one per hit.
			Missing.Add(Key);
			UE_LOG(LogTemp, Verbose, TEXT("SkylandersSound: no asset at %s"), *Path);
			return nullptr;
		}
		Cache.Add(Key, Sound);
		return Sound;
	}

	void PlayAt(const UObject* WorldContext, const TCHAR* Name, const FVector& Location, float Volume, float Pitch)
	{
		if (!WorldContext) return;
		USoundBase* Sound = Get(Name);
		if (!Sound) return;

		if (Pitch == 1.0f && FCString::Strncmp(Name, TEXT("hit_"), 4) == 0)
		{
			Pitch = FMath::FRandRange(0.94f, 1.06f);
		}
		// A muted category plays nothing at all rather than a silent voice
		const float Category = SfxVolume();
		if (Category <= 0.0f) return;
		UGameplayStatics::PlaySoundAtLocation(WorldContext, Sound, Location, Volume * Category, Pitch);
		SKY_COUNT("sound_play");
	}

	void Play2D(const UObject* WorldContext, const TCHAR* Name, float Volume)
	{
		if (!WorldContext) return;
		USoundBase* Sound = Get(Name);
		if (!Sound) return;
		const float Category = UIVolume();
		if (Category <= 0.0f) return;
		UGameplayStatics::PlaySound2D(WorldContext, Sound, Volume * Category);
		SKY_COUNT("sound_play");
	}

	void PlayHit(const UObject* Instigator, const FVector& Location, bool bHeavy)
	{
		if (!Instigator) return;
		const UWorld* World = Instigator->GetWorld();
		if (!World) return;

		// One entry per hero that has landed a hit; tiny in practice (the player).
		static TMap<FObjectKey, double> LastPlay;
		const double Now = World->GetTimeSeconds();
		double& Last = LastPlay.FindOrAdd(FObjectKey(Instigator), -1.0);
		// A new match restarts world time at 0, so a "last" from the future is stale.
		if (Last >= 0.0 && Now >= Last && Now - Last < 0.05) return;
		Last = Now;

		// The attacker's own impact clip when it has one (coins, orbs, fireballs)
		const FString Key = KeyFor(Instigator);
		if (!Key.IsEmpty())
		{
			if (USoundBase* Own = GetVariant(Key + TEXT("_hit")))
			{
				const float Category = SfxVolume();
				if (Category <= 0.0f) return;
				UGameplayStatics::PlaySoundAtLocation(Instigator, Own, Location, (bHeavy ? 1.0f : 0.85f) * Category,
					FMath::FRandRange(0.95f, 1.05f));
				SKY_COUNT("sound_play");
				return;
			}
		}
		PlayAt(Instigator, bHeavy ? TEXT("hit_heavy") : TEXT("hit_light"), Location);
	}

	static TWeakObjectPtr<UAudioComponent> GMusic;

	void StartMusic(const UObject* WorldContext, const TCHAR* Name)
	{
		if (!WorldContext) return;
		if (UAudioComponent* Old = GMusic.Get()) Old->Stop();
		GMusic.Reset();

		USoundBase* Track = Get(Name);
		if (!Track) return;
		const USkylandersGameSettings* Prefs = USkylandersGameSettings::Get();
		const float Volume = Prefs ? Prefs->MusicVolume : 0.4f;
		// A component started at zero volume is culled and never comes back, so
		// start audible-but-silent and let SetMusicVolume raise it.
		UAudioComponent* Comp = UGameplayStatics::SpawnSound2D(WorldContext, Track, FMath::Max(Volume, 0.001f),
			1.0f, 0.0f, nullptr, /*bPersistAcrossLevelTransition*/ false, /*bAutoDestroy*/ false);
		if (!Comp) return;
		Comp->bIsUISound = true;   // keeps playing under the pause menu
		Comp->FadeIn(1.5f, FMath::Max(Volume, 0.001f));
		GMusic = Comp;
	}

	void SetMusicVolume(float Volume)
	{
		if (UAudioComponent* Comp = GMusic.Get())
		{
			Comp->SetVolumeMultiplier(FMath::Max(Volume, 0.001f));
			if (!Comp->IsPlaying() && Volume > 0.0f) Comp->Play();
		}
	}

	USoundBase* GetVariant(const FString& Base)
	{
		USoundBase* Found[3];
		int32 Num = 0;
		for (int32 i = 1; i <= 3; ++i)
		{
			if (USoundBase* S = Get(*FString::Printf(TEXT("%s_%d"), *Base, i))) Found[Num++] = S;
		}
		if (Num > 0) return Found[FMath::RandRange(0, Num - 1)];
		return Get(*Base);
	}

	static TMap<FObjectKey, FString>& UnitKeys()
	{
		static TMap<FObjectKey, FString> Keys;
		return Keys;
	}

	void SetKey(const UObject* Unit, const FString& Key)
	{
		if (Unit) UnitKeys().Add(FObjectKey(Unit), Key);
	}

	FString KeyFor(const UObject* Unit)
	{
		if (!Unit) return FString();
		if (const FString* Key = UnitKeys().Find(FObjectKey(Unit))) return *Key;
		const FString ClassName = Unit->GetClass()->GetName();
		if (ClassName.Contains(TEXT("Hex"))) return TEXT("Hex");
		if (ClassName.Contains(TEXT("TreeRex"))) return TEXT("TreeRex");
		if (ClassName.Contains(TEXT("Spyro"))) return TEXT("Spyro");
		if (ClassName.Contains(TEXT("SkylandersCharacter"))) return TEXT("TriggerHappy");
		return FString();
	}

	void PlayUnit(const UObject* Unit, const TCHAR* Event, const FVector& Location, USoundBase* Fallback, float Volume)
	{
		if (!Unit) return;
		USoundBase* Sound = nullptr;
		const FString Key = KeyFor(Unit);
		if (!Key.IsEmpty()) Sound = GetVariant(Key + TEXT("_") + Event);
		if (!Sound) Sound = Fallback;
		if (!Sound) return;
		const float Category = SfxVolume();
		if (Category <= 0.0f) return;
		UGameplayStatics::PlaySoundAtLocation(Unit, Sound, Location, Volume * Category, FMath::FRandRange(0.97f, 1.03f));
		SKY_COUNT("sound_play");
	}
}
