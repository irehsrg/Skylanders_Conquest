#include "SkylandersSpriteFX.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"

ASkylandersSpriteFX::ASkylandersSpriteFX()
{
	PrimaryActorTick.bCanEverTick = true;
	SetCanBeDamaged(false);
	// A root that exists at construction keeps the spawn transform (a root
	// swapped in afterwards would snap the effect to the map origin).
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

ASkylandersSpriteFX* ASkylandersSpriteFX::Spawn(const UObject* WorldContext, ESkyFX Kind, const FVector& Location,
	float Scale, const FLinearColor& Tint)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || World->GetNetMode() == NM_DedicatedServer) return nullptr;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASkylandersSpriteFX* FX = World->SpawnActor<ASkylandersSpriteFX>(ASkylandersSpriteFX::StaticClass(),
		Location, FRotator::ZeroRotator, Params);
	if (FX)
	{
		FX->Build(Kind, FMath::Max(Scale, 0.05f), Tint);
		FX->Age = 0.0f;
		FX->Tick(0.0f); // place every quad before the first rendered frame
	}
	return FX;
}

ASkylandersSpriteFX* ASkylandersSpriteFX::SpawnOnGround(const UObject* WorldContext, ESkyFX Kind,
	const FVector& Location, float Scale, const FLinearColor& Tint)
{
	// Lane floors top out at Z=0 everywhere on the map
	ASkylandersSpriteFX* FX = Spawn(WorldContext, Kind, FVector(Location.X, Location.Y, 0.0f), Scale, Tint);
	if (FX)
	{
		const float Lift = 55.0f * FMath::Max(Scale, 0.05f);
		for (FLayer& L : FX->Layers)
		{
			if (!L.bGround && L.Offset.Z == 0.0f) L.Offset.Z = Lift;
		}
		FX->Tick(0.0f);
	}
	return FX;
}

ESkyFX ASkylandersSpriteFX::ImpactFor(const AActor* Attacker)
{
	const FString Name = Attacker ? Attacker->GetClass()->GetName() : FString();
	if (Name.Contains(TEXT("Hex"))) return ESkyFX::MagicBurst;
	if (Name.Contains(TEXT("TreeRex"))) return ESkyFX::LeafBurst;
	if (Name.Contains(TEXT("Spyro"))) return ESkyFX::FireBurst;
	if (Name.Contains(TEXT("SkylandersCharacter"))) return ESkyFX::CoinImpact;
	return ESkyFX::HitSpark;
}

ASkylandersSpriteFX::FLayer& ASkylandersSpriteFX::AddLayer(const TCHAR* Texture, bool bAdditive,
	const FLinearColor& Color, int32 Cols, int32 Rows)
{
	static const TCHAR* PlanePath = TEXT("/Engine/BasicShapes/Plane");
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, PlanePath);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
		bAdditive ? TEXT("/Game/VFX/M_FXAdd") : TEXT("/Game/VFX/M_FXAlpha"));
	UTexture2D* Tex = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/VFX/Textures/%s"), Texture));

	UStaticMeshComponent* Quad = NewObject<UStaticMeshComponent>(this);
	Quad->SetupAttachment(RootComponent);
	Quad->SetUsingAbsoluteLocation(true);
	Quad->SetUsingAbsoluteRotation(true);
	Quad->SetUsingAbsoluteScale(true);
	Quad->SetStaticMesh(Plane);
	Quad->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Quad->SetCastShadow(false);
	Quad->bReceivesDecals = false;
	Quad->SetGenerateOverlapEvents(false);
	Quad->SetCanEverAffectNavigation(false);
	Quad->SetVisibility(false);
	Quad->RegisterComponent();

	UMaterialInstanceDynamic* Mat = nullptr;
	if (Base)
	{
		Mat = UMaterialInstanceDynamic::Create(Base, this);
		if (Tex) Mat->SetTextureParameterValue(TEXT("Texture"), Tex);
		Mat->SetVectorParameterValue(TEXT("Color"), Color);
		Mat->SetScalarParameterValue(TEXT("Cols"), static_cast<float>(Cols));
		Mat->SetScalarParameterValue(TEXT("Rows"), static_cast<float>(Rows));
		Mat->SetScalarParameterValue(TEXT("Opacity"), 0.0f);
		Quad->SetMaterial(0, Mat);
	}

	Quads.Add(Quad);
	Materials.Add(Mat);
	return Layers.AddDefaulted_GetRef();
}

