// Skylanders Conquest - Map Builder Implementation (Joust Layout)

#include "SkylandersMapBuilder.h"
#include "SkylandersTower.h"
#include "SkylandersTitan.h"
#include "SkylandersMinionSpawner.h"
#include "SkylandersBuffCamp.h"
#include "SkylandersSpawnArea.h"
#include "SkylandersEnemyGod.h"
#include "SkylandersTelemetry.h"
#include "SkylandersGameInstance.h"
#include "SkylandersSmokeTest.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Misc/Paths.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/Pawn.h"

ASkylandersMapBuilder::ASkylandersMapBuilder()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	BlueTower = nullptr;
	BluePhoenix = nullptr;
	BlueTitan = nullptr;
	BlueSpawner = nullptr;
	BlueSpawnArea = nullptr;
	RedTower = nullptr;
	RedPhoenix = nullptr;
	RedTitan = nullptr;
	RedSpawner = nullptr;
	RedSpawnArea = nullptr;
	BullDemonKing = nullptr;
	DamageCamp = nullptr;
	MidCamp = nullptr;
	BlueBlueBuff = nullptr;
	RedBlueBuff = nullptr;
}

void ASkylandersMapBuilder::BeginPlay()
{
	Super::BeginPlay();
	BuildMap();
}

// Defined later in this file; forward-declared so BuildMap can fill terrain.
static AActor* SpawnColoredPrimitive(UWorld* World, const TCHAR* MeshPath,
	const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Color,
	const TCHAR* Label, const TCHAR* MaterialPath = nullptr);

// Real ripped level_505 geometry, imported by Scripts/ImportLevelGeometry.py.
// Only meshes that survived the rip with sane bounds are listed here -- a lot of
// the level_505 statics carry infinite/degenerate vertex data and either refuse
// to import or come in with astronomically large bounds (see docs/ASSET-EXTRACTION.md).
// BaseZ is the mesh's own bottom in local space; placing it at world height H
// means spawning at H - BaseZ*Scale so it sits ON the surface rather than in it.
namespace L505
{
	// The /Dress copies carry their real textures (Scripts/ImportDressing.py)
	static const TCHAR* RockBig   = TEXT("/Game/Environment/Dress/1505_rock02");
	static const TCHAR* RockSmall = TEXT("/Game/Environment/Dress/l505_rock04");
	static const TCHAR* Trees     = TEXT("/Game/Environment/Dress/L505_trees");
	static const TCHAR* Grass     = TEXT("/Game/Environment/Dress/L505_grass");

	// The mesh's own bottom in local space, read from its bounds
	static float MeshBase(const TCHAR* Path)
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!Mesh) return 0.0f;
		const FBoxSphereBounds B = Mesh->GetBounds();
		return B.Origin.Z - B.BoxExtent.Z;
	}

	// Deterministic per-cell noise: the map is rebuilt every BeginPlay, and a
	// FMath::Rand()-driven scatter would reshuffle the scenery on every match.
	static float Hash01(int32 X, int32 Y, int32 Salt)
	{
		uint32 H = uint32(X * 73856093) ^ uint32(Y * 19349663) ^ uint32(Salt * 83492791);
		H ^= H >> 13; H *= 0x85ebca6bu; H ^= H >> 16;
		return float(H & 0xFFFFFFu) / float(0x1000000u);
	}
}

// Decorative real-geometry prop. Unlike SpawnColoredPrimitive this can opt out of
// collision: scenery sitting on the out-of-bounds blocks must not add its own
// blockers (the block underneath already stops the player) and lane-side foliage
// must never snag pathing.
static AActor* SpawnDecorMesh(UWorld* World, const TCHAR* MeshPath, const FVector& Loc,
	const FRotator& Rot, const FVector& Scale, const TCHAR* Label,
	const TCHAR* MaterialPath, bool bCollide)
{
	if (!World) return nullptr;

	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
	if (!Mesh) return nullptr;   // asset not imported yet -- skip silently

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), Loc, Rot, Params);
	if (!A) return nullptr;

	UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(A);
	A->SetRootComponent(MeshComp);
	MeshComp->RegisterComponent();
	MeshComp->SetStaticMesh(Mesh);
	// Re-apply after RegisterComponent: swapping in a new root discards the
	// spawn transform, which would stack every prop at the origin.
	A->SetActorLocationAndRotation(Loc, Rot);
	MeshComp->SetWorldScale3D(Scale);
	MeshComp->SetCollisionEnabled(bCollide ? ECollisionEnabled::QueryAndPhysics
										   : ECollisionEnabled::NoCollision);

	// Textured imports keep their own materials
	const bool bOwnMaterials = FCString::Strstr(MeshPath, TEXT("/Environment/Dress/")) != nullptr;
	if (UMaterialInterface* BaseMat = bOwnMaterials ? nullptr : LoadObject<UMaterialInterface>(nullptr, MaterialPath))
	{
		MeshComp->SetMaterial(0, BaseMat);
	}

#if WITH_EDITOR
	A->SetActorLabel(Label);
#endif
	return A;
}

// 2D distance from point P to segment A-B (for lane-corridor walkability tests)
static float DistPointToSeg2D(const FVector2D& P, const FVector2D& A, const FVector2D& B)
{
	FVector2D AB = B - A;
	float Len2 = AB.SizeSquared();
	if (Len2 < 1.0f) return FVector2D::Distance(P, A);
	float T = FMath::Clamp(FVector2D::DotProduct(P - A, AB) / Len2, 0.0f, 1.0f);
	return FVector2D::Distance(P, A + AB * T);
}

