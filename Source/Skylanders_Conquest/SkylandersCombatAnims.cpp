// Skylanders Conquest - Combat animation set for AI units

#include "SkylandersCombatAnims.h"
#include "SkylandersSimpleAnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
	struct FCombatAnimDef
	{
		const TCHAR* Folder;
		const TCHAR* Attack;
		const TCHAR* Ability; // nullptr = reuse the attack clip
		// Real enemies' attacks are whole-body clips (a Chompy IS its bite); the
		// Skylander rips have "_partial" clips made for layering over a run.
		bool bFullBodyAttack = false;
	};

	// Keep in sync with Scripts/ImportCombatAnims.py (it imports exactly these).
	// Hex, Tree Rex and Spyro already carry these clips from their playable kits.
	const FCombatAnimDef Defs[] =
	{
		// AI gods
		{ TEXT("StealthElf"),     TEXT("attack_doubleslice_partial"),         TEXT("attack_finisherattack360") },
		{ TEXT("KaosSensei"),     TEXT("attack_primary_magic_staff"),         TEXT("attack_doomsharkcast") },
		{ TEXT("ChompyMage"),     TEXT("attack_chompzooka_partial"),          TEXT("attack_chargedshot") },
		{ TEXT("Cynder"),         TEXT("spectrallightning_attack_partial"),   nullptr },
		{ TEXT("Spyro"),          TEXT("flameball_shoot_partial"),            TEXT("charge_fast") },
		{ TEXT("Hex"),            TEXT("conjurephantomorb_left_partial"),     TEXT("twicetheorbage_partial") },
		{ TEXT("TreeRex"),        TEXT("photosynthesiscannon_basic_partial"), TEXT("photosynthesiscannon_basic") },
		// Lane minions
		{ TEXT("CrockWarrior"),   TEXT("attack_smashattack"),                 nullptr },
		{ TEXT("Scorpion"),       TEXT("attack_poisonlob_l_partial"),         nullptr },
		{ TEXT("Chompy_Minion"),  TEXT("attack01"),                           nullptr, true },
		{ TEXT("Troll_Blaster"),  TEXT("attack_fire"),                        nullptr, true },
		{ TEXT("Rat_Melee"),      TEXT("attack_mallet_swing"),                nullptr, true },
		// Jungle camps
		{ TEXT("Rat_Brute"),      TEXT("attack"),                             TEXT("attack_pounce"), true },
		{ TEXT("Troll_Brute"),    TEXT("attack"),                             TEXT("attack_smashfire"), true },
		{ TEXT("CastleHeavy"),    TEXT("attack_mallet_swing"),                TEXT("attack_mallet_overhand"), true },
		{ TEXT("Zapper_Heavy"),   TEXT("attack_slam"),                        nullptr, true },
		{ TEXT("Shaman"),         TEXT("attack_wolf_partial"),                nullptr },
		{ TEXT("GoldenQueen"),    TEXT("attack_primary_a"),                   nullptr },
		{ TEXT("BadJuju"),        TEXT("attack_blades_01"),                   nullptr },
		{ TEXT("GraveClobberer"), TEXT("attack_lariat"),                      nullptr },
	};

	UAnimSequenceBase* LoadClip(const FString& Folder, const TCHAR* Clip)
	{
		if (!Clip) return nullptr;
		return LoadObject<UAnimSequenceBase>(nullptr,
			*FString::Printf(TEXT("/Game/Characters/%s/Animations/%s"), *Folder, Clip),
			nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	USkylandersSimpleAnimInstance* SimpleOf(USkeletalMeshComponent* Mesh)
	{
		return Mesh ? Cast<USkylandersSimpleAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
	}
}

UAnimSequenceBase* FSkylandersCombatAnims::LoadLocomotion(const FString& Folder, bool bRun)
{
	// The real on-foot loops first; "drive_*" (kart poses) only for old rips that lack them.
	if (UAnimSequenceBase* Clip = LoadClip(Folder, bRun ? TEXT("run") : TEXT("idle"))) return Clip;
	return LoadClip(Folder, bRun ? TEXT("drive_run") : TEXT("drive_idle"));
}

void FSkylandersCombatAnims::Load(const FString& Folder)
{
	for (const FCombatAnimDef& Def : Defs)
	{
		if (!Folder.Equals(Def.Folder, ESearchCase::IgnoreCase)) continue;

		Attack = LoadClip(Folder, Def.Attack);
		Ability = Def.Ability ? LoadClip(Folder, Def.Ability) : nullptr;
		if (!Ability) Ability = Attack;
		bFullBodyAttack = Def.bFullBodyAttack;
		// The Skylander rips name these two one way, the game's own enemies another
		Hit = LoadClip(Folder, TEXT("takehit_groundfront"));
		if (!Hit) Hit = LoadClip(Folder, TEXT("takehit_high"));
		Death = LoadClip(Folder, TEXT("knockaway_back"));
		if (!Death) Death = LoadClip(Folder, TEXT("death"));
		return;
	}
}

void FSkylandersCombatAnims::PlayAttack(USkeletalMeshComponent* Mesh, float PlayRate) const
{
	USkylandersSimpleAnimInstance* Simple = SimpleOf(Mesh);
	if (Simple && Attack && !Simple->IsFullBodyAnimPlaying())
	{
		if (bFullBodyAttack) Simple->PlayFullBodyAnim(Attack, PlayRate);
		else Simple->PlayUpperBodyAnim(Attack, PlayRate);
	}
}

void FSkylandersCombatAnims::PlayAbility(USkeletalMeshComponent* Mesh, float PlayRate) const
{
	USkylandersSimpleAnimInstance* Simple = SimpleOf(Mesh);
	if (Simple && Ability)
	{
		Simple->PlayFullBodyAnim(Ability, PlayRate);
	}
}

void FSkylandersCombatAnims::PlayHit(USkeletalMeshComponent* Mesh, float WorldTime)
{
	USkylandersSimpleAnimInstance* Simple = SimpleOf(Mesh);
	if (!Simple || !Hit) return;
	if (WorldTime - LastHitTime < HitInterval) return;
	// Never cut off an attack, a cast or the death pose with a flinch
	if (Simple->IsFullBodyAnimPlaying() || Simple->IsUpperBodyAnimPlaying()) return;

	LastHitTime = WorldTime;
	if (bFullBodyAttack) Simple->PlayFullBodyAnim(Hit, 1.4f);
	else Simple->PlayUpperBodyAnim(Hit, 1.2f);
}

float FSkylandersCombatAnims::PlayDeath(USkeletalMeshComponent* Mesh) const
{
	USkylandersSimpleAnimInstance* Simple = SimpleOf(Mesh);
	if (!Simple || !Death) return 0.0f;

	Simple->StopUpperBodyAnim();
	const float PlayRate = 1.25f;
	Simple->PlayFullBodyAnim(Death, PlayRate, /*bHoldLastFrame*/ true);
	return FMath::Min(Death->GetPlayLength() / PlayRate, MaxDeathLinger);
}

void FSkylandersCombatAnims::Reset(USkeletalMeshComponent* Mesh)
{
	LastHitTime = -100.0f;
	if (USkylandersSimpleAnimInstance* Simple = SimpleOf(Mesh))
	{
		Simple->StopUpperBodyAnim();
		Simple->StopFullBodyAnim();
	}
}