void ASkylandersSpriteFX::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age > TotalLife)
	{
		Destroy();
		return;
	}

	const FVector Origin = GetActorLocation();
	FVector CamLoc = Origin + FVector(-400.0f, 0.0f, 300.0f);
	FVector CamRight = FVector::RightVector;
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				CamLoc = PC->PlayerCameraManager->GetCameraLocation();
				CamRight = FRotationMatrix(PC->PlayerCameraManager->GetCameraRotation()).GetUnitAxis(EAxis::Y);
			}
		}
	}

	for (int32 i = 0; i < Layers.Num(); ++i)
	{
		const FLayer& L = Layers[i];
		UStaticMeshComponent* Quad = Quads[i];
		if (!Quad) continue;

		const float LocalTime = Age - L.Delay;
		const float T = L.Life > 0.0f ? LocalTime / L.Life : 2.0f;
		if (T < 0.0f || T >= 1.0f)
		{
			if (Quad->IsVisible()) Quad->SetVisibility(false);
			continue;
		}

		// Decelerating travel: integrate v*exp(-drag*t), plus gravity
		const float Travel = L.Drag > 0.0f ? (1.0f - FMath::Exp(-L.Drag * LocalTime)) / L.Drag : LocalTime;
		FVector Pos = Origin + L.Offset + L.Velocity * Travel;
		Pos.Z -= 0.5f * L.Gravity * LocalTime * LocalTime;

		const float Ease = 1.0f - FMath::Square(1.0f - T); // fast out, slow in
		const float Size = FMath::Lerp(L.Size0, L.Size1, Ease);
		// Lane floors are at Z=0: keep upright sprites from being sliced by the ground
		if (!L.bGround) Pos.Z = FMath::Max(Pos.Z, Size * L.Aspect * 0.4f);
		const float RollDeg = L.Roll + L.RollSpeed * LocalTime;

		FQuat Rot;
		if (L.bGround)
		{
			Rot = FRotator(0.0f, RollDeg, 0.0f).Quaternion();
		}
		else
		{
			const FVector ToCam = (CamLoc - Pos).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			Rot = FRotationMatrix::MakeFromZX(ToCam, CamRight).ToQuat()
				* FQuat(FVector::UpVector, FMath::DegreesToRadians(RollDeg));
		}

		Quad->SetWorldLocationAndRotation(Pos, Rot);
		Quad->SetWorldScale3D(FVector(Size / 100.0f, Size * L.Aspect / 100.0f, 1.0f));
		if (!Quad->IsVisible()) Quad->SetVisibility(true);

		if (UMaterialInstanceDynamic* Mat = Materials[i])
		{
			const float Fade = T < L.FadeIn
				? T / FMath::Max(L.FadeIn, 0.001f)
				: 1.0f - (T - L.FadeIn) / FMath::Max(1.0f - L.FadeIn, 0.001f);
			Mat->SetScalarParameterValue(TEXT("Opacity"), L.Alpha * FMath::Clamp(Fade, 0.0f, 1.0f));
			const int32 Frame = L.FrameStart + FMath::Min(FMath::FloorToInt32(T * L.FrameCount), L.FrameCount - 1);
			Mat->SetScalarParameterValue(TEXT("Frame"), static_cast<float>(Frame));
		}
	}
}

