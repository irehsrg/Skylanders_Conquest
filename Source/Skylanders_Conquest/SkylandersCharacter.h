// Skylanders Conquest - Player Character with Health, Mana, Coins, Abilities, Inventory

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "SkylandersItem.h"
#include "SkylandersCharacter.generated.h"

// Forward declarations
class UInputMappingContext;
class UInputAction;
class UUserWidget;
class UWidget;
class UTextBlock;
class USpringArmComponent;
class UCameraComponent;
class UAnimSequenceBase;
class UStaticMeshComponent;
class USoundBase;
class UTexture2D;
class UMaterialInterface;
struct FInputActionValue;
class FProperty;

UCLASS()
class SKYLANDERS_CONQUEST_API ASkylandersCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ASkylandersCharacter();

protected:
	virtual void BeginPlay() override;

public:
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	virtual void OnJumped_Implementation() override;

	// ========== COMPONENTS ==========

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	USpringArmComponent* CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	UCameraComponent* FollowCamera;

	/** Re-derives boom/camera from the per-character base framing and the player's
	 *  camera settings. Safe to call any time (the settings screen calls it live). */
	void ApplyCameraSettings();

	// Gun mesh components attached to hands
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	USkeletalMeshComponent* LeftGunMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	USkeletalMeshComponent* RightGunMesh;

	// ========== VFX INDICATOR COMPONENTS ==========

	// Ground aim circle (flat cylinder, repositioned each tick)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	UStaticMeshComponent* GroundAimIndicator;

	// Thin line on the ground from the character out to the aim circle
	// (SMITE-style slider — only visible while aiming a ground ability)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	UStaticMeshComponent* GroundAimLine;

	// Recall channeling circle
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "VFX")
	UStaticMeshComponent* RecallIndicator;

	// Yamato charge-up sphere (spawned actor, destroyed on fire)
	UPROPERTY()
	AActor* YamatoChargeVFX;

	// ========== CHARACTER IDENTITY ==========

	// Display name shown in kill feed / select screens
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character")
	FString CharacterName;

	// Role blurb ("Gunslinger", "Undead Sorceress", ...)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Character")
	FString CharacterRole;

	// ========== STATS ==========

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float MaxHealth;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CurrentHealth;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float MaxMana;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CurrentMana;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float ManaRegenRate; // Mana per second

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	int32 PlayerLevel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	int32 Coins;

	// Cumulative gold earned (never spent down) — the team-economy metric shown
	// on the HUD; Coins is the spendable balance.
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	int32 TotalGoldEarned;

	// XP
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CurrentXP;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float XPToNextLevel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	int32 MaxLevel;

	// Stat growth per level
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float HealthPerLevel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float ManaPerLevel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float ManaRegenPerLevel;

	// ========== INVENTORY & SHOP ==========

	static const int32 MaxInventorySlots = 6;

	// Gold every hero (player and AI gods) spawns with, enough for one starter item
	static constexpr int32 StartingGold = 500;

	// Inventory: stores ItemIDs (0 = empty slot)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TArray<int32> Inventory;

	// Whether player is in spawn area (can purchase)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	bool bIsInSpawnArea;

	/** Buying and selling are allowed in spawn or while dead (SMITE rules). */
	bool CanShopNow() const { return bIsInSpawnArea || CurrentHealth <= 0.0f; }

	// Whether shop UI is open
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	bool bIsShopOpen;

	// Passive gold income
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float PassiveGoldPerSecond;

	float PassiveGoldAccumulator; // Fractional gold accumulator

	// Base stats (before items) - used for recalculation
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float BasePower;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float HealthRegenRate; // Base HP per second

	// Bonus stats from items (read-only, recalculated)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item Stats")
	FSkylandersItemStats ItemBonusStats;

	// Shop widget class (set in Blueprint)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TSubclassOf<UUserWidget> ShopWidgetClass;

	// Shop widget instance
	UPROPERTY(BlueprintReadOnly, Category = "UI")
	UUserWidget* ShopWidget;

	// ========== RECALL ==========

	UPROPERTY(BlueprintReadOnly, Category = "Recall")
	bool bIsRecalling;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recall")
	float RecallChannelTime; // 5.0 seconds

	UPROPERTY(BlueprintReadOnly, Category = "Recall")
	float RecallRemainingTime;

	FTimerHandle RecallTimerHandle;

	// Death respawn countdown
	float DeathRespawnTimeTotal;
	float DeathRespawnTimeRemaining;

	// ========== KDA & GAME TRACKING ==========

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 Kills;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 Deaths;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 CreepScore;

	// Damaged an enemy god within AssistWindowSeconds of its death without
	// landing the kill (see ASkylandersEnemyGod::Die)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats")
	int32 Assists;

	// Opposing heroes (red gods) that hit us recently -> world time of their last
	// hit. Resolved through the instigator chain like the gods' LastDamageCauser,
	// so a projectile credits its shooter. Read and cleared by Die() for assists.
	TMap<TWeakObjectPtr<AActor>, float> RecentHeroDamagers;

	// Pawn behind the most recent hit (any source); Die() credits it as the killer
	TWeakObjectPtr<AActor> LastDamageCauser;

	// Kill/assist window shared by the player and the gods
	static constexpr float AssistWindowSeconds = 10.0f;

	// The hero (player or god) behind a hit: follows projectile/AoE -> instigator.
	// Null when the hit came from a minion, tower, camp or the environment.
	static AActor* ResolveDamageHero(AActor* DamageCauser);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats")
	float GameElapsedTime;

	UFUNCTION(BlueprintCallable, Category = "Recall")
	void StartRecall();

	UFUNCTION(BlueprintCallable, Category = "Recall")
	void CancelRecall();

	UFUNCTION(BlueprintCallable, Category = "Recall")
	void CompleteRecall();

	UFUNCTION(BlueprintCallable, Category = "Recall")
	void TeleportToBase();

	// ========== ABILITY LEVELING ==========

	// Unspent skill points
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	int32 AbilityPoints;

	// Current rank of each ability (0 = not learned, 1-5)
	int32 AbilityLevels[4];

	// Max rank per ability
	static const int32 MaxAbilityRank = 5;

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	void LevelUpAbility(int32 AbilityIndex);

	// Settings > Gameplay > "auto-level abilities": spends every held skill point,
	// the ultimate whenever it can rank up, else the lowest-rank basic ability.
	// A no-op while the option is off, so it is safe to call after any point gain.
	void TryAutoLevelAbilities();

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	bool CanLevelAbility(int32 AbilityIndex) const;

	int32 GetAbilityRank(int32 AbilityIndex) const;

	// ========== ABILITIES ==========

	// Ability 1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability1_Cooldown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability1_ManaCost;

	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	float Ability1_RemainingCooldown;

	// Ability 2
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability2_Cooldown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability2_ManaCost;

	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	float Ability2_RemainingCooldown;

	// Ability 3
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability3_Cooldown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability3_ManaCost;

	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	float Ability3_RemainingCooldown;

	// Ability 4 (Ultimate)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability4_Cooldown;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float Ability4_ManaCost;

	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	float Ability4_RemainingCooldown;

	// ========== HUD ==========

	// Per-character HUD art. Hex/Tree Rex set these in their constructors;
	// entries still null at BeginPlay get Trigger Happy's art (the base kit).
	UPROPERTY(EditAnywhere, Category = "UI")
	UTexture2D* AbilityIconTextures[4];

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	UTexture2D* PortraitTexture;

	// Optional Blueprint HUD override. Left empty (or pointing at the legacy
	// WBP_MainHUD) the C++ USkylandersMainHUDWidget is used; any other class is
	// honored through the old widget-name lookups.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "UI")
	TSubclassOf<UUserWidget> MainHUDClass;

	// Whichever HUD is on screen (the C++ HUD or a Blueprint override)
	UPROPERTY(BlueprintReadOnly, Category = "UI")
	UUserWidget* MainHUDWidget;

	// Set when MainHUDWidget is the C++ HUD; null for a Blueprint override
	UPROPERTY()
	class USkylandersMainHUDWidget* NativeHUD;

	// ========== INVENTORY HUD ==========

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	class USkylandersInventoryWidget* InventoryHUDWidget;

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	class USkylandersItemHUDWidget* ItemHUDWidget;

	void CreateInventoryHUD();

	// ========== MINIMAP & SCOREBOARD ==========

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	class USkylandersMinimapWidget* MinimapWidget;

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	class USkylandersScoreboardWidget* ScoreboardWidget;

	void ShowScoreboard();
	void HideScoreboard();

	// ========== PAUSE MENU ==========

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	class USkylandersPauseMenuWidget* PauseMenuWidget;

	/** Opens the pause menu and pauses the match; closes it if already open. */
	UFUNCTION(BlueprintCallable, Category = "UI")
	void TogglePauseMenu();

	/** Restores gameplay input once the pause menu closes. */
	void OnPauseMenuClosed();

	// ========== PROJECTILE ==========

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	TSubclassOf<AActor> ProjectileClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	FVector ProjectileSpawnOffset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float ProjectileSpeed;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float FireRate; // Shots per second (e.g., 2.0 = fire every 0.5 seconds)

	// Auto-attack reach used for the ground aim indicator (and melee swings)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float AutoAttackRange;

	// Tint applied to auto-attack projectiles that use the C++ fallback mesh
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	FLinearColor AutoAttackProjectileColor;

	// Uniform scale of the fallback auto-attack projectile sphere
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float AutoAttackProjectileScale;

	// ========== CLEAVE (multi-target autos) ==========
	// SMITE-style: some gods' autos splash. 0 = never cleave, 1 = every auto,
	// N = every Nth auto in the chain (e.g. 3 = every third swing).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	int32 CleaveEveryNthHit;

	// Splash radius applied on a cleaving auto
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float CleaveRadius;

	// Fraction of auto damage dealt to secondary cleave targets
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float CleaveDamageFraction;

	// Rolling count of autos fired (drives the every-Nth cleave cadence)
	int32 AutoAttackCounter;

	// Temporary protections from ability buffs (e.g. Tree Rex Barkskin).
	// Separate from ItemBonusStats because RecalculateItemBonuses() rebuilds
	// that struct from the inventory and would wipe a buff stored there.
	UPROPERTY(BlueprintReadOnly, Category = "Stats")
	float BuffProtections;

	// Innate protections so Penetration has something to bite on before
	// the target itemizes. Derived from PlayerLevel at read time in
	// GetEffectiveProtections() rather than accumulated, so death/respawn
	// level resets can never double-count it.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float BaseProtections;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float ProtectionsPerLevel;

	// Movement penalties
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float StrafeSpeedMultiplier; // Speed when strafing (0-1)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float BackpedalSpeedMultiplier; // Speed when moving backward (0-1)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float AttackMoveSpeedMultiplier; // Speed while attack slow is active (0-1)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float AttackSlowDuration; // How long the attack slow lasts

	float AttackSlowRemainingTime; // Timer for attack movement penalty
	float BaseMaxWalkSpeed; // Stored base walk speed

	// Ability 3 - Golden Machine Gun state
	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	bool bMachineGunActive;

	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	float MachineGunRemainingTime;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float MachineGunDuration;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float MachineGunFireRate; // Shots per second during minigun

	// Ability 4 - Yamato Blast state
	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	bool bChargingYamato;

	UPROPERTY(BlueprintReadOnly, Category = "Abilities")
	float YamatoChargeRemaining;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float YamatoChargeTime;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float YamatoDamage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Abilities")
	float YamatoRange; // Close range blast radius

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	float LastFireTime;

	UPROPERTY(BlueprintReadOnly, Category = "Combat")
	bool bFireFromLeftGun; // Alternates between left and right gun

	// ========== INPUT ==========

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputMappingContext* DefaultMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* LookAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* JumpAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* FireAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* Ability1Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* Ability2Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* Ability3Action;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* Ability4Action;

	// ========== PUBLIC FUNCTIONS ==========

	// Damage and healing
	UFUNCTION(BlueprintCallable, Category = "Stats")
	// DamageCauser is optional so environment/minion callers compile unchanged;
	// when given, its (instigator's) item Penetration lowers our protections.
	void TakeDamage_Custom(float DamageAmount, AActor* DamageCauser = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void Heal(float HealAmount);

	// Mana management
	UFUNCTION(BlueprintCallable, Category = "Stats")
	bool UseMana(float ManaCost);

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void RestoreMana(float ManaAmount);

	// Coins
	UFUNCTION(BlueprintCallable, Category = "Stats")
	void AddCoins(int32 Amount);

	// Level & XP
	UFUNCTION(BlueprintCallable, Category = "Stats")
	void LevelUp();

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void AddXP(float Amount);

	// Death and respawn
	UFUNCTION(BlueprintCallable, Category = "Stats")
	void Die();

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void Respawn();

	// HUD updates. Cheap: only marks the HUD dirty; the widget writes happen
	// once per frame in FlushHUD() at the end of Tick (regen calls this every frame).
	UFUNCTION(BlueprintCallable, Category = "UI")
	void UpdateHUD();

	// Writes the HUD widgets if UpdateHUD() marked them dirty since the last flush
	void FlushHUD();

	// Swaps the HUD's ability icons/portrait to this character's art (if set)
	void ApplyCharacterHUDArt();

	// Abilities (virtual — each character overrides with their own kit)
	UFUNCTION(BlueprintCallable, Category = "Abilities")
	virtual void UseAbility1();

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	virtual void UseAbility2();

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	virtual void UseAbility3();

	UFUNCTION(BlueprintCallable, Category = "Abilities")
	virtual void UseAbility4();

	// Auto attack (virtual — ranged characters spawn projectiles, melee overrides swing)
	UFUNCTION(BlueprintCallable, Category = "Combat")
	virtual void FireProjectile();

	// ========== SHOP & INVENTORY ==========

	// Open/close/toggle the shop UI (browsing works anywhere)
	UFUNCTION(BlueprintCallable, Category = "Shop")
	void ToggleShop();

	UFUNCTION(BlueprintCallable, Category = "Shop")
	void OpenShop();

	UFUNCTION(BlueprintCallable, Category = "Shop")
	void CloseShop();

	// Buy item by ID - returns true if successful
	UFUNCTION(BlueprintCallable, Category = "Shop")
	bool BuyItem(int32 ItemID);

	// Sell item from inventory slot (0-5) - returns true if successful
	UFUNCTION(BlueprintCallable, Category = "Shop")
	bool SellItem(int32 SlotIndex);

	// Get effective stat value (base + level + items)
	UFUNCTION(BlueprintCallable, Category = "Stats")
	float GetEffectivePower() const;

	UFUNCTION(BlueprintCallable, Category = "Stats")
	float GetEffectiveAttackSpeed() const;

	UFUNCTION(BlueprintCallable, Category = "Stats")
	float GetEffectiveProtections() const;

	// 1 - clamp(ItemBonusStats.CooldownReduction, 0, 0.40); applied once when a cooldown is set
	float GetCooldownMultiplier() const;

	// Ultimate (ability 4) only: 1 - clamp(ItemBonusStats.CooldownReduction, 0, 0.25).
	// A 60-80 s ult at the full 40% would come back every 36-48 s, so ults get a lower cap.
	float GetUltCooldownMultiplier() const;

	// Item Penetration of the pawn behind a hit (follows projectile -> instigator); 0 if none
	static float GetPenetrationOf(const AActor* DamageCauser);

	// Recalculate all item bonus stats from inventory
	void RecalculateItemBonuses();

	// ========== SMOKE-TEST BOT ==========

	// Scripted, deterministic player driver. Exists only for the headless smoke
	// test (USkylandersSmokeTestSubsystem calls it every frame on player 0) so a
	// run exercises shooting, abilities, damage taken and leveling; a no-op
	// unless the smoke test is running. See SkylandersCharacter_Bot.cpp.
	void DriveAsBot(float DeltaTime);

protected:
	// Bot state (only touched by DriveAsBot)
	float BotElapsed = 0.0f;
	int32 BotPendingRelease = -1;   // ability pressed last tick, released this tick
	bool bBotRetreating = false;
	TArray<FVector> BotPath;        // nav path points toward the current goal
	FVector BotPathGoal = FVector::ZeroVector;
	float BotRepathTimer = 0.0f;
	float BotNextCastTime = 0.0f;   // throttles cast attempts that get refused
	float BotNextForcedLevelTime = 0.0f; // paces the forced level-ups toward the ult window
	// Where the bot wants ground-aimed abilities to land. The camera trace in
	// GetGroundAimPoint follows the mouse; the bot has none (its camera always
	// looks at the ground a step ahead), so it hands the aim point in directly.
	bool bBotHasGroundAim = false;
	FVector BotGroundAimPoint = FVector::ZeroVector;

protected:
	// Base camera framing, set per character in the constructor. Deliberately NOT
	// UPROPERTYs: BP_SkylandersCharacter_CPP serializes its own CameraBoom values,
	// and these must not be silently overridden the same way. ApplyCameraSettings
	// writes the boom from these at BeginPlay.
	float BaseCameraDistance = 360.0f;     // arm length at CameraDistanceScale 1.0
	float BaseCameraPivotHeight = 90.0f;   // pivot above capsule centre (world Z) at CameraHeightScale 1.0

	static constexpr float CameraDefaultPitch = -14.0f;
	static constexpr float CameraMinPitch = -55.0f; // furthest look-down
	static constexpr float CameraMaxPitch = 10.0f;  // furthest look-up

	// Mouse wheel zoom (steps CameraDistanceScale, saved shortly after)
	void CameraZoomIn();
	void CameraZoomOut();
	void NudgeCameraDistance(float Delta);
	FTimerHandle CameraSettingsSaveTimer;

	// Input callbacks
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void Fire(const FInputActionValue& Value);

	// Update cooldowns
	void UpdateCooldowns(float DeltaTime);

	// Debug key handlers
	void Debug_TakeDamage();
	void Debug_Heal();
	void Debug_UseMana();
	void Debug_LevelUp();
	void Debug_AddGold();

	// Cooldown UI update
	void UpdateCooldownUI();
	bool bCooldownWidgetsCached;
	UWidget* CooldownOverlay[4];
	UWidget* CooldownText[4];
	// Font/outline/color are applied once per text widget, not every tick
	bool bCooldownTextStyled[4] = { false, false, false, false };
	// Last whole-second value shown per slot (0 = hidden) so unchanged frames skip SetText
	int32 LastCooldownSeconds[4] = { -1, -1, -1, -1 };
	// Every cooldown was 0 last call: nothing to do until one starts
	bool bCooldownsIdle = false;

	// Cached HUD widget lookups (UpdateHUD runs every frame during regen;
	// avoid re-searching the widget tree each call)
	bool bHUDRefsCached;
	class URichTextBlock* CachedHealthText;
	class UProgressBar* CachedHealthBar;
	class URichTextBlock* CachedManaText;
	class UProgressBar* CachedManaBar;
	UWidget* CachedLevelText;
	class UProgressBar* CachedXPBar;
	UWidget* CachedCoinText;

	// Set by UpdateHUD(), consumed by FlushHUD()
	bool bHUDDirty = false;

	// The HUD Blueprint's own float/double variables ("Current Health", ...),
	// looked up by name once instead of on every write. Null = name not present.
	bool bHUDPropsResolved = false;
	FProperty* HUDValueProps[8] = {};

	// What the last flush wrote; a flush whose displayed values are unchanged
	// (sub-1-HP regen ticks) skips the widget writes entirely.
	struct FHUDSnapshot
	{
		float HP = -1.0f, MaxHP = -1.0f, MP = -1.0f, MaxMP = -1.0f, XPPct = -1.0f;
		int32 Level = -1, Coins = INT32_MIN;
		TArray<int32> Inventory;
	};
	FHUDSnapshot LastHUD;

	// Ability leveling key handlers
	void Debug_LevelAbility1();
	void Debug_LevelAbility2();
	void Debug_LevelAbility3();
	void Debug_LevelAbility4();

	// Debug shop: buy/sell with keys while shop is open
	void Debug_ShopBuy5();
	void Debug_ShopBuy6();
	void Debug_ShopSell();
	int32 DebugShopCursor; // Which item ID to buy next (cycles with key)

	// Ground targeting - traces camera through crosshair to ground plane
	FVector GetGroundAimPoint(float MaxRange = 1500.0f) const;

	// ========== ABILITY AIMING (SMITE-style hold-to-aim) ==========

	// Which abilities cast at a ground point (show the line+circle targeter and
	// fire on key release) vs. cast instantly on press. Set per character.
	bool bAbilityUsesGroundAim[4];

	// Per-ability targeter circle radius (matches the ability's AoE)
	float AbilityAimRadius[4];

	// Per-ability targeter max cast range
	float AbilityAimRange[4];

	// Index of the ability currently being aimed (-1 = none)
	int32 AimingAbilityIndex;

	// Press/release routing for abilities 1-4 (keys 1-4). A ground-aimed
	// ability shows the targeter on press and casts on release; others cast
	// instantly on press.
	void OnAbilityPressed(int32 Index);
	void OnAbilityReleased(int32 Index);
	void AbilityPressed1(); void AbilityReleased1();
	void AbilityPressed2(); void AbilityReleased2();
	void AbilityPressed3(); void AbilityReleased3();
	void AbilityPressed4(); void AbilityReleased4();

	// Dispatch to the correct UseAbilityN()
	void CastAbilityByIndex(int32 Index);

	// True while a ground ability is being aimed (blocks the instant re-cast)
	bool IsAimingAbility() const { return AimingAbilityIndex >= 0; }

	// Right click: drops the targeter without casting (any casting mode)
	void CancelAbilityAim();

	// Left click under Normal casting: casts the ability whose targeter is up.
	// Returns true when the click was used for that, so it is not also a basic attack.
	bool ConfirmAbilityAim();

	// Updates the ground line + circle to the current aim point
	void UpdateAimTargeter();

	// ========== AIM HIGHLIGHT (SMITE-style target outline) ==========

	// The enemy the auto attack would currently hit (highlighted each tick)
	UPROPERTY()
	AActor* CurrentAimTarget;

	// Overlay material applied to the highlighted enemy's mesh
	UPROPERTY()
	UMaterialInterface* HighlightMaterial;

	// Finds the best auto-attack target along the current aim, applies/clears
	// the highlight overlay as it changes
	void UpdateAimHighlight();

	// Returns the enemy an auto attack would hit right now (nullptr if none)
	AActor* FindAutoAttackTarget() const;

	// ========== PER-CHARACTER SETUP (set in subclass constructors) ==========

	// Starting stats applied in BeginPlay (before the level-3 boost)
	float StartingMaxHealth;
	float StartingMaxMana;
	float StartingManaRegen;
	float StartingBasePower;
	float PowerPerLevel;

	// Ability display names (messages, level-up feedback)
	FString AbilityNames[4];

	// Loads meshes/materials that can't be set in the constructor
	// (default: Trigger Happy's gun meshes + indicator materials)
	virtual void LoadCharacterVisuals();

	// True while a channeled ability locks movement/attacks
	// (default: Trigger Happy's machine gun / yamato charge)
	virtual bool IsChanneling() const;

	// ========== SHARED KIT HELPERS ==========
	// Each hits jungle enemies, enemy minions, buff camps, and enemy gods.
	// Returns the number of targets hit.

	// Piercing line: everything within Width of the Start->Dir segment
	int32 DamageEnemiesInLine(const FVector& Start, const FVector& Dir, float Range, float Width, float Damage);

	// Frontal cone: within Range of Origin and in front of Dir (MinDot ~0.3 = wide, 0.7 = narrow).
	// DistanceFalloff scales damage down to (1 - DistanceFalloff) at max range.
	int32 DamageEnemiesInCone(const FVector& Origin, const FVector& Dir, float Range, float MinDot, float Damage, float DistanceFalloff = 0.0f);

	// Sphere around a point
	int32 DamageEnemiesInSphere(const FVector& Center, float Radius, float Damage);

	// Spawns a colored basic-shape mesh actor that self-destroys.
	// MeshPath e.g. "/Engine/BasicShapes/Sphere". Returns the actor (for manual scaling).
	AActor* SpawnColoredMeshVFX(const TCHAR* MeshPath, const FVector& Location, const FRotator& Rotation, const FVector& Scale, const FLinearColor& Color, float Lifespan);

	// A real model fixed to the character for as long as an ability lasts (the
	// machine gun, Spyro's charge horns). Size = world size of its largest
	// dimension. bOnFloor rests its underside on the ground below the capsule.
	// Returns null (and shows nothing) if the model is not in the project.
	UStaticMeshComponent* AttachAbilityProp(const TCHAR* MeshPath, float Size, const FVector& RelativeLocation,
		const FRotator& RelativeRotation, bool bOnFloor);

	void StopMachineGunAnim();

	// The golden machine gun he sets down for ability 3
	UPROPERTY()
	UStaticMeshComponent* MachineGunProp = nullptr;

	// Tick phases, called in order from Tick() (see SkylandersCharacter.cpp)
	void TickRegenAndIncome(float DeltaTime);
	void TickRecall(float DeltaTime);
	void TickRespawnCountdown(float DeltaTime);
	void TickMachineGun(float DeltaTime);
	void TickYamatoCharge(float DeltaTime);
	void TickMovementSpeed();
	void TickFountainHealing(float DeltaTime);

	// Respawn timer
	FTimerHandle RespawnTimerHandle;

	// Player start for respawn
	AActor* GetPlayerStart();

	// ========== AUDIO (assign in Blueprint Class Defaults) ==========

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	USoundBase* AttackSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	USoundBase* AbilitySound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	USoundBase* DeathSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	USoundBase* LevelUpSound;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio")
	USoundBase* ItemBuySound;

	// ========== ANIMATION SEQUENCES (set in Blueprint Class Defaults) ==========

	// Attack animations (played as dynamic montages on "DefaultSlot")
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* AttackLeftAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* AttackRightAnim;

	// Ability animations
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* Ability1Anim; // Golden Super Charge

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* Ability2Anim; // Pot o' Gold (lob)

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* MachineGunStartAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* MachineGunLoopAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* MachineGunEndAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* YamatoAnim; // Ability 4

	// Locomotion loops for characters using the code-driven anim instance
	// (Hex, Tree Rex). Ignored by characters with an authored AnimBP.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* IdleLocomotionAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* RunLocomotionAnim;

	// Played once when the character jumps
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* JumpAnim;

	// Hit reaction
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* HitReactAnim;

	// World time of the last hit react played on a code-driven (simple anim
	// instance) character; throttles flinches to one per ~0.6s
	float LastHitReactTime = -1000.0f;

	// Death
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimSequenceBase* DeathAnim;

	// Helper: play an anim sequence as a dynamic montage overlay
	void PlayAnimOnSlot(UAnimSequenceBase* Anim, float PlayRate = 1.0f, float BlendIn = 0.1f, float BlendOut = 0.1f, FName SlotName = TEXT("DefaultSlot"));
};
