// Skylanders Conquest - Lane Minion

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "SkylandersTower.h"
#include "SkylandersCombatAnims.h"
#include "SkylandersMinion.generated.h"

class UWidgetComponent;
class UProgressBar;
class UTextBlock;
class ASkylandersTitan;

UENUM(BlueprintType)
enum class EMinionType : uint8
{
	Melee,
	Ranged
};

UCLASS()
class SKYLANDERS_CONQUEST_API ASkylandersMinion : public ACharacter
{
	GENERATED_BODY()

public:
	ASkylandersMinion();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	virtual void Tick(float DeltaTime) override;

	// ========== COMPONENTS ==========

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	UStaticMeshComponent* BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "UI")
	UWidgetComponent* HealthBarComp;

	// ========== STATS ==========

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float MaxHealth;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CurrentHealth;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AttackDamage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AttackRange;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AggroRange;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float MoveSpeed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AttackCooldown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float XPReward;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	int32 CoinReward;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
	ETowerTeam Team;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Config")
	EMinionType MinionType;

	// Where this minion is heading (enemy base direction)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	FVector LaneTargetPoint;

	// Ordered lane path toward the enemy base (last point = the base). When set,
	// the minion follows these bends instead of walking straight at the target,
	// so it stays on a curved lane. Empty = legacy straight-line behaviour.
	UPROPERTY()
	TArray<FVector> LaneWaypoints;

	int32 CurrentWaypointIndex;

	// The point to march toward right now (advances through LaneWaypoints as the
	// minion reaches each one; falls back to LaneTargetPoint if no waypoints).
	FVector GetLaneGoal();

	bool bDead;

	// Attack / hit / death clips for the real model
	UPROPERTY(Transient)
	FSkylandersCombatAnims CombatAnims;
	float AttackTimer;

	UPROPERTY()
	AActor* CurrentTarget;

	// Forced aggro target (e.g. a hero attacked this minion)
	UPROPERTY()
	AActor* ForcedAggroTarget;
	float ForcedAggroTimer; // How long forced aggro lasts

	// Who landed the most recent hit, so Die() can pay the actual killer instead
	// of always paying the player.
	UPROPERTY()
	AActor* LastDamageCauser;

	// Stuck detection for obstacle avoidance
	FVector LastPosition;
	float StuckTimer;
	float StuckCheckInterval;
	bool bAvoidingObstacle;
	float AvoidanceDirection; // +1 or -1 (go left or right around obstacle)
	float AvoidanceTimer;

	// ========== FUNCTIONS ==========

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void TakeDamage_Custom(float DamageAmount, AActor* DamageCauser);

	void Die();
	void UpdateAI(float DeltaTime);
	void FindTarget();

	// True if Actor is a living hero fighting for the other side. Heroes are the
	// player (who fights for ETowerTeam::Friendly) and the AI gods, which carry
	// their own Team. Used for both target selection and aggro pulls.
	bool IsOpposingHero(AActor* Actor) const;

	void AttackTarget();
	void FaceTarget(AActor* Target);
	void UpdateHealthBar();

	// Health bar cache
	bool bHealthBarInitialized;
	UProgressBar* CachedHealthBar;
	UTextBlock* CachedNameText;
	UTextBlock* CachedHealthText;
};