void ASkylandersSpriteFX::Build(ESkyFX Kind, float S, const FLinearColor& Tint)
{
	auto Col = [&Tint](float R, float G, float B, float Boost = 1.0f)
	{
		// Kept modest: anything much past 1.5 burns out to white and loses its colour
		const float B2 = FMath::Max(1.0f, Boost * 0.5f);
		return FLinearColor(R * Tint.R * B2, G * Tint.G * B2, B * Tint.B * B2, 1.0f);
	};
	// One sprite that grows from Size0 to Size1 over Life
	auto Sprite = [this, S](const TCHAR* Tex, bool bAdd, const FLinearColor& C, float Life, float Size0, float Size1,
		float Alpha = 1.0f, float Delay = 0.0f) -> FLayer&
	{
		FLayer& L = AddLayer(Tex, bAdd, C);
		L.Life = Life; L.Size0 = Size0 * S; L.Size1 = Size1 * S; L.Alpha = Alpha; L.Delay = Delay;
		L.Roll = FMath::FRandRange(0.0f, 360.0f);
		return L;
	};
	auto Ground = [this, S](const TCHAR* Tex, bool bAdd, const FLinearColor& C, float Life, float Size0, float Size1,
		float Alpha = 1.0f, float Delay = 0.0f) -> FLayer&
	{
		FLayer& L = AddLayer(Tex, bAdd, C);
		L.Life = Life; L.Size0 = Size0 * S; L.Size1 = Size1 * S; L.Alpha = Alpha; L.Delay = Delay;
		L.bGround = true; L.Offset = FVector(0.0f, 0.0f, 4.0f);
		L.Roll = FMath::FRandRange(0.0f, 360.0f);
		return L;
	};
	// N particles thrown outward; Up biases them skyward
	auto Burst = [this, S](int32 Count, const TCHAR* Tex, bool bAdd, const FLinearColor& C, float Life, float Size0,
		float Size1, float Speed, float Up, float Gravity, int32 Cols = 1, int32 Rows = 1, int32 FramesPerParticle = 1)
	{
		for (int32 n = 0; n < Count; ++n)
		{
			FLayer& L = AddLayer(Tex, bAdd, C, Cols, Rows);
			L.Life = Life * FMath::FRandRange(0.75f, 1.15f);
			L.Size0 = Size0 * S * FMath::FRandRange(0.8f, 1.2f);
			L.Size1 = Size1 * S * FMath::FRandRange(0.8f, 1.2f);
			FVector Dir = FMath::VRand();
			Dir.Z = FMath::Abs(Dir.Z) * 0.6f + Up;
			L.Velocity = Dir.GetSafeNormal() * Speed * S * FMath::FRandRange(0.6f, 1.2f);
			L.Gravity = Gravity * S;
			L.Drag = 2.5f;
			L.Roll = FMath::FRandRange(0.0f, 360.0f);
			L.RollSpeed = FMath::FRandRange(-220.0f, 220.0f);
			const int32 Total = Cols * Rows;
			if (FramesPerParticle <= 1)
			{
				L.FrameStart = FMath::RandRange(0, Total - 1);
			}
			else
			{
				L.FrameStart = FMath::RandRange(0, FMath::Max(0, Total - FramesPerParticle));
				L.FrameCount = FramesPerParticle;
			}
			L.FadeIn = 0.15f;
		}
	};

	switch (Kind)
	{
	case ESkyFX::MuzzleFlash:
		Sprite(TEXT("T_FX_Spikes"), true, Col(1.0f, 0.85f, 0.45f, 3.0f), 0.09f, 45.0f, 110.0f);
		Sprite(TEXT("T_FX_Flash"), true, Col(1.0f, 0.9f, 0.6f, 3.0f), 0.11f, 60.0f, 150.0f);
		Sprite(TEXT("T_FX_Glow"), true, Col(1.0f, 0.55f, 0.15f, 1.5f), 0.18f, 130.0f, 70.0f, 0.8f);
		Burst(2, TEXT("T_FX_Smoke"), false, FLinearColor(0.75f, 0.72f, 0.68f), 0.55f, 30.0f, 90.0f, 60.0f, 0.8f, -40.0f);
		break;

	case ESkyFX::HitSpark:
		Sprite(TEXT("T_FX_HitFlash"), true, Col(1.0f, 0.95f, 0.8f, 2.5f), 0.14f, 40.0f, 130.0f);
		Sprite(TEXT("T_FX_HitLines"), true, Col(1.0f, 0.9f, 0.6f, 2.5f), 0.18f, 60.0f, 180.0f);
		Sprite(TEXT("T_FX_Ring"), true, Col(1.0f, 0.8f, 0.5f, 1.5f), 0.24f, 30.0f, 170.0f, 0.8f);
		Burst(4, TEXT("T_FX_Star4"), true, Col(1.0f, 0.9f, 0.6f, 2.0f), 0.3f, 26.0f, 6.0f, 320.0f, 0.3f, 300.0f);
		break;

	case ESkyFX::CoinImpact:
		Sprite(TEXT("T_FX_Flash"), true, Col(1.0f, 0.8f, 0.25f, 3.0f), 0.13f, 50.0f, 160.0f);
		Sprite(TEXT("T_FX_Ring"), true, Col(1.0f, 0.75f, 0.2f, 2.0f), 0.26f, 30.0f, 190.0f, 0.9f);
		Sprite(TEXT("T_FX_Star"), true, Col(1.0f, 0.9f, 0.5f, 2.0f), 0.22f, 110.0f, 40.0f);
		Burst(3, TEXT("T_FX_GoldA"), false, Col(1.0f, 1.0f, 1.0f, 1.3f), 0.5f, 20.0f, 14.0f, 300.0f, 0.6f, 900.0f);
		Burst(3, TEXT("T_FX_GoldB"), false, Col(1.0f, 1.0f, 1.0f, 1.3f), 0.5f, 20.0f, 14.0f, 300.0f, 0.6f, 900.0f);
		break;

	case ESkyFX::Explosion:
		Sprite(TEXT("T_FX_Burst"), false, Col(1.0f, 0.85f, 0.45f, 2.0f), 0.08f, 160.0f, 380.0f).Offset = FVector(0, 0, 60.0f * S);
		Sprite(TEXT("T_FX_Flash"), true, Col(1.0f, 0.8f, 0.4f, 3.5f), 0.22f, 260.0f, 800.0f).Offset = FVector(0, 0, 60.0f * S);
		Sprite(TEXT("T_FX_Glow"), true, Col(1.0f, 0.45f, 0.1f, 1.6f), 0.4f, 520.0f, 900.0f, 0.9f).Offset = FVector(0, 0, 60.0f * S);
		Ground(TEXT("T_FX_Ring"), true, Col(1.0f, 0.7f, 0.3f, 2.0f), 0.45f, 120.0f, 780.0f);
		Ground(TEXT("T_FX_Dirt"), false, FLinearColor(0.45f, 0.35f, 0.25f), 0.7f, 260.0f, 620.0f, 0.9f);
		Burst(8, TEXT("T_FX_FireSheet"), true, Col(1.0f, 0.75f, 0.4f, 2.5f), 0.5f, 110.0f, 190.0f, 520.0f, 0.5f, -150.0f, 8, 8, 8);
		Burst(6, TEXT("T_FX_SmokeSheet"), false, FLinearColor(0.35f, 0.32f, 0.3f), 1.1f, 150.0f, 360.0f, 300.0f, 0.9f, -120.0f, 4, 4);
		for (int32 i = Layers.Num() - 6; i < Layers.Num(); ++i) { Layers[i].Delay = 0.08f; Layers[i].Alpha = 0.85f; }
		break;

	case ESkyFX::MagicBurst:
		Sprite(TEXT("T_FX_Star"), true, Col(0.8f, 0.5f, 1.0f, 3.0f), 0.2f, 60.0f, 240.0f);
		Sprite(TEXT("T_FX_Glow"), true, Col(0.55f, 0.2f, 1.0f, 1.6f), 0.35f, 220.0f, 320.0f, 0.9f);
		Sprite(TEXT("T_FX_Lightning"), true, Col(0.85f, 0.7f, 1.0f, 2.5f), 0.16f, 160.0f, 260.0f);
		Ground(TEXT("T_FX_MagicRing"), true, Col(0.7f, 0.4f, 1.0f, 3.0f), 0.5f, 80.0f, 420.0f);
		Burst(5, TEXT("T_FX_Wisp"), true, Col(0.6f, 0.35f, 1.0f, 1.8f), 0.6f, 70.0f, 150.0f, 160.0f, 1.2f, -200.0f);
		break;

	case ESkyFX::LeafBurst:
		Sprite(TEXT("T_FX_Glow"), true, Col(0.4f, 1.0f, 0.3f, 1.4f), 0.3f, 200.0f, 340.0f, 0.8f);
		Sprite(TEXT("T_FX_Flash"), true, Col(0.7f, 1.0f, 0.5f, 2.5f), 0.14f, 80.0f, 260.0f);
		Ground(TEXT("T_FX_Ring"), true, Col(0.6f, 1.0f, 0.4f, 1.6f), 0.4f, 60.0f, 420.0f);
		Ground(TEXT("T_FX_Dirt"), false, FLinearColor(0.4f, 0.32f, 0.22f), 0.6f, 160.0f, 380.0f, 0.9f);
		Burst(10, TEXT("T_FX_Leaf"), false, FLinearColor(1.0f, 1.0f, 1.0f), 0.9f, 34.0f, 28.0f, 420.0f, 0.8f, 700.0f);
		break;

	case ESkyFX::FireBurst:
		Sprite(TEXT("T_FX_Flash"), true, Col(1.0f, 0.7f, 0.3f, 3.0f), 0.15f, 80.0f, 300.0f);
		Sprite(TEXT("T_FX_Glow"), true, Col(1.0f, 0.4f, 0.08f, 1.6f), 0.35f, 240.0f, 380.0f, 0.9f);
		Burst(8, TEXT("T_FX_FireSheet"), true, Col(1.0f, 0.75f, 0.4f, 2.5f), 0.45f, 70.0f, 130.0f, 300.0f, 0.7f, -200.0f, 8, 8, 8);
		Burst(3, TEXT("T_FX_Smoke"), false, FLinearColor(0.3f, 0.28f, 0.26f), 0.8f, 80.0f, 200.0f, 120.0f, 1.0f, -100.0f);
		break;

	case ESkyFX::DeathPuff:
		Sprite(TEXT("T_FX_Glow"), true, Col(1.0f, 1.0f, 1.0f, 1.2f), 0.25f, 120.0f, 260.0f, 0.7f).Offset = FVector(0, 0, 40.0f * S);
		Burst(5, TEXT("T_FX_SmokeSheet"), false, Col(0.85f, 0.85f, 0.9f), 0.8f, 70.0f, 190.0f, 150.0f, 0.6f, -80.0f, 4, 4);
		Burst(5, TEXT("T_FX_Star4"), true, Col(1.0f, 0.95f, 0.7f, 2.0f), 0.6f, 30.0f, 8.0f, 220.0f, 1.0f, 150.0f);
		break;

	case ESkyFX::LevelUp:
		Ground(TEXT("T_FX_Ring"), true, Col(1.0f, 0.85f, 0.3f, 2.5f), 0.6f, 60.0f, 420.0f);
		Ground(TEXT("T_FX_RingSpiky"), true, Col(1.0f, 0.9f, 0.5f, 2.0f), 0.7f, 60.0f, 520.0f, 1.0f, 0.15f);
		Sprite(TEXT("T_FX_Glow"), true, Col(1.0f, 0.8f, 0.3f, 1.4f), 0.6f, 260.0f, 420.0f, 0.7f).Offset = FVector(0, 0, 90.0f * S);
		Sprite(TEXT("T_FX_Streak"), true, Col(1.0f, 0.9f, 0.5f, 2.5f), 0.5f, 120.0f, 180.0f).Offset = FVector(0, 0, 160.0f * S);
		Layers.Last().Aspect = 3.0f; Layers.Last().Roll = 0.0f;
		Burst(8, TEXT("T_FX_Star"), true, Col(1.0f, 0.9f, 0.5f, 2.5f), 0.9f, 50.0f, 10.0f, 260.0f, 1.6f, -150.0f);
		break;

	case ESkyFX::GroundShock:
		Ground(TEXT("T_FX_RingSpiky"), true, Col(1.0f, 0.9f, 0.7f, 2.5f), 0.35f, 100.0f, 700.0f);
		Ground(TEXT("T_FX_Ring"), true, Col(1.0f, 0.8f, 0.5f, 1.8f), 0.5f, 60.0f, 800.0f, 0.9f, 0.05f);
		Ground(TEXT("T_FX_Dirt"), false, FLinearColor(0.45f, 0.36f, 0.26f), 0.7f, 240.0f, 640.0f, 0.9f);
		Burst(6, TEXT("T_FX_SmokeHeavy"), false, FLinearColor(0.6f, 0.52f, 0.42f), 0.9f, 140.0f, 320.0f, 380.0f, 0.15f, 0.0f);
		break;
	}

	TotalLife = 0.0f;
	for (const FLayer& L : Layers)
	{
		TotalLife = FMath::Max(TotalLife, L.Delay + L.Life);
	}
	TotalLife += 0.05f;
}

