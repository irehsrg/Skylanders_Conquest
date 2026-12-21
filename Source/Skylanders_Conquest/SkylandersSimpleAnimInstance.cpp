// Skylanders Conquest - Code-driven AnimInstance Implementation

#include "SkylandersSimpleAnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "ReferenceSkeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"

// ========== Game thread ==========

FAnimInstanceProxy* USkylandersSimpleAnimInstance::CreateAnimInstanceProxy()
{
	return new FSkylandersSimpleAnimProxy(this);
}

void USkylandersSimpleAnimInstance::PlayFullBodyAnim(UAnimSequenceBase* Anim, float PlayRate, bool bHoldLastFrame)
{
	if (!Anim) return;
	ActiveOverride = Anim;
	OverrideElapsed = 0.0f;
	ActivePlayRate = FMath::Max(PlayRate, 0.01f);
	bHoldOverrideLastFrame = bHoldLastFrame;
}

void USkylandersSimpleAnimInstance::StopFullBodyAnim()
{
	ActiveOverride = nullptr;
	bHoldOverrideLastFrame = false;
}

// ---------- Upper-body layer ----------

// Blend in/out time of the override layers, in seconds (matches the 10/s
// FInterpConstantTo rate used for both)
static const float GOverrideBlendTime = 0.1f;

static bool BoneNameContains(const FReferenceSkeleton& RefSkeleton, int32 BoneIndex, const TCHAR* Pattern)
{
	return RefSkeleton.GetBoneName(BoneIndex).ToString().Contains(Pattern, ESearchCase::IgnoreCase);
}

// Lowest-index (closest to the root) bone whose name contains Pattern
static int32 FindFirstBoneContaining(const FReferenceSkeleton& RefSkeleton, const TCHAR* Pattern)
{
	const int32 NumBones = RefSkeleton.GetNum();
	for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
	{
		if (BoneNameContains(RefSkeleton, BoneIndex, Pattern))
		{
			return BoneIndex;
		}
	}
	return INDEX_NONE;
}

static bool IsBoneDescendantOf(const FReferenceSkeleton& RefSkeleton, int32 BoneIndex, int32 AncestorIndex)
{
	for (int32 Parent = RefSkeleton.GetParentIndex(BoneIndex); Parent != INDEX_NONE; Parent = RefSkeleton.GetParentIndex(Parent))
	{
		if (Parent == AncestorIndex)
		{
			return true;
		}
	}
	return false;
}

