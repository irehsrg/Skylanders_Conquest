#include "SkylandersAbilityProp.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

ASkylandersAbilityProp::ASkylandersAbilityProp()
{
	PrimaryActorTick.bCanEverTick = true;

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->SetMobility(EComponentMobility::Movable);
}

ASkylandersAbilityProp* ASkylandersAbilityProp::Launch(const UObject* WorldContext, const TCHAR* MeshPath, const FSkyPropFlight& InFlight)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || !MeshPath) return nullptr;
	UStaticMesh* PropMesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
	if (!PropMesh) return nullptr; // missing content draws nothing, on purpose

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASkylandersAbilityProp* Prop = World->SpawnActor<ASkylandersAbilityProp>(
		ASkylandersAbilityProp::StaticClass(), InFlight.Start, FRotator::ZeroRotator, Params);
	if (!Prop) return nullptr;

	Prop->Flight = InFlight;
	Prop->Mesh->SetStaticMesh(PropMesh);
	const FVector Extent = PropMesh->GetBounds().BoxExtent;
	Prop->UnitScale = 1.0f / FMath::Max(2.0f * Extent.GetMax(), 1.0f);
	if (InFlight.MaterialPath)
	{
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, InFlight.MaterialPath))
		{
			UMaterialInstanceDynamic* Dyn = UMaterialInstanceDynamic::Create(Base, Prop);
			Dyn->SetVectorParameterValue(FName("Color"), InFlight.Color);
			if (InFlight.Opacity >= 0.0f) Dyn->SetScalarParameterValue(FName("Opacity"), InFlight.Opacity);
			for (int32 Slot = 0; Slot < Prop->Mesh->GetNumMaterials(); ++Slot) Prop->Mesh->SetMaterial(Slot, Dyn);
		}
	}
	Prop->Mesh->SetVisibility(InFlight.StartDelay <= 0.0f);
	Prop->Place(InFlight.TravelTime > 0.0f ? 0.0f : 1.0f);
	return Prop;
}

void ASkylandersAbilityProp::Rain(const UObject* WorldContext, const TCHAR* MeshPath, const FVector& GroundCenter, float Radius,
	int32 Count, float Height, float FallTime, float Stagger, FSkyPropFlight Template)
{
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// Even spread: golden-angle spiral, jittered a little
		const float Angle = Index * 2.39996f + FMath::FRandRange(-0.3f, 0.3f);
		const float Dist = Radius * FMath::Sqrt((Index + 0.5f) / Count) * FMath::FRandRange(0.85f, 1.0f);
		const FVector Ground = GroundCenter + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 0.0f);

		FSkyPropFlight Drop = Template;
		Drop.End = Ground;
		Drop.Start = Ground + FVector(FMath::FRandRange(-60.0f, 60.0f), FMath::FRandRange(-60.0f, 60.0f), Height);
		Drop.TravelTime = FallTime;
		Drop.StartDelay = Template.StartDelay + Stagger * Index;
		Drop.MeshRotation = Template.MeshRotation + FRotator(0.0f, FMath::FRandRange(0.0f, 360.0f), 0.0f);
		Launch(WorldContext, MeshPath, Drop);
	}
}

void ASkylandersAbilityProp::Place(float Alpha)
{
	Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);
	FVector Position = FMath::Lerp(Flight.Start, Flight.End, Alpha);
	Position.Z += 4.0f * Flight.ArcHeight * Alpha * (1.0f - Alpha);

	FRotator Facing = FRotator::ZeroRotator;
	if (Flight.bFaceTravel)
	{
		FVector Travel = Flight.End - Flight.Start;
		Travel.Z += 4.0f * Flight.ArcHeight * (1.0f - 2.0f * Alpha); // slope of the arc
		if (!Travel.IsNearlyZero()) Facing = Travel.Rotation();
	}
	const FQuat Rotation = Facing.Quaternion() * SpinNow.Quaternion() * Flight.MeshRotation.Quaternion();
	SetActorLocationAndRotation(Position, Rotation);

	float Size = Flight.Size;
	if (Flight.EndSize >= 0.0f) Size = FMath::Lerp(Flight.Size, Flight.EndSize, Alpha);
	Mesh->SetWorldScale3D(FVector(Size * UnitScale * FMath::Clamp((Elapsed - Flight.StartDelay) / 0.08f + 0.2f, 0.2f, 1.0f)));
}

void ASkylandersAbilityProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Elapsed += DeltaSeconds;

	const float Active = Elapsed - Flight.StartDelay;
	if (Active < 0.0f) return;
	if (!Mesh->IsVisible()) Mesh->SetVisibility(true);

	// Tumble only in flight: a prop that lingers comes to rest upright
	SpinNow = bArrived ? FRotator::ZeroRotator : SpinNow + Flight.Spin * DeltaSeconds;

	if (!bArrived)
	{
		const float Alpha = (Flight.TravelTime > 0.0f) ? Active / Flight.TravelTime : 1.0f;
		Place(Alpha);
		if (Flight.bTrail)
		{
			TrailTimer -= DeltaSeconds;
			if (TrailTimer <= 0.0f)
			{
				TrailTimer = Flight.TrailEvery;
				ASkylandersSpriteFX::Spawn(this, Flight.TrailKind, GetActorLocation(), Flight.TrailScale, Flight.TrailTint);
			}
		}
		if (Alpha >= 1.0f)
		{
			bArrived = true;
			if (Flight.bImpactFX)
			{
				ASkylandersSpriteFX::Spawn(this, Flight.ImpactKind, Flight.End, Flight.ImpactScale, Flight.ImpactTint);
			}
			if (Flight.Linger <= 0.0f)
			{
				Destroy();
			}
		}
		return;
	}

	Place(1.0f);
	if (Active >= Flight.TravelTime + Flight.Linger)
	{
		Destroy();
	}
}
