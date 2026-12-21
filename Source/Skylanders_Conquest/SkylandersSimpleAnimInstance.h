// Skylanders Conquest - Code-driven AnimInstance (no AnimBP graph needed)
//
// Characters whose animation Blueprints haven't been authored yet (Hex, Tree Rex)
// use this instance: it samples an idle and a run sequence directly, blends them
// by movement speed, and supports a full-body override slot for attacks/abilities/
// death. Assign IdleAnim/RunAnim in the character constructor; play one-shots via
// PlayFullBodyAnim (ASkylandersCharacter::PlayAnimOnSlot routes here automatically).
//
// A second, UPPER-BODY override layer (PlayUpperBodyAnim) plays a one-shot on the
// spine and everything below it only, so basic attacks and hit reacts don't freeze
// the legs while the character keeps running. Layer order: locomotion, then the
// upper-body one-shot, then the full-body override on top.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "SkylandersSimpleAnimInstance.generated.h"

class UAnimSequenceBase;
class USkeletalMesh;
struct FReferenceSkeleton;

USTRUCT()
struct FSkylandersSimpleAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FSkylandersSimpleAnimProxy() {}
	FSkylandersSimpleAnimProxy(UAnimInstance* InInstance) : FAnimInstanceProxy(InInstance) {}

	virtual bool Evaluate(FPoseContext& Output) override;
	virtual void UpdateAnimationNode(const FAnimationUpdateContext& InContext) override;

	// Copied from the game thread each frame (PreUpdate)
	UAnimSequenceBase* IdleSequence = nullptr;
	UAnimSequenceBase* RunSequence = nullptr;
	UAnimSequenceBase* OverrideSequence = nullptr;
	float LocomotionAlpha = 0.0f;   // 0 = idle, 1 = run
	float OverrideWeight = 0.0f;    // 0 = locomotion only, 1 = override only
	float OverrideTime = 0.0f;      // Playback position of the override
	float OverridePlayRate = 1.0f;
	float RunPlayRate = 1.0f;       // Run loop rate, follows movement speed

	// Upper-body layer (copied from the game thread each frame)
	UAnimSequenceBase* UpperSequence = nullptr;
	float UpperWeight = 0.0f;       // 0 = locomotion only, 1 = upper clip on masked bones
	float UpperTime = 0.0f;         // Playback position of the upper-body clip
	// Bones the mask grows from (themselves + all descendants). Resolved on the
	// game thread; only re-copied when it changes (bUpperMaskDirty is set then).
	TArray<FName> UpperRootBones;
	bool bUpperMaskDirty = true;

	// Upper-body mask, built on the worker thread for the current required-bones
	// set (rebuilt when the bone container's serial number changes, e.g. LOD)
	TArray<float> UpperMask;            // Per compact-pose bone: 1 = upper body, 0 = not
	TArray<int32> UpperMaskRootIndices; // Compact indices of the bones the mask starts at
	uint16 UpperMaskSerial = 0;
	bool bUpperMaskHasBones = false;

	void RebuildUpperMaskIfNeeded(const FBoneContainer& RequiredBones);

	// Advanced on the worker thread
	float IdleTime = 0.0f;
	float RunTime = 0.0f;

	// Per-sequence first-frame translations of the root AND pelvis bones, used
	// to pin away baked root motion (these rips bake travel into either bone)
	struct FFirstFramePin
	{
		FVector Root = FVector::ZeroVector;
		FVector Pelvis = FVector::ZeroVector;
		bool bHasPelvis = false;
	};
	TMap<const UAnimSequenceBase*, FFirstFramePin> RootFirstFrameCache;
};