void ASkylandersMapBuilder::BuildMap()
{
	UWorld* World = GetWorld();
	if (!World) return;

	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	UE_LOG(LogTemp, Log, TEXT("=== Building Joust V2 Map ==="));

	// Palette (unlit flat colors). ONE solid ground colour — the old multi-color
	// lane/jungle/base pieces overlapped coplanar and z-fought (clipping/flicker).
	const FLinearColor Ground(0.16f, 0.36f, 0.16f);     // single solid grass

	// ========================================================================
	// LANE CENTERLINE (blue -X -> red +X), a point-symmetric serpentine, scaled
	// up ~1.8x vs the first pass so lane traversal matches SMITE Joust (~18s).
	// Used only for the minion waypoint paths now (the ground is one flat color).
	// ========================================================================
	// Mirror-symmetric across X=0: the red half is the exact reflection of the
	// blue half (same lateral Y, flipped X), so both teams' sides are identical.
	TArray<FVector> LanePath;
	LanePath.Add(FVector(-8300, 0, 0));      // blue base mouth
	LanePath.Add(FVector(-6100, 1000, 0));
	LanePath.Add(FVector(-3400, -650, 0));
	LanePath.Add(FVector(0, 0, 0));          // mid
	LanePath.Add(FVector(3400, -650, 0));    // mirror of (-3400,-650)
	LanePath.Add(FVector(6100, 1000, 0));    // mirror of (-6100,1000)
	LanePath.Add(FVector(8300, 0, 0));       // red base mouth

	// ========================================================================
	// FLOOR — ONE big solid plane (top at Z=0). No overlapping pieces, so no
	// z-fighting. Walls define the bounds; the map shape reads from structure
	// and camp placement + the serpentine minion lane.
	// ========================================================================
	// One big grass ground plane (stylized grass material)
	SpawnColoredPrimitive(World, TEXT("/Engine/BasicShapes/Cube"),
		FVector(0.0f, 0.0f, -10.0f), FRotator::ZeroRotator, FVector(270.0f, 105.0f, 0.2f),
		Ground, TEXT("MapGround"), TEXT("/Game/Environment/M_Ground.M_Ground"));

	// ========================================================================
	// CARVE THE JOUST SHAPE: the walkable area is a set of rounded chambers
	// (bases + jungle pockets) linked by corridors (the serpentine lane +
	// connectors). Everything OUTSIDE that shape gets filled with raised dark
	// terrain, so the green silhouette reads like the real map (green=walkable,
	// dark=out of bounds) instead of a rectangle. Grid fill = no z-fighting.
	// ========================================================================

	// Walkable rounded areas: (X, Y, Radius)
	TArray<FVector> WalkCircles;
	WalkCircles.Add(FVector(-10000, 0, 3000));   // blue base chamber
	WalkCircles.Add(FVector(10000, 0, 3000));    // red base chamber
	for (const FVector& P : LanePath) WalkCircles.Add(FVector(P.X, P.Y, 950)); // round the lane bends
	WalkCircles.Add(FVector(-5800, 2800, 1400)); // blue mana jungle room
	WalkCircles.Add(FVector(5800, 2800, 1400));  // red mana jungle room (mirror)
	WalkCircles.Add(FVector(0, -1600, 1250));    // contested red/damage buff room (center)
	WalkCircles.Add(FVector(0, 3400, 1600));     // Bull Demon pit
	WalkCircles.Add(FVector(0, -3400, 1400));    // Harpies
	WalkCircles.Add(FVector(-3800, 300, 700));   // blue tower nook
	WalkCircles.Add(FVector(3800, 300, 700));    // red tower nook (mirror)
	WalkCircles.Add(FVector(7500, 0, 900));      // enemy god (red base approach)

	// Walkable corridors: A -> B with half-width (packed as X,Y,X,Y,HW)
	TArray<float> Corrs;
	auto AddCorr = [&](FVector2D A, FVector2D B, float HW)
	{ Corrs.Add(A.X); Corrs.Add(A.Y); Corrs.Add(B.X); Corrs.Add(B.Y); Corrs.Add(HW); };
	for (int32 i = 0; i < LanePath.Num() - 1; i++)
		AddCorr(FVector2D(LanePath[i].X, LanePath[i].Y), FVector2D(LanePath[i + 1].X, LanePath[i + 1].Y), 820.0f);
	AddCorr(FVector2D(-10000, 0), FVector2D(-8300, 0), 1000.0f);   // blue base -> lane
	AddCorr(FVector2D(10000, 0), FVector2D(8300, 0), 1000.0f);     // red base -> lane
	AddCorr(FVector2D(-5800, 2800), FVector2D(-6100, 1000), 560.0f); // blue mana -> lane
	AddCorr(FVector2D(5800, 2800), FVector2D(6100, 1000), 560.0f);   // red mana -> lane (mirror)
	AddCorr(FVector2D(0, -1600), FVector2D(0, 0), 620.0f);        // contested buff -> mid lane
	AddCorr(FVector2D(0, 3400), FVector2D(0, 0), 560.0f);         // Bull -> mid
	AddCorr(FVector2D(0, -3400), FVector2D(0, 0), 560.0f);        // Harpies -> mid

	// Fill the out-of-bounds with raised dark terrain
	const FLinearColor Terrain(0.05f, 0.06f, 0.05f);
	const float PX = 12600.0f, PY = 4700.0f, Cell = 460.0f;
	const float TerrainTop = 230.0f;   // top face of the raised blocks below

	auto IsWalkable = [&](const FVector2D& Pt) -> bool
	{
		for (const FVector& C : WalkCircles)
		{
			if (FVector2D::Distance(Pt, FVector2D(C.X, C.Y)) < C.Z) return true;
		}
		for (int32 i = 0; i + 4 < Corrs.Num(); i += 5)
		{
			if (DistPointToSeg2D(Pt, FVector2D(Corrs[i], Corrs[i + 1]),
				FVector2D(Corrs[i + 2], Corrs[i + 3])) < Corrs[i + 4]) return true;
		}
		return false;
	};

	for (float gx = -PX; gx <= PX; gx += Cell)
	{
		for (float gy = -PY; gy <= PY; gy += Cell)
		{
			const FVector2D Pt(gx, gy);
			const bool bWalk = IsWalkable(Pt);

			// A cell on the seam between walkable and out-of-bounds. Dressing the
			// seam is what actually reads as level art -- trees line the playable
			// edge, grass tufts spill onto the near side of it.
			const bool bEdge =
				IsWalkable(Pt + FVector2D(Cell, 0)) != bWalk ||
				IsWalkable(Pt - FVector2D(Cell, 0)) != bWalk ||
				IsWalkable(Pt + FVector2D(0, Cell)) != bWalk ||
				IsWalkable(Pt - FVector2D(0, Cell)) != bWalk;

			// Deterministic jitter so scenery is identical every match.
			const int32 CX = FMath::RoundToInt(gx / Cell), CY = FMath::RoundToInt(gy / Cell);
			const float R0 = L505::Hash01(CX, CY, 1), R1 = L505::Hash01(CX, CY, 2);
			const float R2 = L505::Hash01(CX, CY, 3), R3 = L505::Hash01(CX, CY, 4);
			const FRotator Yaw(0.0f, R1 * 360.0f, 0.0f);
			const FVector Jitter(gx + (R2 - 0.5f) * Cell * 0.55f,
								 gy + (R3 - 0.5f) * Cell * 0.55f, 0.0f);

			if (bWalk)
			{
				// Grass tufts just inside the playable edge. No collision: these sit
				// on the walkable deck and must not catch pawns or navmesh.
				if (bEdge && R0 < 0.30f)
				{
					const float S = 0.8f + R2 * 0.7f;
					SpawnDecorMesh(World, L505::Grass,
						FVector(Jitter.X, Jitter.Y, -L505::MeshBase(L505::Grass) * S), Yaw, FVector(S),
						TEXT("MapGrassTuft"), TEXT("/Game/Environment/M_Ground.M_Ground"), false);
				}
				continue;
			}

			// raised rock block (base at Z=0, top ~Z=230), slightly oversized so neighbours abut
			SpawnColoredPrimitive(World, TEXT("/Engine/BasicShapes/Cube"),
				FVector(gx, gy, 115.0f), FRotator::ZeroRotator,
				FVector(Cell / 100.0f * 1.04f, Cell / 100.0f * 1.04f, 2.3f), Terrain, TEXT("MapTerrain"),
				TEXT("/Game/Environment/M_Terrain.M_Terrain"));

			// Real geometry on top of the block. The block keeps the gap-free
			// silhouette and does the blocking, so all of this is collision-free.
			// Along the seam, mix spires and boulders. An unbroken line of spires
			// reads as a picket fence; breaking it up with rock keeps the barrier
			// legible without looking placed by a machine.
			if (bEdge && R0 < 0.32f)
			{
				const float S = 0.40f + R2 * 0.25f;
				SpawnDecorMesh(World, L505::Trees,
					FVector(Jitter.X, Jitter.Y, TerrainTop - L505::MeshBase(L505::Trees) * S), Yaw, FVector(S),
					TEXT("MapTreeline"), TEXT("/Game/Environment/M_Terrain.M_Terrain"), false);
			}
			// Dense along the visible seam, sparse in the deep out-of-bounds the
			// player never gets close to -- that back field is pure actor cost.
			else if (R0 < (bEdge ? 0.75f : 0.28f))
			{
				const bool bBig = R0 < 0.15f;
				const float S = bBig ? (0.5f + R2 * 0.4f) : (0.8f + R2 * 0.8f);
				SpawnDecorMesh(World, bBig ? L505::RockBig : L505::RockSmall,
					FVector(Jitter.X, Jitter.Y,
							TerrainTop - L505::MeshBase(bBig ? L505::RockBig : L505::RockSmall) * S),
					Yaw, FVector(S), TEXT("MapRock"),
					TEXT("/Game/Environment/M_Terrain.M_Terrain"), false);
			}
		}
	}

	// ========================================================================
	// STRUCTURES — deferred so Team/bIsPhoenix are set before BeginPlay
	// ========================================================================
	auto SpawnStructureTower = [&](FVector Loc, ETowerTeam Team, const TCHAR* Name,
		bool bPhoenix, float Dmg, float Range) -> ASkylandersTower*
	{
		FTransform T(FRotator::ZeroRotator, Loc);
		ASkylandersTower* Tw = World->SpawnActorDeferred<ASkylandersTower>(
			ASkylandersTower::StaticClass(), T, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Tw)
		{
			Tw->Team = Team;
			Tw->TowerName = Name;
			Tw->bIsPhoenix = bPhoenix;
			Tw->AttackDamage = Dmg;
			if (bPhoenix)
			{
				Tw->MaxHealth = 3500.0f;
				Tw->CurrentHealth = 3500.0f;
				Tw->AttackRange = Range;
				Tw->PhoenixRespawnTime = 180.0f;
			}
			Tw->FinishSpawning(T);
		}
		return Tw;
	};

	auto SpawnTitanFor = [&](FVector Loc, ETowerTeam Team, const TCHAR* Name) -> ASkylandersTitan*
	{
		FTransform T(FRotator::ZeroRotator, Loc);
		ASkylandersTitan* Ti = World->SpawnActorDeferred<ASkylandersTitan>(
			ASkylandersTitan::StaticClass(), T, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Ti)
		{
			Ti->Team = Team;
			Ti->TitanName = Name;
			Ti->AttackDamage = 250.0f;
			Ti->FinishSpawning(T);
		}
		return Ti;
	};

	auto SpawnAreaFor = [&](FVector Loc, ETowerTeam Team) -> ASkylandersSpawnArea*
	{
		FTransform T(FRotator::ZeroRotator, Loc);
		ASkylandersSpawnArea* A = World->SpawnActorDeferred<ASkylandersSpawnArea>(
			ASkylandersSpawnArea::StaticClass(), T, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (A) { A->Team = Team; A->FinishSpawning(T); }
		return A;
	};

	// Blue (negative X): Spawn > Titan > Phoenix > Tower(on lane). Generous
	// spacing so the meshes don't overlap; spawn pulled well back from the Titan.
	BlueSpawnArea = SpawnAreaFor(FVector(-11500, 0, 0), ETowerTeam::Friendly);
	BlueTitan = SpawnTitanFor(FVector(-9500, 0, 150), ETowerTeam::Friendly, TEXT("Blue Titan"));
	BluePhoenix = SpawnStructureTower(FVector(-7000, 0, 15), ETowerTeam::Friendly, TEXT("Blue Phoenix"), true, 220.0f, 1000.0f);
	BlueTower = SpawnStructureTower(FVector(-3800, 300, 15), ETowerTeam::Friendly, TEXT("Blue Tower"), false, 150.0f, 0.0f);

	// Red (positive X): mirror
	RedSpawnArea = SpawnAreaFor(FVector(11500, 0, 0), ETowerTeam::Enemy);
	RedTitan = SpawnTitanFor(FVector(9500, 0, 150), ETowerTeam::Enemy, TEXT("Red Titan"));
	RedPhoenix = SpawnStructureTower(FVector(7000, 0, 15), ETowerTeam::Enemy, TEXT("Red Phoenix"), true, 220.0f, 1000.0f);
	RedTower = SpawnStructureTower(FVector(3800, 300, 15), ETowerTeam::Enemy, TEXT("Red Tower"), false, 150.0f, 0.0f); // mirror of blue tower

	// Minion spawners + lane waypoint paths (spawn -> enemy base)
	BlueSpawner = World->SpawnActor<ASkylandersMinionSpawner>(
		ASkylandersMinionSpawner::StaticClass(), FVector(-8300, 0, 0), FRotator::ZeroRotator, SP);
	if (BlueSpawner)
	{
		BlueSpawner->Team = ETowerTeam::Friendly;
		BlueSpawner->LaneTargetPoint = FVector(9500, 0, 0);
		for (int32 i = 1; i < LanePath.Num(); i++) BlueSpawner->LaneWaypoints.Add(LanePath[i]);
		BlueSpawner->LaneWaypoints.Add(FVector(9500, 0, 0));
	}

	RedSpawner = World->SpawnActor<ASkylandersMinionSpawner>(
		ASkylandersMinionSpawner::StaticClass(), FVector(8300, 0, 0), FRotator::ZeroRotator, SP);
	if (RedSpawner)
	{
		RedSpawner->Team = ETowerTeam::Enemy;
		RedSpawner->LaneTargetPoint = FVector(-9500, 0, 0);
		for (int32 i = LanePath.Num() - 2; i >= 0; i--) RedSpawner->LaneWaypoints.Add(LanePath[i]);
		RedSpawner->LaneWaypoints.Add(FVector(-9500, 0, 0));
	}

	// Protection chains: Tower -> Phoenix -> Titan
	if (BluePhoenix) BluePhoenix->ProtectingTower = BlueTower;
	if (BlueTitan) BlueTitan->ProtectingTower = BluePhoenix;
	if (RedPhoenix) RedPhoenix->ProtectingTower = RedTower;
	if (RedTitan) RedTitan->ProtectingTower = RedPhoenix;

	// ========================================================================
	// JUNGLE CAMPS (positioned to match the grass pockets above)
	// ========================================================================
	auto SpawnCamp = [&](FVector Loc, const TCHAR* Name, EBuffType Buff, float Mult,
		float HP, float XP, int32 Coins, const TCHAR* Model = TEXT("")) -> ASkylandersBuffCamp*
	{
		FTransform T(FRotator::ZeroRotator, Loc);
		ASkylandersBuffCamp* C = World->SpawnActorDeferred<ASkylandersBuffCamp>(
			ASkylandersBuffCamp::StaticClass(), T, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (C)
		{
			C->CampName = Name;
			C->CampModel = Model; // real animated monster, set before BeginPlay
			C->BuffType = Buff;
			C->BuffDamageMultiplier = Mult;
			C->BuffDuration = 90.0f;
			if (HP > 0.0f) { C->MaxHealth = HP; C->CurrentHealth = HP; }
			if (XP > 0.0f) C->XPReward = XP;
			if (Coins > 0) C->CoinReward = Coins;
			C->FinishSpawning(T);
		}
		return C;
	};

	// Team mana buffs mirror across X=0 (both in the north jungle, one per side)
	BlueBlueBuff = SpawnCamp(FVector(-5800, 2800, 75), TEXT("Blue Buff"), EBuffType::Mana, 1.0f, 0.0f, 0.0f, 0, TEXT("Zapper_Heavy"));
	RedBlueBuff = SpawnCamp(FVector(5800, 2800, 75), TEXT("Blue Buff"), EBuffType::Mana, 1.0f, 0.0f, 0.0f, 0, TEXT("Zapper_Heavy"));
	// Neutral objectives on the center line (x=0) — equidistant / contested
	DamageCamp = SpawnCamp(FVector(0, -1600, 75), TEXT("Damage Buff"), EBuffType::Damage, 1.25f, 0.0f, 0.0f, 0, TEXT("Troll_Brute"));
	BullDemonKing = SpawnCamp(FVector(0, 3400, 75), TEXT("Rat Brute"), EBuffType::Damage, 1.50f, 2500.0f, 200.0f, 150, TEXT("Rat_Brute"));
	if (BullDemonKing) BullDemonKing->AttackDamage = 150.0f; // the big objective should hit like one
	MidCamp = SpawnCamp(FVector(0, -3400, 75), TEXT("Sky Raider"), EBuffType::None, 1.0f, 300.0f, 80.0f, 40, TEXT("CastleHeavy"));

	// Set dressing last among the static pieces: it steers clear of everything above
	SpawnDressing(WalkCircles, Corrs, PX, PY, Cell, TerrainTop);
	SpawnSky();

	// ========================================================================
	// GODS: a full 3v3 — the player + 2 AI allies (blue) vs 3 AI enemies (red).
	// Spawned deferred so Team is set before BeginPlay colors them / sets a base.
	// ========================================================================
	auto SpawnGod = [&](FVector Loc, ETowerTeam GodTeam, const FString& Name, const FString& Model,
		EGodBuildArchetype Archetype = EGodBuildArchetype::Bruiser)
	{
		ASkylandersEnemyGod* God = World->SpawnActorDeferred<ASkylandersEnemyGod>(
			ASkylandersEnemyGod::StaticClass(), FTransform(FRotator::ZeroRotator, Loc),
			nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (God)
		{
			God->Team = GodTeam;
			God->GodName = Name;
			God->GodModel = Model; // real animated model (Hex / TreeRex), team-ringed
			God->BuildArchetype = Archetype; // which item list its shopping AI walks
			God->FinishSpawning(FTransform(FRotator::ZeroRotator, Loc));
		}
	};

	// Every god starts (and so respawns and retreats, via BasePosition) inside
	// its team's 500-unit spawn circle at X = +/-11500, around the centre
	// crystal. Red mirrors blue: the player stands at (-11300, 0).
	SpawnGod(FVector(11300, 0, 100), ETowerTeam::Enemy, TEXT("Kaos"), TEXT("KaosSensei"), EGodBuildArchetype::Assassin);
	SpawnGod(FVector(11600, 300, 100), ETowerTeam::Enemy, TEXT("Cynder"), TEXT("Cynder"), EGodBuildArchetype::Tank);
	SpawnGod(FVector(11600, -300, 100), ETowerTeam::Enemy, TEXT("Chompy Mage"), TEXT("ChompyMage"), EGodBuildArchetype::Bruiser);

	// Blue team (AI allies) near the blue base (-X), fighting alongside the player.
	// The two allies come from a pool in priority order, skipping whichever god
	// the player picked so the same Skylander never shows up twice on blue.
	// Model keys match the FGodModelDef table in SkylandersEnemyGod.cpp, and the
	// pool's IDs match the character-select IDs (Trigger Happy has no AI model,
	// so picking him excludes nothing).
	struct FAllyPick
	{
		const TCHAR* ID;
		const TCHAR* DisplayName;
		EGodBuildArchetype Archetype;
	};
	static const FAllyPick AllyPool[] =
	{
		{ TEXT("Spyro"),      TEXT("Spyro"),       EGodBuildArchetype::Bruiser },
		{ TEXT("StealthElf"), TEXT("Stealth Elf"), EGodBuildArchetype::Assassin },
		{ TEXT("Hex"),        TEXT("Hex"),         EGodBuildArchetype::Assassin },
		{ TEXT("TreeRex"),    TEXT("Tree Rex"),    EGodBuildArchetype::Tank },
	};
	FName PlayerPick = NAME_None;
	if (const USkylandersGameInstance* GI = Cast<USkylandersGameInstance>(World->GetGameInstance()))
	{
		PlayerPick = GI->SelectedCharacterID;
	}
	const FVector AllySpawns[] = { FVector(-11600, 300, 100), FVector(-11600, -300, 100) };
	int32 AlliesSpawned = 0;
	for (const FAllyPick& Pick : AllyPool)
	{
		if (AlliesSpawned >= UE_ARRAY_COUNT(AllySpawns)) break;
		if (PlayerPick == FName(Pick.ID)) continue;
		SpawnGod(AllySpawns[AlliesSpawned++], ETowerTeam::Friendly, Pick.DisplayName, Pick.ID, Pick.Archetype);
	}

	// ========================================================================
	// INITIAL SPAWN: the GameMode drops the pawn at the .umap PlayerStart, which
	// is stranded mid-map (it's Static, can't be moved). Relocate the pawn into
	// the friendly fountain instead. Recall/Respawn are handled separately by
	// GetPlayerStart() now preferring the friendly spawn area.
	if (APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(World, 0))
	{
		PlayerPawn->SetActorLocation(FVector(-11300.0f, 0.0f, 200.0f));
	}

	// Telemetry: mark the start of a match
	if (USkylandersTelemetrySubsystem* Tele = USkylandersTelemetrySubsystem::Get(this))
	{
		Tele->LogMatchStart(TEXT("Joust"));
	}

	UE_LOG(LogTemp, Log, TEXT("=== Joust V2 Map Complete ==="));
}

AActor* ASkylandersMapBuilder::SpawnWall(FVector Location, FVector Scale, FRotator Rotation)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* Wall = World->SpawnActor<AActor>(AActor::StaticClass(), Location, Rotation, Params);
	if (Wall)
	{
		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(Wall);
		Wall->SetRootComponent(MeshComp);
		MeshComp->RegisterComponent();

		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube"));
		if (CubeMesh)
		{
			MeshComp->SetStaticMesh(CubeMesh);
		}

		MeshComp->SetWorldScale3D(Scale);
		MeshComp->SetCollisionProfileName(TEXT("BlockAllDynamic"));

		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
		if (BaseMat)
		{
			UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMat, Wall);
			if (DynMat)
			{
				DynMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.15f, 0.15f, 0.2f));
				MeshComp->SetMaterial(0, DynMat);
			}
		}

#if WITH_EDITOR
		Wall->SetActorLabel(TEXT("MapWall"));
#endif
	}

	return Wall;
}