// "sky.FX <0-9> [scale]" - play one effect 300 units in front of the player, for tuning by eye.
static FAutoConsoleCommandWithWorldAndArgs GSkyFXPreviewCmd(
	TEXT("sky.FX"),
	TEXT("Play a sprite effect in front of the player: sky.FX <kind 0-9> [scale]"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (!World || Args.Num() < 1) return;
		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
		if (!Pawn) return;
		const int32 Kind = FMath::Clamp(FCString::Atoi(*Args[0]), 0, static_cast<int32>(ESkyFX::GroundShock));
		const float Scale = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 1.0f;
		const FVector Forward = FRotator(0.0f, PC->GetControlRotation().Yaw, 0.0f).Vector();
		const FVector Where = Pawn->GetActorLocation() + Forward * 300.0f;
		const ESkyFX FXKind = static_cast<ESkyFX>(Kind);
		const bool bGrounded = FXKind == ESkyFX::Explosion || FXKind == ESkyFX::MagicBurst || FXKind == ESkyFX::LeafBurst
			|| FXKind == ESkyFX::FireBurst || FXKind == ESkyFX::DeathPuff || FXKind == ESkyFX::LevelUp
			|| FXKind == ESkyFX::GroundShock;
		if (bGrounded) ASkylandersSpriteFX::SpawnOnGround(World, FXKind, Where, Scale);
		else ASkylandersSpriteFX::Spawn(World, FXKind, Where, Scale);
	}));
