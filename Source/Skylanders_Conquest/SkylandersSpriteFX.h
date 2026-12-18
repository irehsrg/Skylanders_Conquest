#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkylandersSpriteFX.generated.h"

class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** Ready-made effects, built from the game's own effect textures (/Game/VFX/Textures). */
UENUM()
enum class ESkyFX : uint8
{
	MuzzleFlash,
	HitSpark,
	CoinImpact,
	Explosion,
	MagicBurst,
	LeafBurst,
	FireBurst,
	DeathPuff,
	LevelUp,
	GroundShock,
};

/**
 * A short-lived burst of textured quads: camera-facing sprites and ground-flat
 * rings that grow, fade, drift and play flipbook frames, then clean themselves
 * up. Purely cosmetic - no collision, no gameplay.
 *
 * Sizes are in world units. Scale stretches the whole effect; for Explosion and
 * GroundShock a Scale of 1 suits a radius of about 300.
 */
UCLASS()
class SKYLANDERS_CONQUEST_API ASkylandersSpriteFX : public AActor
{
	GENERATED_BODY()

public:
	ASkylandersSpriteFX();

	static ASkylandersSpriteFX* Spawn(const UObject* WorldContext, ESkyFX Kind, const FVector& Location,
		float Scale = 1.0f, const FLinearColor& Tint = FLinearColor::White);

	/** Same, but anchored to the lane floor under Location (rings lie on it, sprites sit just above). */
	static ASkylandersSpriteFX* SpawnOnGround(const UObject* WorldContext, ESkyFX Kind, const FVector& Location,
		float Scale = 1.0f, const FLinearColor& Tint = FLinearColor::White);

	/** The hit effect that suits whoever dealt the damage (coins, magic, leaves, fire). */
	static ESkyFX ImpactFor(const AActor* Attacker);

	virtual void Tick(float DeltaSeconds) override;

private:
	struct FLayer
	{
		float Delay = 0.0f;
		float Life = 0.3f;
		float Size0 = 50.0f;
		float Size1 = 100.0f;
		float Aspect = 1.0f;      // height / width
		float Alpha = 1.0f;       // peak opacity
		float FadeIn = 0.1f;      // fraction of life spent fading in
		bool bGround = false;     // lie flat on the ground instead of facing the camera
		FVector Offset = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Gravity = 0.0f;
		float Drag = 0.0f;
		float Roll = 0.0f;
		float RollSpeed = 0.0f;
		int32 FrameStart = 0;
		int32 FrameCount = 1;
	};

	FLayer& AddLayer(const TCHAR* Texture, bool bAdditive, const FLinearColor& Color, int32 Cols = 1, int32 Rows = 1);
	void Build(ESkyFX Kind, float Scale, const FLinearColor& Tint);

	TArray<FLayer> Layers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Quads;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

	float Age = 0.0f;
	float TotalLife = 0.0f;
};