AActor* ASkylandersMapBuilder::SpawnGround(FVector Location, FVector Scale, FLinearColor Color)
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* Ground = World->SpawnActor<AActor>(AActor::StaticClass(), Location, FRotator::ZeroRotator, Params);
	if (Ground)
	{
		UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(Ground);
		Ground->SetRootComponent(MeshComp);
		MeshComp->RegisterComponent();

		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube"));
		if (CubeMesh)
		{
			MeshComp->SetStaticMesh(CubeMesh);
		}

		MeshComp->SetWorldScale3D(Scale);
		MeshComp->SetCollisionProfileName(TEXT("BlockAllDynamic"));

		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
		if (BaseMat)
		{
			UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMat, Ground);
			if (DynMat)
			{
				DynMat->SetVectorParameterValue(FName("Color"), Color);
				MeshComp->SetMaterial(0, DynMat);
			}
		}

#if WITH_EDITOR
		Ground->SetActorLabel(TEXT("MapGround"));
#endif
	}

	return Ground;
}

// Shared: spawn a colored primitive actor (cube or cylinder) with a transform
static AActor* SpawnColoredPrimitive(UWorld* World, const TCHAR* MeshPath,
	const FVector& Loc, const FRotator& Rot, const FVector& Scale, const FLinearColor& Color,
	const TCHAR* Label, const TCHAR* MaterialPath)
{
	if (!World) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), Loc, Rot, Params);
	if (!A) return nullptr;

	UStaticMeshComponent* MeshComp = NewObject<UStaticMeshComponent>(A);
	A->SetRootComponent(MeshComp);
	MeshComp->RegisterComponent();
	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
	{
		MeshComp->SetStaticMesh(Mesh);
	}
	// Assigning a fresh root AFTER SpawnActor discards the spawn transform, so
	// re-apply location/rotation explicitly (otherwise every piece stacks at the
	// origin), then scale.
	A->SetActorLocationAndRotation(Loc, Rot);
	MeshComp->SetWorldScale3D(Scale);
	MeshComp->SetCollisionProfileName(TEXT("BlockAllDynamic"));

	// Use the caller's material if given (grass/rock), else the unlit flat-color
	// map material, else the engine lit material as a last resort.
	UMaterialInterface* BaseMat = MaterialPath ? LoadObject<UMaterialInterface>(nullptr, MaterialPath) : nullptr;
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/M_MapFloor.M_MapFloor"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
	if (BaseMat)
	{
		UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(BaseMat, A);
		if (DynMat)
		{
			DynMat->SetVectorParameterValue(FName("Color"), Color);
			MeshComp->SetMaterial(0, DynMat);
		}
	}