// Bone naming in the rips is not uniform (checked against the real skeletons):
//   Bone-Spine / Bone-Spine1 / Bone_Spine1  Hex, Tree Rex, Stealth Elf, Spyro, Cynder,
//                                           CrockWarrior, Scorpion, Shaman
//   Bone_chest                              Kaos, Chompy Mage, Bad Juju
//   Bone_rib                                Grave Clobberer
//   no torso bone at all                    Golden Queen (Bone_breathe carries the head,
//                                           the clavicles hang straight off the root)
// So: spine, then chest, then torso, then rib; failing all of those, grow the mask
// from every arm/neck/head chain instead of from one bone.
void USkylandersSimpleAnimInstance::FindUpperBodyRootBones(const FReferenceSkeleton& RefSkeleton, FName ExplicitBone, TArray<FName>& OutBones)
{
	OutBones.Reset();
	const int32 NumBones = RefSkeleton.GetNum();
	if (NumBones <= 0)
	{
		return;
	}

	// Explicit choice wins when the skeleton really has that bone
	if (!ExplicitBone.IsNone() && RefSkeleton.FindBoneIndex(ExplicitBone) != INDEX_NONE)
	{
		OutBones.Add(ExplicitBone);
		return;
	}

	int32 TorsoIndex = FindFirstBoneContaining(RefSkeleton, TEXT("spine"));
	if (TorsoIndex != INDEX_NONE)
	{
		// Quadrupeds (Spyro, Cynder): the spine and the pelvis are SIBLINGS under
		// the root and the spine carries the front legs. Masking from the spine
		// would freeze the front legs mid-gallop, so start at the neck instead
		// (head-only attack/flinch, all four legs keep running). On the bipeds
		// the pelvis is either absent or the spine's parent, so this never fires.
		const int32 SpineParent = RefSkeleton.GetParentIndex(TorsoIndex);
		bool bPelvisIsSibling = false;
		int32 NeckIndex = INDEX_NONE;
		for (int32 BoneIndex = 0; BoneIndex < NumBones; ++BoneIndex)
		{
			if (BoneIndex == TorsoIndex)
			{
				continue;
			}
			if (!bPelvisIsSibling && RefSkeleton.GetParentIndex(BoneIndex) == SpineParent
				&& BoneNameContains(RefSkeleton, BoneIndex, TEXT("pelvis")))
			{
				bPelvisIsSibling = true;
			}
			if (NeckIndex == INDEX_NONE && BoneNameContains(RefSkeleton, BoneIndex, TEXT("neck"))
				&& IsBoneDescendantOf(RefSkeleton, BoneIndex, TorsoIndex))
			{
				NeckIndex = BoneIndex;
			}
		}
		if (bPelvisIsSibling && NeckIndex != INDEX_NONE)
		{
			TorsoIndex = NeckIndex;
		}
	}
	if (TorsoIndex == INDEX_NONE) TorsoIndex = FindFirstBoneContaining(RefSkeleton, TEXT("chest"));
	if (TorsoIndex == INDEX_NONE) TorsoIndex = FindFirstBoneContaining(RefSkeleton, TEXT("torso"));
	if (TorsoIndex == INDEX_NONE) TorsoIndex = FindFirstBoneContaining(RefSkeleton, TEXT("rib"));

	// The skeleton root itself would make the layer a full-body override that
	// skips root pinning — treat that as "nothing usable"
	if (TorsoIndex > 0)
	{
		OutBones.Add(RefSkeleton.GetBoneName(TorsoIndex));
		return;
	}

	// No torso bone: take the top of every arm / neck / head chain
	static const TCHAR* const ChainPatterns[] = {
		TEXT("clavicle"), TEXT("shoulder"), TEXT("arm"), TEXT("neck"), TEXT("head"), TEXT("breathe"), TEXT("jaw")
	};
	TArray<bool> bCovered;
	bCovered.Init(false, NumBones);
	for (int32 BoneIndex = 1; BoneIndex < NumBones; ++BoneIndex)
	{
		const int32 Parent = RefSkeleton.GetParentIndex(BoneIndex);
		if (Parent != INDEX_NONE && bCovered[Parent])
		{
			bCovered[BoneIndex] = true; // already under a chosen bone
			continue;
		}
		for (const TCHAR* Pattern : ChainPatterns)
		{
			if (BoneNameContains(RefSkeleton, BoneIndex, Pattern))
			{
				bCovered[BoneIndex] = true;
				OutBones.Add(RefSkeleton.GetBoneName(BoneIndex));
				break;
			}
		}
	}
}

void USkylandersSimpleAnimInstance::ResolveUpperBodyRoots()
{
	USkeletalMeshComponent* MeshComp = GetOwningComponent();
	USkeletalMesh* Mesh = MeshComp ? MeshComp->GetSkeletalMeshAsset() : nullptr;
	if (bUpperRootsResolved && UpperRootsResolvedForMesh.Get() == Mesh && UpperRootsResolvedForBone == UpperBodyRootBone)
	{
		return;
	}
	bUpperRootsResolved = true;
	UpperRootsResolvedForMesh = Mesh;
	UpperRootsResolvedForBone = UpperBodyRootBone;
	ResolvedUpperRoots.Reset();
	if (Mesh)
	{
		FindUpperBodyRootBones(Mesh->GetRefSkeleton(), UpperBodyRootBone, ResolvedUpperRoots);
	}
}

void USkylandersSimpleAnimInstance::PlayUpperBodyAnim(UAnimSequenceBase* Anim, float PlayRate)
{
	if (!Anim) return;

	// No spine-like bone on this skeleton: play it full body so callers never
	// have to care which skeletons support the layer
	ResolveUpperBodyRoots();
	if (ResolvedUpperRoots.Num() == 0)
	{
		PlayFullBodyAnim(Anim, PlayRate, false);
		return;
	}

	ActiveUpper = Anim;
	UpperPoseSource = Anim;
	UpperElapsed = 0.0f;
	UpperPlayRate = FMath::Max(PlayRate, 0.01f);
}

void USkylandersSimpleAnimInstance::StopUpperBodyAnim()
{
	// UpperPoseSource stays so the layer blends out instead of popping
	ActiveUpper = nullptr;
}

void USkylandersSimpleAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	// Advance / expire the upper-body one-shot. It starts blending out a blend
	// time before its end so the last frames ease back into idle/run.
	float TargetUpperWeight = 0.0f;
	if (ActiveUpper)
	{
		UpperElapsed += DeltaSeconds * UpperPlayRate;
		const float UpperLength = ActiveUpper->GetPlayLength();
		if (UpperElapsed >= UpperLength)
		{
			ActiveUpper = nullptr;
		}
		else if (UpperLength - UpperElapsed > GOverrideBlendTime * UpperPlayRate)
		{
			TargetUpperWeight = 1.0f;
		}
	}
	UpperBlendWeight = FMath::FInterpConstantTo(UpperBlendWeight, TargetUpperWeight, DeltaSeconds, 1.0f / GOverrideBlendTime);
	if (!ActiveUpper && UpperBlendWeight <= KINDA_SMALL_NUMBER)
	{
		UpperPoseSource = nullptr; // fully blended out
		UpperBlendWeight = 0.0f;
	}
	ResolveUpperBodyRoots();

	// Advance / expire the override
	float TargetOverrideWeight = 0.0f;
	if (ActiveOverride)
	{
		OverrideElapsed += DeltaSeconds * ActivePlayRate;
		const float Length = ActiveOverride->GetPlayLength();
		if (OverrideElapsed >= Length)
		{
			if (bHoldOverrideLastFrame)
			{
				OverrideElapsed = Length - 0.001f; // Freeze on the final pose (death)
			}
			else
			{
				ActiveOverride = nullptr;
			}
		}
		if (ActiveOverride) TargetOverrideWeight = 1.0f;
	}

	// Quick blend in/out so overrides don't pop (~0.1s)
	OverrideBlendWeight = FMath::FInterpConstantTo(OverrideBlendWeight, TargetOverrideWeight, DeltaSeconds, 10.0f);

	// Locomotion alpha from pawn speed
	float Speed = 0.0f;
	if (APawn* Pawn = TryGetPawnOwner())
	{
		Speed = Pawn->GetVelocity().Size2D();
	}
	const float Alpha = (RunAtSpeed > 1.0f) ? FMath::Clamp(Speed / RunAtSpeed, 0.0f, 1.0f) : 0.0f;

	// Push state to the proxy
	FSkylandersSimpleAnimProxy& Proxy = GetProxyOnGameThread<FSkylandersSimpleAnimProxy>();
	Proxy.IdleSequence = IdleAnim;
	Proxy.RunSequence = RunAnim;
	Proxy.OverrideSequence = ActiveOverride;
	Proxy.LocomotionAlpha = Alpha;
	Proxy.OverrideWeight = OverrideBlendWeight;
	Proxy.OverrideTime = OverrideElapsed;
	Proxy.OverridePlayRate = ActivePlayRate;
	Proxy.RunPlayRate = (RunAnimSpeed > 1.0f) ? FMath::Clamp(Speed / RunAnimSpeed, 0.6f, 1.75f) : 1.0f;
	Proxy.UpperSequence = UpperPoseSource;
	Proxy.UpperWeight = UpperBlendWeight;
	Proxy.UpperTime = UpperElapsed;
	if (Proxy.UpperRootBones != ResolvedUpperRoots)
	{
		Proxy.UpperRootBones = ResolvedUpperRoots;
		Proxy.bUpperMaskDirty = true;
	}
}

// ========== Worker thread (proxy) ==========

void FSkylandersSimpleAnimProxy::UpdateAnimationNode(const FAnimationUpdateContext& InContext)
{
	const float Dt = InContext.GetDeltaTime();
	IdleTime += Dt;
	RunTime += Dt * RunPlayRate;
}

// The ripped animations bake world travel into the skeleton — sometimes on the
// ROOT bone, sometimes on the PELVIS one level below (Tree Rex's stampede anims
// fly the pelvis hundreds of units). Played raw the mesh drifts away from its
// capsule. Pin both bones' translations to the ANIMATION'S OWN FIRST FRAME:
// baked travel is removed while each pose keeps its authored ground height.
// (Pinning to the reference pose instead lifted characters into the air —
// these meshes pivot at their center, so the ref-pose root floats high.)
using FFirstFramePin = FSkylandersSimpleAnimProxy::FFirstFramePin;

