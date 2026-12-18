// Skylanders Conquest - Combat animation set for AI units
//
// AI gods, lane minions and jungle camps all run USkylandersSimpleAnimInstance
// with just an idle and a run loop. This bundles the four extra clips each one
// needs (attack, ability, hit react, death) plus the play rules, so the three
// classes share one table and one implementation. Clips are imported by
// Scripts/ImportCombatAnims.py; a missing clip is simply skipped.

#pragma once

#include "CoreMinimal.h"
#include "SkylandersCombatAnims.generated.h"

class UAnimSequenceBase;
class USkeletalMeshComponent;

USTRUCT()
struct FSkylandersCombatAnims
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Attack = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Ability = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Hit = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequenceBase> Death = nullptr;

	/** Attack and flinch take the whole body instead of layering over the run. */
	bool bFullBodyAttack = false;

	/** Idle / run loop for a model: the Skylander rips call them drive_idle and drive_run, the game's enemies idle and run. */
	static UAnimSequenceBase* LoadLocomotion(const FString& Folder, bool bRun);

	/** Loads the clips for a /Game/Characters/<Folder> model. Unknown folders load nothing. */
	void Load(const FString& Folder);

	/** Basic attack: upper body only, so the unit can keep walking under it. */
	void PlayAttack(USkeletalMeshComponent* Mesh, float PlayRate = 1.0f) const;

	/** Ability cast: full body. */
	void PlayAbility(USkeletalMeshComponent* Mesh, float PlayRate = 1.0f) const;

	/** Flinch: upper body, at most once every HitInterval seconds. */
	void PlayHit(USkeletalMeshComponent* Mesh, float WorldTime);

	/**
	 * Death: full body, holding the last frame. Returns how long the caller
	 * should keep the body visible before hiding/destroying it (0 = no clip).
	 */
	float PlayDeath(USkeletalMeshComponent* Mesh) const;

	/** Back to locomotion (call on respawn, the death pose is held until then). */
	void Reset(USkeletalMeshComponent* Mesh);

private:
	float LastHitTime = -100.0f;
	static constexpr float HitInterval = 0.7f;
	static constexpr float MaxDeathLinger = 1.4f;
};