#if WITH_EDITOR
	A->SetActorLabel(Label);
#endif
	return A;
}

// Flat grass disc. z = desired TOP surface; the 20-unit-thick disc sits just below it.
AActor* ASkylandersMapBuilder::SpawnFloorDisc(FVector Center, float Radius, float Z, FLinearColor Color)
{
	// Cylinder base mesh: radius 50, height 100 -> scale XY = R/50, Z = 0.2 (20 tall)
	FVector Loc(Center.X, Center.Y, Z - 10.0f);
	FVector Scale(Radius / 50.0f, Radius / 50.0f, 0.2f);
	return SpawnColoredPrimitive(GetWorld(), TEXT("/Engine/BasicShapes/Cylinder"),
		Loc, FRotator::ZeroRotator, Scale, Color, TEXT("MapFloorDisc"));
}

// Flat grass ribbon between two points (a wide, thin rotated cube).
AActor* ASkylandersMapBuilder::SpawnFloorSeg(FVector From, FVector To, float Width, float Z, FLinearColor Color)
{
	FVector Delta = To - From; Delta.Z = 0.0f;
	float Length = Delta.Size();
	if (Length < 1.0f) return nullptr;
	FVector Mid = (From + To) * 0.5f; Mid.Z = Z - 10.0f;
	FRotator Rot = Delta.Rotation(); // yaw points along the segment (cube +X axis)
	// Cube base mesh is 100 units -> scale X = length/100, Y = width/100, Z = 0.2 (20 tall)
	FVector Scale(Length / 100.0f, Width / 100.0f, 0.2f);
	return SpawnColoredPrimitive(GetWorld(), TEXT("/Engine/BasicShapes/Cube"),
		Mid, Rot, Scale, Color, TEXT("MapFloorSeg"));
}