static const FFirstFramePin& GetFirstFramePin(UAnimSequenceBase* Sequence, FPoseContext& Scratch,
	TMap<const UAnimSequenceBase*, FFirstFramePin>& Cache)
{
	if (const FFirstFramePin* Found = Cache.Find(Sequence))
	{
		return *Found;
	}
	FPoseContext FirstFrame(Scratch);
	FAnimationPoseData PoseData(FirstFrame);
	FAnimExtractContext Extract(0.0, false);
	Sequence->GetAnimationPose(PoseData, Extract);

	FFirstFramePin Pin;
	if (FirstFrame.Pose.GetNumBones() > 0)
	{
		Pin.Root = FirstFrame.Pose[FCompactPoseBoneIndex(0)].GetTranslation();
	}
	if (FirstFrame.Pose.GetNumBones() > 1)
	{
		Pin.Pelvis = FirstFrame.Pose[FCompactPoseBoneIndex(1)].GetTranslation();
		Pin.bHasPelvis = true;
	}
	return Cache.Add(Sequence, Pin);
}

// Skeletons converted from the game dump have a wrapper bone 0 ("<Name>_Armature",
// scale 100, rotated) with the real root at bone 1, and the travel is spread
// differently per character: the Troll's run moves the root 4 m back while the
// pelvis moves 4 m forward (net zero), Tree Rex parents his thighs straight to
// the root. Pinning bones by index made those bodies slide back and forth over
// their capsules. Instead: pick the root's biggest child branch as the body
// anchor and shift the ROOT so that anchor keeps its reference-pose horizontal
// position in component space. Height is left alone, so hops and leaps show.
static bool LockDumpSkeletonRoot(FPoseContext& Pose)
{
	const FBoneContainer& Bones = Pose.Pose.GetBoneContainer();
	const FReferenceSkeleton& Ref = Bones.GetReferenceSkeleton();
	const int32 Num = Ref.GetNum();
	if (Num < 3 || !Ref.GetBoneName(0).ToString().Contains(TEXT("armature"), ESearchCase::IgnoreCase))
	{
		return false;
	}
	const int32 RootMesh = 1;

	// Which direct child of the root owns the most bones?
	TArray<int32, TInlineAllocator<128>> TopChild;
	TArray<int32, TInlineAllocator<128>> Count;
	TopChild.Init(INDEX_NONE, Num);
	Count.Init(0, Num);
	int32 AnchorMesh = INDEX_NONE;
	for (int32 Bone = RootMesh + 1; Bone < Num; ++Bone)
	{
		const int32 Parent = Ref.GetParentIndex(Bone);
		if (Parent == RootMesh) TopChild[Bone] = Bone;
		else if (Parent > RootMesh) TopChild[Bone] = TopChild[Parent];
		const int32 Top = TopChild[Bone];
		if (Top == INDEX_NONE) continue;
		++Count[Top];
		if (AnchorMesh == INDEX_NONE || Count[Top] > Count[AnchorMesh]) AnchorMesh = Top;
	}
	if (AnchorMesh == INDEX_NONE) return false;

	const FCompactPoseBoneIndex ArmC = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(0));
	const FCompactPoseBoneIndex RootC = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(RootMesh));
	const FCompactPoseBoneIndex AnchorC = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(AnchorMesh));
	if (!Pose.Pose.IsValidIndex(ArmC) || !Pose.Pose.IsValidIndex(RootC) || !Pose.Pose.IsValidIndex(AnchorC))
	{
		return false;
	}

	const FTransform ArmXf = Pose.Pose[ArmC];
	FTransform RootXf = Pose.Pose[RootC];
	const FVector Now = (Pose.Pose[AnchorC] * RootXf * ArmXf).GetTranslation();
	const FVector Rest = (Bones.GetRefPoseTransform(AnchorC) * Bones.GetRefPoseTransform(RootC)
		* Bones.GetRefPoseTransform(ArmC)).GetTranslation();
	FVector Drift = Now - Rest;
	Drift.Z = 0.0;
	RootXf.AddToTranslation(-ArmXf.InverseTransformVector(Drift));
	Pose.Pose[RootC] = RootXf;
	return true;
}

static void LockRootBone(UAnimSequenceBase* Sequence, FPoseContext& Pose,
	TMap<const UAnimSequenceBase*, FFirstFramePin>& Cache)
{
	if (Pose.Pose.GetNumBones() <= 0) return;
	if (LockDumpSkeletonRoot(Pose)) return;
	const FFirstFramePin& Pin = GetFirstFramePin(Sequence, Pose, Cache);

	// Root: centered on the capsule horizontally, first-frame height (charge
	// anims can even START displaced, so the anim's X/Y can't be trusted)
	const FCompactPoseBoneIndex Root(0);
	FTransform RootXf = Pose.Pose[Root];
	RootXf.SetTranslation(FVector(0.0f, 0.0f, Pin.Root.Z));
	Pose.Pose[Root] = RootXf;

	// Pelvis: hold the first-frame offset so travel baked one level down
	// can't carry the body away either
	if (Pin.bHasPelvis && Pose.Pose.GetNumBones() > 1)
	{
		const FCompactPoseBoneIndex Pelvis(1);
		FTransform PelvisXf = Pose.Pose[Pelvis];
		PelvisXf.SetTranslation(Pin.Pelvis);
		Pose.Pose[Pelvis] = PelvisXf;
	}
}

