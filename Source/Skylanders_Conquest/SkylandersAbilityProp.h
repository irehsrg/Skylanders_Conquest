#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkylandersSpriteFX.h"
#include "SkylandersAbilityProp.generated.h"

class UStaticMeshComponent;

/** How an ability prop gets from A to B. */
struct FSkyPropFlight
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	float TravelTime = 0.4f;     // seconds from Start to End (0 = appear at End)
	float ArcHeight = 0.0f;      // extra height at the middle of the flight (lobs)
	float Linger = 0.0f;         // seconds it stays at End before vanishing
	float Size = 60.0f;          // world size of the model's largest dimension (whatever the import scale was)
	float EndSize = -1.0f;       // if >= 0, size blends from Size to EndSize over the flight
	const TCHAR* MaterialPath = nullptr; // optional override (needs a "Color" vector parameter)
	FLinearColor Color = FLinearColor::White;
	float Opacity = -1.0f;       // if >= 0, sets the override material's "Opacity"
	bool bTrail = false;         // leave sprite puffs behind while flying
	ESkyFX TrailKind = ESkyFX::MagicBurst;
	float TrailEvery = 0.05f;
	float TrailScale = 0.3f;
	FLinearColor TrailTint = FLinearColor::White;
	FRotator Spin = FRotator::ZeroRotator; // degrees per second, added on top of facing
	FRotator MeshRotation = FRotator::ZeroRotator; // fixed offset so the model's front faces travel
	bool bFaceTravel = true;
	bool bImpactFX = false;      // play ImpactKind at End on arrival
	ESkyFX ImpactKind = ESkyFX::MagicBurst;
	float ImpactScale = 1.0f;
	FLinearColor ImpactTint = FLinearColor::White;
	float StartDelay = 0.0f;     // hidden and still until this much time has passed
};

/**
 * A real model that plays the part of an ability: Hex's orb flying down its
 * line, skulls dropping out of the sky, Trigger Happy's pot of gold in its
 * arc. Purely cosmetic - the owning ability still does the damage itself -
 * and it draws nothing at all if the model is missing, so a hole in the
 * content shows up as a hole on screen instead of a coloured block.
 */
UCLASS()
class SKYLANDERS_CONQUEST_API ASkylandersAbilityProp : public AActor
{
	GENERATED_BODY()

public:
	ASkylandersAbilityProp();

	/** MeshPath is a static mesh object path, e.g. /Game/VFX/Props/Hex/SM_PhantomOrb. */
	static ASkylandersAbilityProp* Launch(const UObject* WorldContext, const TCHAR* MeshPath, const FSkyPropFlight& Flight);

	/** Several props dropping onto random points of a disc (Rain of Skulls and friends). */
	static void Rain(const UObject* WorldContext, const TCHAR* MeshPath, const FVector& GroundCenter, float Radius,
		int32 Count, float Height, float FallTime, float Stagger, FSkyPropFlight Template);

	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	UStaticMeshComponent* Mesh = nullptr;

	FSkyPropFlight Flight;
	float Elapsed = 0.0f;
	bool bArrived = false;
	FRotator SpinNow = FRotator::ZeroRotator;
	float UnitScale = 1.0f; // mesh scale that makes its largest dimension 1 world unit
	float TrailTimer = 0.0f;

	void Place(float Alpha);
};