// Vertical wall between two points, sitting on the floor (base at Z=0).
AActor* ASkylandersMapBuilder::SpawnWallSeg(FVector From, FVector To, float Height, float Thickness, FLinearColor Color)
{
	FVector Delta = To - From; Delta.Z = 0.0f;
	float Length = Delta.Size();
	if (Length < 1.0f) return nullptr;
	FVector Mid = (From + To) * 0.5f; Mid.Z = Height * 0.5f;
	FRotator Rot = Delta.Rotation();
	FVector Scale(Length / 100.0f, Thickness / 100.0f, Height / 100.0f);
	return SpawnColoredPrimitive(GetWorld(), TEXT("/Engine/BasicShapes/Cube"),
		Mid, Rot, Scale, Color, TEXT("MapWall"));
}

// ============================================================================
// SET DRESSING: real level_505 / hub statics around the playable shape. All of
// it lives on ONE actor as one instanced component per mesh, so a couple of
// hundred props cost a handful of draw calls and actors instead of hundreds.
// Everything sits outside the walkable area, so it keeps its collision but is
// kept out of navmesh generation (the runtime navmesh rebuild cost stays put).
// ============================================================================
void ASkylandersMapBuilder::SpawnSky()
{
	UWorld* World = GetWorld();
	if (!World) return;

	struct FSkyLayer { const TCHAR* Path; float Scale; float Z; float Opacity; };
	static const FSkyLayer SkyLayers[] = {
		// The OBJ import makes one mesh per cloud ring
		{ TEXT("/Game/Environment/Sky/p15_skybox_far_0"),  2.6f, 2500.0f, 1.0f },
		{ TEXT("/Game/Environment/Sky/p15_skybox_far_1"),  2.6f, 2500.0f, 1.0f },
		{ TEXT("/Game/Environment/Sky/p15_skybox_near_0"), 1.9f, 1500.0f, 0.9f },
		{ TEXT("/Game/Environment/Sky/p15_skybox_near_1"), 1.9f, 1500.0f, 0.9f },
		{ TEXT("/Game/Environment/Sky/p15_skybox_near_2"), 1.9f, 1500.0f, 0.9f },
		{ TEXT("/Game/Environment/Sky/p15_skybox_near_3"), 1.9f, 1500.0f, 0.9f },
	};
	UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Environment/Sky/M_SkyClouds"));

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Sky = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Sky) return;
	USceneComponent* SkyRoot = NewObject<USceneComponent>(Sky, TEXT("SkyRoot"));
	Sky->SetRootComponent(SkyRoot);
	SkyRoot->RegisterComponent();
#if WITH_EDITOR
	Sky->SetActorLabel(TEXT("MapSky"));
#endif

	int32 Placed = 0;
	for (const FSkyLayer& Layer : SkyLayers)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Layer.Path);
		if (!Mesh) continue;

		// The ring is wide and flat. Whichever axis came out thin after import is
		// "up", and the cards sit mostly below the ring's centre, which gives its sign.
		const FBoxSphereBounds B = Mesh->GetBounds();
		int32 Thin = 2;
		if (B.BoxExtent.X < B.BoxExtent[Thin]) Thin = 0;
		if (B.BoxExtent.Y < B.BoxExtent[Thin]) Thin = 1;
		FVector MeshUp = FVector::ZeroVector;
		MeshUp[Thin] = B.Origin[Thin] <= 0.0f ? 1.0f : -1.0f;
		const FQuat Upright = FQuat::FindBetweenNormals(MeshUp, FVector::UpVector);

		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(Sky);
		Comp->SetupAttachment(SkyRoot);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCastShadow(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->bReceivesDecals = false;
		if (CloudMat)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(CloudMat, Sky);
			MID->SetScalarParameterValue(TEXT("Opacity"), Layer.Opacity);
			for (int32 Slot = 0; Slot < Comp->GetNumMaterials(); ++Slot) Comp->SetMaterial(Slot, MID);
		}
		Comp->RegisterComponent();
		Comp->SetWorldTransform(FTransform(Upright, FVector(0.0f, 0.0f, Layer.Z), FVector(Layer.Scale)));
		UE_LOG(LogTemp, Log, TEXT("Sky: %s extent %s origin %s up-axis %d"), Layer.Path,
			*B.BoxExtent.ToString(), *B.Origin.ToString(), Thin);
		++Placed;
	}
	UE_LOG(LogTemp, Log, TEXT("Sky: %d cloud layers placed"), Placed);
}