// Samples one looping sequence at the given accumulated time
static void SampleLooping(UAnimSequenceBase* Sequence, float Time, FPoseContext& Output,
	TMap<const UAnimSequenceBase*, FFirstFramePin>& Cache)
{
	const float Length = Sequence->GetPlayLength();
	const float Wrapped = (Length > 0.0f) ? FMath::Fmod(Time, Length) : 0.0f;
	FAnimationPoseData PoseData(Output);
	FAnimExtractContext Extract(static_cast<double>(Wrapped), false);
	Sequence->GetAnimationPose(PoseData, Extract);
	LockRootBone(Sequence, Output, Cache);
}

// Builds the per-bone upper-body mask for the bones this LOD evaluates: 1 for
// every bone named in UpperRootBones and everything below it, 0 elsewhere.
void FSkylandersSimpleAnimProxy::RebuildUpperMaskIfNeeded(const FBoneContainer& InBones)
{
	const int32 NumBones = InBones.GetCompactPoseNumBones();
	if (!bUpperMaskDirty && UpperMaskSerial == InBones.GetSerialNumber() && UpperMask.Num() == NumBones)
	{
		return;
	}
	bUpperMaskDirty = false;
	UpperMaskSerial = InBones.GetSerialNumber();
	UpperMask.Init(0.0f, NumBones);
	UpperMaskRootIndices.Reset();
	bUpperMaskHasBones = false;
	if (UpperRootBones.Num() == 0)
	{
		return;
	}

	const FReferenceSkeleton& RefSkeleton = InBones.GetReferenceSkeleton();
	const TArray<FBoneIndexType>& BoneIndices = InBones.GetBoneIndicesArray();
	for (int32 Index = 0; Index < NumBones; ++Index)
	{
		// Parents always precede their children in the compact pose
		const int32 ParentIndex = InBones.GetParentBoneIndex(FCompactPoseBoneIndex(Index)).GetInt();
		if (UpperMask.IsValidIndex(ParentIndex) && UpperMask[ParentIndex] > 0.0f)
		{
			UpperMask[Index] = 1.0f;
		}
		else if (UpperRootBones.Contains(RefSkeleton.GetBoneName(static_cast<int32>(BoneIndices[Index]))))
		{
			UpperMask[Index] = 1.0f;
			UpperMaskRootIndices.Add(Index);
			bUpperMaskHasBones = true;
		}
	}
}