UCLASS()
class SKYLANDERS_CONQUEST_API USkylandersSimpleAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// Locomotion loops (set in the character constructor or Blueprint)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* IdleAnim = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* RunAnim = nullptr;

	// Speed (uu/s) at which the run animation is fully blended in
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	float RunAtSpeed = 300.0f;

	// Ground speed (uu/s) the run clip looks right at when played at 1.0x. The run
	// loop's play rate follows actual speed / this, so slows and speed buffs change
	// the stride instead of sliding the feet. Tune per character by eye.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	float RunAnimSpeed = 385.0f;

	// Plays a one-shot sequence over the whole body (attacks, abilities, death).
	// bHoldLastFrame keeps the final pose instead of returning to locomotion (death).
	UFUNCTION(BlueprintCallable, Category = "Animation")
	void PlayFullBodyAnim(UAnimSequenceBase* Anim, float PlayRate = 1.0f, bool bHoldLastFrame = false);

	UFUNCTION(BlueprintCallable, Category = "Animation")
	void StopFullBodyAnim();

	// Is a one-shot override still running? This is the code-driven equivalent of
	// UAnimInstance::Montage_IsPlaying — callers chaining anims (start -> loop)
	// need it, since this instance never creates montages.
	UFUNCTION(BlueprintPure, Category = "Animation")
	bool IsFullBodyAnimPlaying() const { return ActiveOverride != nullptr; }

	// Bone the upper-body layer starts at (it and all its descendants take the
	// upper-body clip; everything else keeps idle/run). NAME_None = auto-detect
	// from the skeleton's bone names (spine / chest / torso / rib, see .cpp).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	FName UpperBodyRootBone = NAME_None;

	// Plays a one-shot on the upper body only, blended over idle/run so the legs
	// keep moving (basic attacks, hit reacts). Independent of the full-body
	// override, which draws on top while it is active. Falls back to
	// PlayFullBodyAnim when the skeleton has no usable upper-body bone.
	UFUNCTION(BlueprintCallable, Category = "Animation")
	void PlayUpperBodyAnim(UAnimSequenceBase* Anim, float PlayRate = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Animation")
	void StopUpperBodyAnim();

	UFUNCTION(BlueprintPure, Category = "Animation")
	bool IsUpperBodyAnimPlaying() const { return ActiveUpper != nullptr; }

	// The upper-body one-shot currently playing (nullptr if none)
	UFUNCTION(BlueprintPure, Category = "Animation")
	UAnimSequenceBase* GetUpperBodyAnim() const { return ActiveUpper; }

	// Picks the bones the upper-body mask grows from for a skeleton. Usually one
	// bone (the spine); skeletons with no torso bone return several (clavicles,
	// neck...). Empty = nothing usable, callers fall back to full body.
	static void FindUpperBodyRootBones(const FReferenceSkeleton& RefSkeleton, FName ExplicitBone, TArray<FName>& OutBones);

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// Active override state (game thread)
	UPROPERTY(Transient)
	UAnimSequenceBase* ActiveOverride = nullptr;
	float OverrideElapsed = 0.0f;
	float ActivePlayRate = 1.0f;
	bool bHoldOverrideLastFrame = false;
	float OverrideBlendWeight = 0.0f;

	// Active upper-body one-shot (game thread)
	UPROPERTY(Transient)
	UAnimSequenceBase* ActiveUpper = nullptr;
	// Clip the layer is still showing; outlives ActiveUpper while blending out
	UPROPERTY(Transient)
	UAnimSequenceBase* UpperPoseSource = nullptr;
	float UpperElapsed = 0.0f;
	float UpperPlayRate = 1.0f;
	float UpperBlendWeight = 0.0f;

	// Upper-body root bones resolved for the current mesh (re-resolved when the
	// mesh or UpperBodyRootBone changes)
	void ResolveUpperBodyRoots();
	TArray<FName> ResolvedUpperRoots;
	TWeakObjectPtr<USkeletalMesh> UpperRootsResolvedForMesh;
	FName UpperRootsResolvedForBone = NAME_None;
	bool bUpperRootsResolved = false;

	friend struct FSkylandersSimpleAnimProxy;
};