namespace MapDressing
{
	struct FKind
	{
		const TCHAR* Path;
		const TCHAR* Material;     // asset material, nullptr = tinted BasicShapeMaterial, OwnMaterials = keep the mesh's own

		FLinearColor Tint;
		float TargetHeight;        // before the 0.8-1.3 random scale
		float MaxRadius;           // footprint cap; a mesh fatter than this is scaled down
		float Bury;                // fraction of the height sunk below its ground
	};

	// Meshes under /Game/Environment/Dress were imported with their real textures
	// (Scripts/ImportDressing.py); overriding their slots would throw that away.
	static const TCHAR* const OwnMaterials = TEXT("(own)");

	struct FStats
	{
		int32 Count = 0;
		FVector RawExtent = FVector::ZeroVector;
		float MinH = FLT_MAX;
		float MaxH = 0.0f;
		bool bRejected = false;
	};
}

void ASkylandersMapBuilder::SpawnDressing(const TArray<FVector>& WalkCircles, const TArray<float>& Corrs,
	float PX, float PY, float Cell, float TerrainTop)
{
	using namespace MapDressing;
	UWorld* World = GetWorld();
	if (!World) return;

	static const TCHAR* TerrainMat = TEXT("/Game/Environment/M_Terrain.M_Terrain");
	static const TCHAR* GrassMat = TEXT("/Game/Environment/M_Ground.M_Ground");
	enum EKind { RockBig, RockSmall, RockGroup, Spires, Canopy, Lighthouse, Whale, CliffA, CliffB, CliffC, KindCount };
	// Cliff slots get their real paths from the probe below
	FKind Kinds[KindCount] =
	{
		{ TEXT("/Game/Environment/Dress/1505_rock02"),              OwnMaterials, FLinearColor::White, 260.0f, 260.0f, 0.15f },
		{ TEXT("/Game/Environment/Dress/l505_rock04"),              OwnMaterials, FLinearColor::White, 180.0f, 200.0f, 0.15f },
		{ TEXT("/Game/Environment/Dress/1505_rock_grp"),            OwnMaterials, FLinearColor::White, 300.0f, 380.0f, 0.15f },
		{ TEXT("/Game/Environment/Dress/L505_trees"),               OwnMaterials, FLinearColor::White, 650.0f, 300.0f, 0.03f },
		{ TEXT("/Game/Environment/Hub2016/H2016_tree_canopy_A"),    GrassMat,   FLinearColor::White, 700.0f, 450.0f, 0.03f },
		{ TEXT("/Game/Environment/Dress/L505_Lighthouse"),          OwnMaterials, FLinearColor(0.80f, 0.78f, 0.72f), 2000.0f, 1100.0f, 0.02f },
		{ TEXT("/Game/Environment/Dress/l505_whale1"),              OwnMaterials, FLinearColor(0.25f, 0.36f, 0.52f), 1500.0f, 4000.0f, 0.25f },
		{ TEXT("(no sane alpine mesh)"), TerrainMat, FLinearColor::White, 1900.0f, 1500.0f, 0.05f },
		{ TEXT("(no sane alpine mesh)"), TerrainMat, FLinearColor::White, 1900.0f, 1500.0f, 0.05f },
		{ TEXT("(no sane alpine mesh)"), TerrainMat, FLinearColor::White, 1900.0f, 1500.0f, 0.05f },
	};

	// Cliff chunks: most ripped alpine parts have broken bounds (a stray vertex
	// billions of units out) or are flat decal planes, and which ones survive
	// only shows at runtime. Probe the candidates in order and keep the first
	// three that are sane and upright enough to read as a cliff.
	TArray<FString> CliffPaths;
	{
		TArray<FString> Candidates = {
			TEXT("/Game/Environment/Dress/L505_alpine_Part02"),
			TEXT("/Game/Environment/Dress/L505_alpine_Part13"),
			TEXT("/Game/Environment/L505Fixed/L505_alpine_Part02"),
			TEXT("/Game/Environment/L505Fixed/L505_alpine_Part07"),
			TEXT("/Game/Environment/L505Fixed/L505_alpine_Part13") };
		for (int32 i = 1; i <= 13; i++)
		{
			Candidates.Add(FString::Printf(TEXT("/Game/Environment/Level505/L505_alpine_Part%02d"), i));
		}
		static const int32 SubCounts[] = { 3, 0, 2, 6, 4, 4, 2, 2, 5, 5 }; // _Mesh_N pieces of Part01..Part10
		for (int32 i = 0; i < UE_ARRAY_COUNT(SubCounts); i++)
		{
			for (int32 m = 0; m < SubCounts[i]; m++)
			{
				Candidates.Add(FString::Printf(TEXT("/Game/Environment/Level505/L505_alpine_Part%02d_Mesh_%d"), i + 1, m));
			}
		}
		for (int32 m = 0; m < 3; m++)
		{
			Candidates.Add(FString::Printf(TEXT("/Game/Environment/Level505/L505_Rock_Island_Mesh_%d"), m));
		}
		for (const FString& Path : Candidates)
		{
			if (CliffPaths.Num() >= 3) break;
			UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *Path);
			if (!M) continue;
			const FVector Ext = M->GetBounds().BoxExtent;
			const bool bSane = Ext.GetMax() < 20000.0f && Ext.Z >= 250.0f && Ext.Z >= 0.25f * FMath::Max(Ext.X, Ext.Y);
			UE_LOG(LogTemp, Log, TEXT("Dressing: cliff probe %s extent %s -> %s"), *Path, *Ext.ToString(),
				bSane ? TEXT("use") : TEXT("skip"));
			if (bSane) CliffPaths.Add(Path);
		}
		for (int32 i = 0; i < CliffPaths.Num(); i++)
		{
			Kinds[CliffA + i].Path = *CliffPaths[i];
		}
	}

	// Signed distance to the walkable shape (negative = inside it)
	auto Clearance = [&](const FVector2D& P) -> float
	{
		float Best = FLT_MAX;
		for (const FVector& C : WalkCircles)
		{
			Best = FMath::Min(Best, FVector2D::Distance(P, FVector2D(C.X, C.Y)) - C.Z);
		}
		for (int32 i = 0; i + 4 < Corrs.Num(); i += 5)
		{
			Best = FMath::Min(Best, DistPointToSeg2D(P, FVector2D(Corrs[i], Corrs[i + 1]),
				FVector2D(Corrs[i + 2], Corrs[i + 3])) - Corrs[i + 4]);
		}
		return Best;
	};

	// Floor height under a point: the raised out-of-bounds block top, or the
	// ground plane where the terrain grid left the cell walkable / never reached.
	auto GroundZ = [&](const FVector2D& P) -> float
	{
		const int32 IX = FMath::RoundToInt((P.X + PX) / Cell);
		const int32 IY = FMath::RoundToInt((P.Y + PY) / Cell);
		const FVector2D CellCenter(-PX + IX * Cell, -PY + IY * Cell);
		if (IX < 0 || IY < 0 || CellCenter.X > PX + 1.0f || CellCenter.Y > PY + 1.0f) return 0.0f;
		return Clearance(CellCenter) < 0.0f ? 0.0f : TerrainTop;
	};

	// Nothing within 900 of a structure, camp, spawn area or minion spawner
	TArray<FVector2D> Avoid;
	for (AActor* A : TArray<AActor*>{ BlueTower, BluePhoenix, BlueTitan, BlueSpawner, BlueSpawnArea,
		RedTower, RedPhoenix, RedTitan, RedSpawner, RedSpawnArea,
		BullDemonKing, DamageCamp, MidCamp, BlueBlueBuff, RedBlueBuff })
	{
		if (A) Avoid.Add(FVector2D(A->GetActorLocation()));
	}
	auto NearAvoid = [&](const FVector2D& P) -> bool
	{
		for (const FVector2D& A : Avoid)
		{
			if (FVector2D::DistSquared(P, A) < 900.0f * 900.0f) return true;
		}
		return false;
	};

	// One actor, one instanced component per mesh (created on first use)
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Dressing = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Dressing) return;
	USceneComponent* DressRoot = NewObject<USceneComponent>(Dressing, TEXT("DressingRoot"));
	Dressing->SetRootComponent(DressRoot);
	DressRoot->RegisterComponent();