bool FSkylandersSimpleAnimProxy::Evaluate(FPoseContext& Output)
{
	const bool bHasIdle = IdleSequence != nullptr;
	const bool bHasRun = RunSequence != nullptr;

	if (!bHasIdle && !bHasRun && !OverrideSequence && !UpperSequence)
	{
		Output.ResetToRefPose();
		return true;
	}

	// --- Locomotion pose (idle/run blend) ---
	FPoseContext Locomotion(Output);
	if (bHasIdle && bHasRun && LocomotionAlpha > KINDA_SMALL_NUMBER && LocomotionAlpha < 1.0f - KINDA_SMALL_NUMBER)
	{
		FPoseContext IdlePose(Output);
		FPoseContext RunPose(Output);
		SampleLooping(IdleSequence, IdleTime, IdlePose, RootFirstFrameCache);
		SampleLooping(RunSequence, RunTime, RunPose, RootFirstFrameCache);

		const FAnimationPoseData IdleData(IdlePose);
		const FAnimationPoseData RunData(RunPose);
		FAnimationPoseData BlendedData(Locomotion);
		FAnimationRuntime::BlendTwoPosesTogether(IdleData, RunData, 1.0f - LocomotionAlpha, BlendedData);
	}
	else if (bHasRun && LocomotionAlpha >= 1.0f - KINDA_SMALL_NUMBER)
	{
		SampleLooping(RunSequence, RunTime, Locomotion, RootFirstFrameCache);
	}
	else if (bHasIdle)
	{
		SampleLooping(IdleSequence, IdleTime, Locomotion, RootFirstFrameCache);
	}
	else
	{
		Locomotion.ResetToRefPose();
	}

	// --- Upper-body one-shot (basic attack / hit react) over locomotion ---
	// Only the masked bones take the clip, so idle/run keeps driving the legs.
	// Skipped while a full-body override fully covers it. The clip is sampled
	// raw (no root/pelvis pinning, no RootFirstFrameCache entry): those bones
	// are outside the mask, and the bones the mask STARTS at keep locomotion's
	// translation, so travel baked into the clip can't pull the torso off the hips.
	const bool bFullBodyCoversAll = OverrideSequence && OverrideWeight >= 1.0f - KINDA_SMALL_NUMBER;
	if (UpperSequence && UpperWeight > KINDA_SMALL_NUMBER && !bFullBodyCoversAll)
	{
		RebuildUpperMaskIfNeeded(Output.Pose.GetBoneContainer());
		const int32 NumBones = Locomotion.Pose.GetNumBones();
		if (bUpperMaskHasBones && UpperMask.Num() == NumBones)
		{
			FPoseContext UpperPose(Output);
			const float UpperLength = UpperSequence->GetPlayLength();
			const float UpperSampleTime = FMath::Clamp(UpperTime, 0.0f, FMath::Max(UpperLength - 0.001f, 0.0f));
			FAnimationPoseData UpperData(UpperPose);
			FAnimExtractContext UpperExtract(static_cast<double>(UpperSampleTime), false);
			UpperSequence->GetAnimationPose(UpperData, UpperExtract);

			const float Weight = FMath::Clamp(UpperWeight, 0.0f, 1.0f);
			const bool bFullWeight = Weight >= 1.0f - KINDA_SMALL_NUMBER;
			if (UpperPose.Pose.GetNumBones() == NumBones)
			{
				for (int32 Index = 0; Index < NumBones; ++Index)
				{
					if (UpperMask[Index] <= 0.0f)
					{
						continue;
					}
					const FCompactPoseBoneIndex Bone(Index);
					const FTransform Base = Locomotion.Pose[Bone];
					const FTransform& Upper = UpperPose.Pose[Bone];
					FTransform Result = Upper;
					if (!bFullWeight)
					{
						FQuat Rotation = FQuat::FastLerp(Base.GetRotation(), Upper.GetRotation(), Weight);
						Rotation.Normalize();
						Result.SetRotation(Rotation);
						Result.SetTranslation(FMath::Lerp(Base.GetTranslation(), Upper.GetTranslation(), Weight));
						Result.SetScale3D(FMath::Lerp(Base.GetScale3D(), Upper.GetScale3D(), Weight));
					}
					if (UpperMaskRootIndices.Contains(Index))
					{
						Result.SetTranslation(Base.GetTranslation());
					}
					Locomotion.Pose[Bone] = Result;
				}
			}
		}
	}

	// --- Full-body override (attack/ability/death), blended over locomotion ---
	if (OverrideSequence && OverrideWeight > KINDA_SMALL_NUMBER)
	{
		FPoseContext OverridePose(Output);
		const float Length = OverrideSequence->GetPlayLength();
		const float Time = FMath::Clamp(OverrideTime, 0.0f, FMath::Max(Length - 0.001f, 0.0f));
		FAnimationPoseData OverrideData(OverridePose);
		FAnimExtractContext Extract(static_cast<double>(Time), false);
		OverrideSequence->GetAnimationPose(OverrideData, Extract);
		LockRootBone(OverrideSequence, OverridePose, RootFirstFrameCache);

		if (OverrideWeight >= 1.0f - KINDA_SMALL_NUMBER)
		{
			Output.Pose.CopyBonesFrom(OverridePose.Pose);
			Output.Curve.CopyFrom(OverridePose.Curve);
			Output.CustomAttributes.CopyFrom(OverridePose.CustomAttributes);
		}
		else
		{
			const FAnimationPoseData LocomotionData(Locomotion);
			const FAnimationPoseData OverrideConstData(OverridePose);
			FAnimationPoseData OutData(Output);
			FAnimationRuntime::BlendTwoPosesTogether(OverrideConstData, LocomotionData, OverrideWeight, OutData);
		}
	}
	else
	{
		Output.Pose.CopyBonesFrom(Locomotion.Pose);
		Output.Curve.CopyFrom(Locomotion.Curve);
		Output.CustomAttributes.CopyFrom(Locomotion.CustomAttributes);
	}

	return true;
}