#if WITH_EDITOR
	Dressing->SetActorLabel(TEXT("MapDressing"));
#endif

	UStaticMesh* Meshes[KindCount] = {};
	UInstancedStaticMeshComponent* ISMs[KindCount] = {};
	FStats Stats[KindCount];
	for (int32 k = 0; k < KindCount; k++)
	{
		// Unfilled cliff slots carry a "(...)" placeholder, not an asset path
		UStaticMesh* M = Kinds[k].Path[0] == TEXT('/') ? LoadObject<UStaticMesh>(nullptr, Kinds[k].Path) : nullptr;
		if (!M) { Stats[k].bRejected = true; continue; }
		// Plenty of ripped statics carry degenerate or astronomical bounds; a
		// bad one would either vanish or swallow the map, so skip it outright.
		const FVector Ext = M->GetBounds().BoxExtent;
		Stats[k].RawExtent = Ext;
		// Flat (decal planes) counts as broken too: scaled to a height it becomes a sheet.
		if (Ext.Z < 1.0f || Ext.GetMax() > 50000.0f || Ext.Z < 0.05f * FMath::Max(Ext.X, Ext.Y))
		{
			Stats[k].bRejected = true;
			UE_LOG(LogTemp, Log, TEXT("Dressing: rejected %s (bounds extent %s)"), Kinds[k].Path, *Ext.ToString());
			continue;
		}
		UE_LOG(LogTemp, Verbose, TEXT("Dressing: %s bounds origin %s extent %s"), Kinds[k].Path,
			*M->GetBounds().Origin.ToString(), *Ext.ToString());
		Meshes[k] = M;
	}

	auto GetISM = [&](int32 k) -> UInstancedStaticMeshComponent*
	{
		if (ISMs[k]) return ISMs[k];
		UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(Dressing,
			*FString::Printf(TEXT("Dress_%s"), *FPaths::GetBaseFilename(Kinds[k].Path)));
		ISM->SetStaticMesh(Meshes[k]);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		ISM->SetupAttachment(DressRoot);
		ISM->RegisterComponent();
		const bool bOwnMaterials = Kinds[k].Material == OwnMaterials
			|| FCString::Strstr(Kinds[k].Path, TEXT("/Environment/Dress/")) != nullptr;
		if (bOwnMaterials)
		{
			ISMs[k] = ISM;
			return ISM;
		}
		UMaterialInterface* Mat = Kinds[k].Material ? LoadObject<UMaterialInterface>(nullptr, Kinds[k].Material) : nullptr;
		if (!Mat)
		{
			if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial")))
			{
				UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Base, Dressing);
				MID->SetVectorParameterValue(FName("Color"), Kinds[k].Tint);
				Mat = MID;
			}
		}
		// The ripped meshes carry no material references; fill every slot.
		for (int32 m = 0; m < FMath::Max(1, ISM->GetNumMaterials()); m++)
		{
			if (Mat) ISM->SetMaterial(m, Mat);
		}
		ISMs[k] = ISM;
		return ISM;
	};

	struct FPlaced { FVector2D P; float R; };
	TArray<FPlaced> Placed;

	// Scale for a desired height, capped by footprint radius
	auto ScaleFor = [&](int32 k, float Height) -> float
	{
		const FVector Ext = Meshes[k]->GetBounds().BoxExtent;
		float S = Height / (2.0f * Ext.Z);
		const float R = FMath::Max(Ext.X, Ext.Y) * S;
		if (R > Kinds[k].MaxRadius) S *= Kinds[k].MaxRadius / R;
		return S;
	};

	// Every sample of the rotated footprint must stay MinClear outside the
	// walkable shape -- a radial check would reject long meshes for nothing.
	auto FootprintClear = [&](int32 k, const FVector2D& P, float Yaw, float S, float MinClear) -> bool
	{
		const FBoxSphereBounds B = Meshes[k]->GetBounds();
		const FVector2D Half(B.BoxExtent.X * S, B.BoxExtent.Y * S);
		const float C = FMath::Cos(FMath::DegreesToRadians(Yaw)), Sn = FMath::Sin(FMath::DegreesToRadians(Yaw));
		for (int32 ix = -2; ix <= 2; ix++)
		{
			for (int32 iy = -2; iy <= 2; iy++)
			{
				const FVector2D L(Half.X * ix * 0.5f, Half.Y * iy * 0.5f);
				const FVector2D W(P.X + L.X * C - L.Y * Sn, P.Y + L.X * Sn + L.Y * C);
				if (Clearance(W) < MinClear) return false;
			}
		}
		return true;
	};

	auto AddInstance = [&](int32 k, const FVector2D& P, float Yaw, float S, float BaseZ) -> bool
	{
		UInstancedStaticMeshComponent* ISM = GetISM(k);
		if (!ISM) return false;
		const FBoxSphereBounds B = Meshes[k]->GetBounds();
		const float H = B.BoxExtent.Z * 2.0f * S;
		// Center the bounds (not the pivot) on P, and its bottom on BaseZ
		const FRotator Rot(0.0f, Yaw, 0.0f);
		const FVector Off = Rot.RotateVector(FVector(B.Origin.X * S, B.Origin.Y * S, 0.0f));
		const FVector Loc(P.X - Off.X, P.Y - Off.Y, BaseZ - (B.Origin.Z - B.BoxExtent.Z) * S - Kinds[k].Bury * H);
		ISM->AddInstance(FTransform(Rot, Loc, FVector(S)), /*bWorldSpace*/ true);
		Placed.Add({ P, static_cast<float>(FMath::Max(B.BoxExtent.X, B.BoxExtent.Y)) * S });
		FStats& St = Stats[k];
		St.Count++;
		St.MinH = FMath::Min(St.MinH, H);
		St.MaxH = FMath::Max(St.MaxH, H);
		SKY_COUNT("dressing_placed");
		return true;
	};

	FRandomStream Rng(505);

	// ---------- rim props: rocks and trees outside every edge ----------
	auto TryRimProp = [&](const FVector2D& Edge, const FVector2D& Normal)
	{
		// Roll everything up front so the stream stays in step whether or not
		// this spot is used (keeps the layout stable when one spot is rejected).
		const float Roll = Rng.FRand();
		const float Margin = Rng.FRandRange(150.0f, 250.0f);
		const float Yaw = Rng.FRandRange(0.0f, 360.0f);
		const float ScaleMul = Rng.FRandRange(0.8f, 1.3f);
		const float Pick = Rng.FRand();

		int32 k;
		if (Roll < 0.55f) k = Pick < 0.4f ? RockBig : (Pick < 0.75f ? RockSmall : RockGroup);
		else k = Pick < 0.5f ? Spires : Canopy;
		if (!Meshes[k]) return;

		const float S = ScaleFor(k, Kinds[k].TargetHeight * ScaleMul);
		const FVector Ext = Meshes[k]->GetBounds().BoxExtent;
		const float R = FMath::Max(Ext.X, Ext.Y) * S;
		const FVector2D P = Edge + Normal * (Margin + R);

		if (FMath::Abs(P.X) > 13300.0f || FMath::Abs(P.Y) > 5150.0f) return;  // off the ground plane
		if (NearAvoid(P)) return;
		if (!FootprintClear(k, P, Yaw, S, 120.0f)) return;
		for (const FPlaced& O : Placed)
		{
			if (FVector2D::Distance(O.P, P) < FMath::Max(350.0f, (O.R + R) * 0.8f)) return;
		}
		AddInstance(k, P, Yaw, S, GroundZ(P));
	};

	// Both sides of every corridor
	for (int32 i = 0; i + 4 < Corrs.Num(); i += 5)
	{
		const FVector2D A(Corrs[i], Corrs[i + 1]), B(Corrs[i + 2], Corrs[i + 3]);
		const float HW = Corrs[i + 4];
		const float Len = FVector2D::Distance(A, B);
		if (Len < 1.0f) continue;
		const FVector2D Dir = (B - A) / Len;
		const FVector2D N(-Dir.Y, Dir.X);
		for (float T = Rng.FRandRange(150.0f, 450.0f); T < Len; T += Rng.FRandRange(600.0f, 900.0f))
		{
			const FVector2D Mid = A + Dir * T;
			TryRimProp(Mid + N * HW, N);
			TryRimProp(Mid - N * HW, -N);
		}
	}

	// Around every walkable circle's rim
	for (const FVector& C : WalkCircles)
	{
		const FVector2D Ctr(C.X, C.Y);
		const float Start = Rng.FRandRange(0.0f, 2.0f * PI);
		for (float Arc = 0.0f; Arc < 2.0f * PI * C.Z; Arc += Rng.FRandRange(600.0f, 900.0f))
		{
			const float Ang = Start + Arc / C.Z;
			const FVector2D N(FMath::Cos(Ang), FMath::Sin(Ang));
			TryRimProp(Ctr + N * C.Z, N);
		}
	}

	// ---------- landmarks ----------
	// Place k near Start, pushing along Push until its footprint clears the
	// walkable shape (and the structures) by MinClear.
	auto PlaceLandmark = [&](int32 k, FVector2D Start, const FVector2D& Push, float Yaw, float Height,
		float MinClear, float BaseZOverride, bool bUseGround) -> bool
	{
		if (!Meshes[k]) return false;
		const float S = ScaleFor(k, Height);
		for (int32 Step = 0; Step < 16; Step++)
		{
			const FVector2D P = Start + Push * (250.0f * Step);
			if (NearAvoid(P) || !FootprintClear(k, P, Yaw, S, MinClear)) continue;
			return AddInstance(k, P, Yaw, S, bUseGround ? GroundZ(P) : BaseZOverride);
		}
		UE_LOG(LogTemp, Log, TEXT("Dressing: no clear spot for %s near %s"), Kinds[k].Path, *Start.ToString());
		return false;
	};

	// Long axis of a mesh along world X (yaw 0) or Y (yaw 90)
	auto AlongX = [&](int32 k) -> float
	{
		if (!Meshes[k]) return 0.0f;
		const FVector Ext = Meshes[k]->GetBounds().BoxExtent;
		return Ext.X >= Ext.Y ? 0.0f : 90.0f;
	};

	// A lighthouse behind each base, out past the chamber toward the map's ends
	PlaceLandmark(Lighthouse, FVector2D(-12500.0f, 2600.0f), FVector2D(-0.6f, 0.8f), 0.0f, 2000.0f, 200.0f, 0.0f, true);
	PlaceLandmark(Lighthouse, FVector2D(12500.0f, 2600.0f), FVector2D(0.6f, 0.8f), 180.0f, 2000.0f, 200.0f, 0.0f, true);

	// The whale surfaces beyond the north edge, behind the Golden Queen pit,
	// lying along the map edge; partly sunk so it reads as breaching.
	PlaceLandmark(Whale, FVector2D(0.0f, 5400.0f), FVector2D(0.0f, 1.0f), AlongX(Whale), 1500.0f, 250.0f, -150.0f, false);

	// Cliff chunks framing the outer border (the out-of-bounds edge of the
	// terrain grid), cycling the three alpine pieces. They rise from the floor
	// plane through the raised terrain blocks.
	{
		const float BX = PX + 300.0f, BY = PY + 350.0f;
		const FVector2D Corners[] = { FVector2D(-BX, -BY), FVector2D(BX, -BY), FVector2D(BX, BY), FVector2D(-BX, BY) };
		TArray<int32> CliffKinds;
		for (int32 k = CliffA; k <= CliffC; k++)
		{
			if (Meshes[k]) CliffKinds.Add(k);
		}
		int32 Which = 0;
		for (int32 Side = 0; Side < 4; Side++)
		{
			const FVector2D A = Corners[Side], B = Corners[(Side + 1) % 4];
			const float Len = FVector2D::Distance(A, B);
			const FVector2D Dir = (B - A) / Len;
			const FVector2D Out(Dir.Y, -Dir.X); // corners run counter-clockwise
			for (float T = Rng.FRandRange(0.0f, 600.0f); T < Len && CliffKinds.Num() > 0; T += Rng.FRandRange(1500.0f, 2100.0f))
			{
				const float Yaw = Rng.FRandRange(0.0f, 360.0f);
				const float H = Rng.FRandRange(1500.0f, 2300.0f);
				const int32 k = CliffKinds[Which++ % CliffKinds.Num()];
				PlaceLandmark(k, A + Dir * T, Out, Yaw, H, 150.0f, 0.0f, false);
			}
		}
	}

	// ---------- summary for review ----------
	int32 Total = 0;
	for (int32 k = 0; k < KindCount; k++)
	{
		const FStats& St = Stats[k];
		Total += St.Count;
		if (St.bRejected)
		{
			UE_LOG(LogTemp, Log, TEXT("Dressing: %-48s REJECTED/missing (raw extent %s)"), Kinds[k].Path, *St.RawExtent.ToString());
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Dressing: %-48s placed=%3d raw extent=%s height used=%.0f..%.0f"),
				Kinds[k].Path, St.Count, *St.RawExtent.ToString(), St.Count ? St.MinH : 0.0f, St.MaxH);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("Dressing: %d statics placed on 1 actor"), Total);
}
