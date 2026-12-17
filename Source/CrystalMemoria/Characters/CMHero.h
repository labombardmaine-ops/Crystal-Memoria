#pragma once

#include "CoreMinimal.h"
#include "Characters/CMCombatCharacter.h"
#include "InputActionValue.h"
#include "Characters/CMAnimClip.h"
#include "Game/CMPup.h"
#include "CMHero.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UProceduralMeshComponent;
struct FCMHeroState;
enum class ECMProjectileKind : uint8;
enum class ECMEquipSlot : uint8;

/**
 * The player: a chunky voxel swordsman. Original design for Crystal Memoria:
 * teal hair, cream tunic, red scarf, and a crystal blade that stores Memory Charge.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMHero : public ACMCombatCharacter
{
	GENERATED_BODY()

public:
	ACMHero();

	// --- Camera (tweak live in the Details panel) ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraPitch = -52.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraYaw = -90.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraDistance = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float CameraFOV = 35.f;

	/** Subtle self-lit brighten so the hero reads against the ground (M_Voxel BodyBrightness param). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	float BodyBrightness = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float TiltShiftFstop = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float TiltShiftSensorWidth = 350.f;

	// --- Movement and combat tuning ---
	UPROPERTY(EditAnywhere, Category = "Combat")
	float WalkSpeed = 520.f;
	UPROPERTY(EditAnywhere, Category = "Combat")
	float SwingDuration = 0.24f;
	UPROPERTY(EditAnywhere, Category = "Combat")
	float SwingReach = 150.f;
	UPROPERTY(EditAnywhere, Category = "Combat")
	float DodgeSpeed = 1250.f;
	UPROPERTY(EditAnywhere, Category = "Combat")
	float DodgeDuration = 0.28f;
	/** Seconds of holding attack to reach each Memory Charge stage (before ChargeSpeed). */
	UPROPERTY(EditAnywhere, Category = "Combat")
	float ChargeStageTime = 0.75f;

	// --- RPG stats ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Level = 1;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 XP = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Gold = 0;
	/** Base attack; the weapon adds to it (see GetAttackPower). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float Attack = 4.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float MaxMP = 30.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float MP = 30.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float ChargeSpeed = 1.f;
	/** All XP ever earned (XP above is progress within the current level). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 TotalXP = 0;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Potions = 3;
	static constexpr int32 MaxPotions = 5;
	/** v0.8.0: arrows in the quiver; stuck arrows can be picked up again. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Arrows = 20;
	static constexpr int32 MaxArrows = 30;
	/** Adds up to N arrows (to the quiver's limit); returns how many were taken. */
	int32 AddArrows(int32 N);
	/** The enemy projectiles would lock on to now (null when lock-on is off or nothing is in range). */
	AActor* GetLockTarget() const { return LockTarget.Get(); }
	/** Blue Herbs restore 40% of MP. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Herbs = 0;
	static constexpr int32 MaxHerbs = 5;
	/** v0.8.0 puppy treats (the puppy wheel's Give Bone and Feed); the puppy's order (Follow 0, Stay 1, Home 2). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Bones = 3;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 PuppyFood = 3;
	static constexpr int32 MaxBones = 9;
	static constexpr int32 MaxPuppyFood = 9;
	int32 PuppyOrder = 0;
	/** v0.8.0 (Matt): the puppy's level, experience and needs; it lives here so it travels and saves with him. */
	FCMPupState PupStats;
	/** v0.8.0 (Matt): which pet is with him (ECMPet); PupStats are always the active pet's, and the
	 *  others' wait here by ECMPet index (the active pet's own entry is stale). */
	int32 ActivePet = 0;
	TArray<FCMPupState> PetStash;
	/** Swaps pets: the active pet's stats go into the stash, the new one's come out, and the pet in
	 *  the world is rebuilt as the new one (it keeps its order and place). */
	void SetActivePet(int32 Pet);
	/** The puppy wheel's gesture: the clip if it exists, else the quick reach (Feed, Give Bone) or nothing. */
	void PupGesture(FName Clip);
	/** Pet from the wheel: the PetaDog kneel if the clip exists, else the quick reach. */
	void PetPuppy(class ACMPuppy* Pup);
	/** v0.8.0 (Matt): the call-the-puppy button (D-pad down by default): back from home, a Stay, or wherever it is. */
	void CallPuppy();
	/** v0.8.0 (Matt): the character window's copy (bPreviewModel) plays a menu clip (Idle for now) instead of
	 *  standing frozen. Called each drawn frame with real time, so it moves while the menu pauses the game. */
	void TickMenuPose(float DeltaRealSeconds, FName Clip = TEXT("Idle"));
	/** Fetch: turns to the spot and throws (ThrowBall's Release event, or a timer). */
	void ThrowBallFor(class ACMPuppy* Pup, const FVector& Spot);
	bool IsThrowingBallFor(const class ACMPuppy* Pup) const { return BallPup.Get() == Pup && BallThrowAt >= 0.f; }
	void CancelBallThrow() { BallPup.Reset(); BallThrowAt = -1.f; }
	FVector HandLocation() const;
	/** Midway between his two hands (v0.8.0: where he holds the puppy in PetaDog). */
	FVector HandsMidpoint() const;
	bool IsPettingPup(const class ACMPuppy* P) const { return P && PettingPup.Get() == P; }
	void TurnToYaw(float InYaw);
	/** Crystal Shards gathered from the meadow's crystal clusters. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 Shards = 0;
	/** The shopkeeper's lantern: 0 not asked yet, 1 bringing him shards, 2 the hero has it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 LanternStage = 0;
	static constexpr int32 ShardsForLantern = 15;
	void AddShards(int32 N);
	bool HasLantern() const { return LanternStage >= 2; }
	/** The item shop's lantern quest when talking to the shopkeeper: adds his lines and hands it over. */
	void LanternTalk(TArray<FText>& Lines);
	/** At 15 shards once the lantern is asked for (stage 1): pay, get the lantern. True if it happened. */
	bool TryLanternTurnIn();
	static constexpr float FireCost = 8.f;
	static constexpr float BowCooldownTime = 0.45f;
	static constexpr float FireCooldownTime = 0.8f;

	// --- Stamina, level-up choices, button bindings, Jumping Boots (v0.6) ---
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float MaxStamina = 40.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float Stamina = 40.f;
	/** Defense points bought with level-up choices (armor and shield add theirs). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 DefenseBonus = 0;
	/** Attribute raises waiting to be chosen (level ups, the ancient statue). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") int32 PendingLevelUps = 0;
	static constexpr float DodgeStamina = 10.f;
	static constexpr float BlockStamina = 5.f;
	static constexpr float SpinStaminaPerStage = 5.f;
	static constexpr float JumpStamina = 3.f;
	/** Spends stamina; false (and nothing spent) if there is not enough. */
	bool UseStamina(float Amount);
	/** Raises one attribute: 0 Attack, 1 Defense, 2 HP, 3 MP, 4 ST. Uses one pending raise. */
	void ApplyLevelChoice(int32 Choice);
	/** Grants one attribute raise outside a level up (the ancient statue). */
	void GrantAttributeRaise() { ++PendingLevelUps; }

	/** Buttons that take a skill or item: Y, X, B and the four D-pad directions. */
	enum EBind : int32 { BindY, BindX, BindB, BindDUp, BindDRight, BindDDown, BindDLeft, NumBinds };
	FName GetBinding(int32 Slot) const { return (Slot >= 0 && Slot < NumBinds) ? Binds[Slot] : NAME_None; }
	/** Button holding an ability, or -1. */
	int32 FindBinding(FName Ability) const;
	/** Puts an ability on a button; whatever was there swaps to the ability's old button. */
	/** Takes whatever is on a button off it. */
	void ClearBinding(int32 Slot) { if (Slot >= 0 && Slot < NumBinds) { Binds[Slot] = NAME_None; } }
	void BindAbility(FName Ability, int32 Slot);
	/** Everything that can go on a button, in menu order: Sword, Bow, Fire, Potion, Boots. */
	static const TArray<FName>& BindableAbilities();
	bool OwnsAbility(FName Ability) const { return Ability != TEXT("Shard") && Ability != TEXT("Lantern") && (Ability != TEXT("Boots") || bHasBoots); }
	static FString BindButtonName(int32 Slot, bool bPad);
	bool HasBoots() const { return bHasBoots; }
	/** Gives the Jumping Boots and puts them on a free D-pad direction. */
	void GiveBoots();
	/** Set during scripted scenes (boss intro, chest): no input, no menus popping up. */
	bool bCutsceneLock = false;
	/** Set when a button is pressed during a scripted scene (the scene may skip ahead). */
	bool bSkipCutscene = false;
	/** The level-up panel waits until this game time (a boss's death scene plays first). */
	float LevelUpHoldUntil = 0.f;
	/** Scripted scenes pull the hero's own camera in: distance multiplier and pitch (0 = none). */
	float CineDistMul = 1.f, CinePitch = 0.f;

	/** HUD view of one ability: whether it can be used now, its cooldown and a count (-1 = none). */
	struct FAbilityStatus
	{
		bool bKnown = false;
		bool bUsable = false;
		float Cooldown = 0.f;   // 0 ready .. 1 just used
		int32 Count = -1;
	};
	/** Abilities: Sword, Bow, Fire, Potion, Dodge. Unknown names report bKnown = false. */
	FAbilityStatus GetAbilityStatus(FName Ability) const;

	// --- Equipment ---
	/** Items owned (ids from CMItems) and the one worn in each slot. */
	const TArray<FName>& GetInventory() const { return Inventory; }
	FName GetEquipped(ECMEquipSlot Slot) const;
	/** Wears an owned item in its slot. */
	bool Equip(FName ItemId);
	/** Base attack plus the weapon's bonus. */
	float GetAttackPower() const;
	/** Armor plus shield; each point cuts incoming damage a little. */
	int32 GetDefense() const;
	/** Shows or hides the shield to match what is worn (the preview copies the player's gear). */
	void RefreshEquipmentLook();
	/** Hero parts write custom depth, which the outline post-process uses to show him behind things. */
	void MarkOutlineParts();
	/** Applies the "Show hero behind objects" option. */
	void ApplyHeroOutline();
	/** v0.7.8: a big creature (the Snapper) hides him: show his silhouette through it even with the
	 *  "Show hero behind objects" option off. Each caller passes its own on/off; any on wins. */
	void SetHiddenByBig(const UObject* By, bool bNowHidden);
	bool IsOutlineShownForTest() const { return bOutlineOn; }
	UPROPERTY(Transient) TObjectPtr<UObject> OutlineMaterial;
	bool bOutlineOn = false;
	TSet<TWeakObjectPtr<const UObject>> HiddenBy;
	/** Turns the tilt-shift depth of field on or off (Options). */
	void ApplyDepthOfField();

	/** A copy shown in the Equipment tab: no input, no movement, no ticking. Set before spawning finishes. */
	bool bPreviewModel = false;

	int32 XPToNextLevel() const;
	void AddXP(int32 Amount);
	void AddGold(int32 Amount) { Gold += Amount; }
	void RestoreMP(float Amount) { MP = FMath::Min(MaxMP, MP + Amount); }

	/** 0..3 charge stages plus fraction toward the next one (for the HUD). */
	float GetChargeProgress() const { return ChargeProgress; }
	bool IsCharging() const { return bAttackHeld && ChargeHeldTime > 0.2f; }
	/** Direction the hero faces (for the minimap arrow). */
	FVector GetFacing() const { return FacingVector(); }
	/** Shakes the camera (0..1 strength) for a while. */
	void AddCameraShake(float Strength, float Duration) { ShakeStrength = FMath::Max(ShakeStrength, Strength); ShakeTime = ShakeDuration = Duration; }

	/** Current camera yaw (the minimap turns with it). */
	float GetCameraYaw() const { return CameraYaw; }

	/** Full heal and move to a location (used on respawn). */
	void Revive(const FVector& Location);
	/** v0.8: turns the hero to face a yaw at once (e.g. arriving through a tunnel). */
	void SetFacingYaw(float Yaw) { BodyYaw = Yaw; if (BodyRoot) { BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); } }

	/** Copy progress to/from the game instance across level travel. */
	void SaveState(FCMHeroState& Out) const;
	void LoadState(const FCMHeroState& In);

	/** Nearest NPC or Memory Crystal in reach, and the HUD prompt for it (empty if none). */
	AActor* GetInteractTarget() const { return InteractTarget.Get(); }
	/** World point the interact prompt floats at (above the target). */
	FVector GetInteractPromptLocation() const;
	/** Footstep sound id for the ground under the hero. */
	FName StepSound() const;
	virtual FName GetHurtSound() const override { return NAME_None; }
	FText GetInteractPrompt() const;

	// --- Developer console commands (also usable via -ExecCmds="...") ---
	/** Teleports to a tile of the current area. */
	UFUNCTION(Exec) void CMGoto(int32 TileX, int32 TileY);
	void TripTestStep();
	/** Interacts with whatever is in reach (or advances the dialogue). */
	UFUNCTION(Exec) void CMInteract();
	UFUNCTION(Exec) void CMGiveXP(int32 Amount);
	/** Uses an ability by name: Bow, Fire, Potion, Sword. Optional yaw turns the hero first. */
	UFUNCTION(Exec) void CMUse(FName Ability, float Yaw = -1000.f);
	/** Repeats CMUse every Interval seconds (for test runs). */
	UFUNCTION(Exec) void CMRepeat(FName Ability, float Interval, float Yaw = -1000.f);
	/** Dev: defeats every enemy within Radius (also F9 in development builds). */
	UFUNCTION(Exec) void CMKillNear(float Radius = 600.f, float Damage = 9999.f);
	/** Dev: CMKillNear after a delay (seconds of game time). */
	UFUNCTION(Exec) void CMKillLater(float Delay, float Radius = 600.f);
	/** Dev: jump now. */
	UFUNCTION(Exec) void CMJump() { if (GetCharacterMovement()) { Jump(); } }
	/** Dev: put an ability on a button (0 Y, 1 X, 2 B, 3-6 D-pad up/right/down/left). */
	UFUNCTION(Exec) void CMBind(FName Ability, int32 Slot) { BindAbility(Ability, Slot); }
	UFUNCTION(Exec) void CMGiveBoots() { GiveBoots(); }
	UFUNCTION(Exec) void CMShards(int32 N) { Shards = N; }
	UFUNCTION(Exec) void CMLantern(int32 Stage) { LanternStage = Stage; SetupLantern(); }
	UFUNCTION(Exec) void CMGold(int32 N) { Gold = N; }
	UFUNCTION(Exec) void CMShop();
	/** Dev: fall on the spot (tests what a death resets). */
	UFUNCTION(Exec) void CMDie();
	UFUNCTION(Exec) void CMNearestCrystal();
	/** Dev: a charged spin attack (stage 1..3). */
	UFUNCTION(Exec) void CMSpin(int32 Stage) { ReleaseCharge(Stage); }
	/** Dev: hold the attack button for a number of seconds (charge pose), then let go. */
	UFUNCTION(Exec) void CMHoldAttack(float Seconds);
	/** Dev: spend every waiting attribute raise on one choice (0 ATK .. 4 ST). */
	UFUNCTION(Exec) void CMLevelChoice(int32 Choice) { while (PendingLevelUps > 0) { ApplyLevelChoice(Choice); } }
	/** Dev: press a bound button (0..6) for a moment. */
	UFUNCTION(Exec) void CMPress(int32 Slot) { OnSlot(Slot, true); OnSlot(Slot, false); }
	/** Test helper: holds the move input (camera-relative) for a number of seconds. */
	UFUNCTION(Exec) void CMWalk(float Right, float Up, float Seconds);
	/** v0.7.9 test helper: walks in a world direction (east, south) for a number of seconds, logging the way. */
	UFUNCTION(Exec) void CMWalkWorld(float East, float South, float Seconds);
	/** Test run for v0.7.1: 1 the lantern flow, 2 the bag rows, 3 walking the big pier. Logs "T071" PASS/FAIL lines. */
	UFUNCTION(Exec) void CMTest071(int32 Which);
	UFUNCTION(Exec) void CMDodge() { OnDodge(FInputActionValue()); }
	/** Dev: play an action pose (1 bow, 2 cast, 3 potion, 4 interact, 5 hurt). */
	UFUNCTION(Exec) void CMAct(int32 Kind, float Seconds = 0.6f) { StartAct((uint8)Kind, Seconds); }
	/** Dev: scales the whole hero and his capsule, e.g. CMHeroScale 0.85. */
	UFUNCTION(Exec) void CMHeroScale(float S) { ApplyHeroScale(S); }
	/** Dev: runs the cm-anim test vectors (Tools/anim/clip_test_vectors.json) through the real loader and evaluator. */
	UFUNCTION(Exec) void CMAnimTest();
	/** Dev: renders Frames frames of a clip at Fps to Saved/AnimPreview/<Rig>/<Clip>/ (View: front, side, back, threequarter). */
	UFUNCTION(Exec) void CMAnimPreview(const FString& Rig, const FString& Clip, int32 Frames = 24, float Fps = 12.f, const FString& View = TEXT("threequarter"));
	/** Dev: 0 turns the clips off (procedural poses only), 1 back on. */
	UFUNCTION(Exec) void CMClips(int32 On) { bClipsEnabled = On != 0; }
	/** Dev: projectile lock-on off (0) or on (1), like the Options toggle (not saved). */
	UFUNCTION(Exec) void CMLockOn(int32 On);
	/** Dev: sets the quiver count. */
	UFUNCTION(Exec) void CMArrows(int32 N) { Arrows = FMath::Clamp(N, 0, MaxArrows); }
	/** Dev: CMAnimPlay <Clip> plays one clip alone on the hero until CMAnimPlay None.
	 *  CMAnimPlay <Rig> <Clip> [base|overlay|face] plays it on that layer over the live game
	 *  (base and overlay once, then back; face loops until CMAnimPlay <Rig> None face). Rig Puppy plays
	 *  it on the puppy. */
	UFUNCTION(Exec) void CMAnimPlay(const FString& A, const FString& B = TEXT(""), const FString& C = TEXT(""));
	/** Clip layers for PlayClip: a base clip once (then back to the state it came from), a masked
	 *  overlay once, or a face clip. */
	enum class EClipLayer : uint8 { Base, Overlay, Face };
	/** Plays a named Hero clip if it exists (built-in or Studio); returns false (and changes nothing) if
	 *  not. Hold: keep the last pose that many seconds after the clip ends (fanfares). Every call is
	 *  logged as "Clip trigger: <Clip> played|absent (<why>)". */
	bool PlayClip(FName Clip, EClipLayer Layer, const TCHAR* Why, float Hold = 0.f);
	bool HasClip(FName Clip) const;
	/** Game hooks with clip-if-present behaviour. */
	void OnPickedUp();
	void OnDoorLocked();
	void OnBossBeaten();
	/** The face parts (Content/Models/HeroFace.cmface.json), children of Head; empty without the skinned body. */
	const TArray<FName>& GetFaceNames() const { return FaceNames; }
	bool IsFacePartShown(FName Part) const;
	/** Dev: checks the Animation Studio clips in cm.Anim.ExchangeDir and copies the valid ones into
	 *  Content/Anim/<Rig>/ (no arguments: all of them); lists anything rejected with the reason. */
	UFUNCTION(Exec) void CMAnimAdopt(const FString& Rig = TEXT(""), const FString& Clip = TEXT(""));
	/** Renders a contact sheet of a clip (8 frames, front and side) to OutJpg; false if busy or no clip. */
	bool StartContactSheet(FName Clip, const FString& OutJpg);
	/** Dev: contact sheets of every Hero clip (or those whose names contain Filter) into Saved/AnimPreview/Sheets. */
	UFUNCTION(Exec) void CMAnimSheetAll(const FString& Filter = TEXT(""));
	TArray<FName> SheetAllQueue;
	bool IsAnimPreviewBusy() const { return PreviewJob.IsSet(); }
	/** Dev: CMAnimSheet Clip renders a contact sheet to <exchange>/_preview/Hero/<Clip>.jpg (or Saved/AnimPreview). */
	UFUNCTION(Exec) void CMAnimSheet(const FString& Clip);
	/** Dev: lists every clip and where it is loaded from (Content/Anim or a Studio override). */
	UFUNCTION(Exec) void CMAnimList();
	/** Dev: writes every animated part's parent and rest transform to Saved/HeroRigParts.json. */
	UFUNCTION(Exec) void CMAnimDumpRig();
	/** The hero's size (v0.8.0: Matt found Hero Test 3 at 1.0 too big). */
	float HeroScale = 0.85f;
	void ApplyHeroScale(float S);
	/** Tuning helper: sets the tilt-shift f-stop and sensor width (mm). */
	UFUNCTION(Exec) void CMTiltShift(float Fstop, float SensorWidth);
	/** Dev: orbit the camera to a yaw (degrees, default view is -90). */
	UFUNCTION(Exec) void CMCameraYaw(float Yaw) { CameraYaw = Yaw; }
	UFUNCTION(Exec) void CMCameraPitch(float Pitch, float Distance = 0.f) { CameraPitch = Pitch; if (Distance > 0.f) { CameraDistance = Distance; } }
	/** Dev: toggle the zoomed-out view. */
	UFUNCTION(Exec) void CMZoomOut() { ZoomLevel = 0; }
	/** Dev: 0 zoomed out, 1 normal, 2 close (looking out toward the horizon). */
	UFUNCTION(Exec) void CMZoom(int32 NewZoom) { ZoomLevel = FMath::Clamp(NewZoom, 0, 2); }
	/** Dev: set the hour of the day (0..24). */
	UFUNCTION(Exec) void CMHour(float Hour);

	virtual ECMHitResult ReceiveHit(const FCMHit& Hit) override;
	/** True while the shield is raised (block held, a shield worn, not swinging or dodging). */
	bool IsBlocking() const;
	bool IsDrowning() const { return DrownTime >= 0.f; }
	/** Slows walking to Mul of normal speed for a while (spores). */
	void ApplySlow(float Mul, float Seconds) { SlowMul = Mul; SlowUntil = GetWorld()->GetTimeSeconds() + Seconds; }
	/** True if the last hit taken landed on the raised shield. */
	bool WasLastHitBlocked() const { return bLastHitBlocked; }
	/** Dev: hold the shield up for a few seconds. */
	UFUNCTION(Exec) void CMBlock(float Seconds = 3.f);
	/** Adds an item to the bag (and wears it if its slot is empty). Returns false if unknown or owned. */
	bool AddItem(FName ItemId, bool bEquip = true);
	bool HasItem(FName ItemId) const { return Inventory.Contains(ItemId); }
	/** Dev: gives (and equips) an item, e.g. CMGiveItem WoodenShield. */
	UFUNCTION(Exec) void CMGiveItem(FName ItemId);
	/** Dev: spawns an enemy (Slime, Capling, ...) in front of the hero. */
	UFUNCTION(Exec) void CMSpawn(FName Type, float Distance = 300.f);

protected:
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void BuildBody() override;
	virtual void Die(const FCMHit& Hit) override;
	virtual void Landed(const FHitResult& Hit) override;

private:
	void CreateInput();
	void OnMoveUp(const FInputActionValue& V) { InputUp = V.Get<float>(); }
	void OnMoveRight(const FInputActionValue& V) { InputRight = V.Get<float>(); }
	void OnMoveUpDone(const FInputActionValue& V) { InputUp = 0.f; }
	void OnMoveRightDone(const FInputActionValue& V) { InputRight = 0.f; }
	void OnAttackPressed(const FInputActionValue& V);
	void OnAttackReleased(const FInputActionValue& V);
	void OnDodge(const FInputActionValue& V);
	void OnBow(const FInputActionValue& V);
	void OnFireSpell(const FInputActionValue& V);
	void OnPotion(const FInputActionValue& V);
	void OnHerb(const FInputActionValue& V);
	void SetupLantern();
	void TickLantern(float Dt);
	UPROPERTY(Transient) TObjectPtr<USceneComponent> LanternPivot;
	UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> LanternMesh;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> LanternLight;
	FVector2D LanternSwing = FVector2D::ZeroVector, LanternSwingV = FVector2D::ZeroVector;
	FVector LanternPrevVel = FVector::ZeroVector;
	float LanternGlow = 0.f, LanternTime = 0.f;
	/** Gamepad A: interact with what's in reach (talk, open, read...) or advance a dialogue. */
	void OnContext(const FInputActionValue& V);
	bool CanAct() const;
	void SpawnProjectile(ECMProjectileKind Kind);
	void OnZoom(const FInputActionValue& V);
	void OnJumpPressed(const FInputActionValue& V);
	void OnLookYaw(const FInputActionValue& V) { LookYawInput = V.Get<float>(); }
	void OnLookYawDone(const FInputActionValue& V) { LookYawInput = 0.f; }
	void OnLookPitch(const FInputActionValue& V) { LookPitchInput = V.Get<float>(); }
	void OnLookPitchDone(const FInputActionValue& V) { LookPitchInput = 0.f; }
	void OnOrbitHold(const FInputActionValue& V) { bOrbitHeld = true; }
	void OnOrbitRelease(const FInputActionValue& V) { bOrbitHeld = false; }
	void OnMouseX(const FInputActionValue& V) { if (bOrbitHeld) { MouseOrbitDelta += V.Get<float>(); } }
	/** R3 / V: normal, then close, then zoomed out, then back to normal. */
	void OnZoomToggle(const FInputActionValue& V) { ZoomLevel = ZoomLevel == 1 ? 2 : (ZoomLevel == 2 ? 0 : 1); }
public:
	/** v0.7.8 (Matt): L3 / R toggles running (faster than the full-stick pace). It clears itself when the
	 *  stick rests, he is hit, a scene, dialogue, menu or boss card comes up; lock-on strafes at the usual pace. */
	void OnRunToggle(const FInputActionValue& V);
	bool IsRunning() const { return bRunToggle; }
	float RunSpeedNow() const;
private:
	bool bRunToggle = false;
	float RunIdle = 0.f, RunLastHealth = -1.f;
	double RunLastReal = 0.0;
	void TickRun(float DeltaSeconds);
	void OnDevKill(const FInputActionValue& V) { CMKillNear(600.f); }
	/** Turns screen-relative stick input into a world direction for the current camera yaw. */
	FVector CameraRelative(float Right, float Up) const;
	void OnInteract(const FInputActionValue& V);
	AActor* FindInteractTarget() const;

	void StartSwing();
	void ApplySwingHits();
	void ReleaseCharge(int32 Stage);
	void Animate(float DeltaSeconds, float Speed);
	FVector FacingVector() const;
	void HitStop(float RealSeconds);

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraArm;
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> InputContext;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveUpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MoveRightAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> AttackAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DodgeAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BowAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> FireAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> PotionAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ContextAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SlotActions[NumBinds];
	FName Binds[NumBinds];
	bool bHasBoots = false;
	float LevelUpCalm = 0.f;
	bool EnemyNear(float Radius) const;
	float StaminaRegenDelay = 0.f;
	void OnSlot(int32 Slot, bool bPressed);
	void SetDefaultBinds();
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookYawAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> LookPitchAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> OrbitHoldAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> MouseXAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomToggleAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> RunAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> DevKillAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> InteractAction;
	TWeakObjectPtr<AActor> InteractTarget;

	/** v0.7 skinned, rounded body (see UCMSkelBody). */
	UPROPERTY(Transient) TObjectPtr<class UCMSkelBody> SkelBody;
	void SetupSkelBody();

	/** v0.7 follow-through layer: damped springs for the torso and head, so the body leans into
	 *  speed and turns, twists with each step and swing, and the head steadies and lags. */
	struct FCMSpring
	{
		float X = 0.f, V = 0.f;
		float Step(float Target, float Dt, float Freq, float Damp)
		{
			// Small substeps keep the stiff springs stable on slow frames (v0.7.5: a boss fight at
			// low frame rate could blow up the torso spring), and a bad value never sticks.
			const float W = 2.f * PI * Freq;
			const int32 N = FMath::Clamp(FMath::CeilToInt(Dt * 240.f), 1, 16);
			const float H = Dt / N;
			for (int32 I = 0; I < N; ++I)
			{
				V += (W * W * (Target - X) - 2.f * Damp * W * V) * H;
				X += V * H;
			}
			if (!FMath::IsFinite(X) || !FMath::IsFinite(V) || FMath::Abs(X) > 720.f) { X = FMath::IsFinite(Target) ? Target : 0.f; V = 0.f; }
			return X;
		}
	};
	FCMSpring SpTorsoPitch, SpTorsoRoll, SpTorsoYaw, SpHeadPitch, SpHeadYaw, SpHeadRoll;
	FVector PrevVelocity = FVector::ZeroVector;
	float PrevBodyYaw = 0.f;
	float IdleLookTime = 0.f, IdleLookYaw = 0.f, IdleLookNext = 4.f;
	void AnimateFollowThrough(float DeltaSeconds, float Moving, float Phase);
public:
	UFUNCTION(Exec) void CMSkelHero(int32 On);
	/** Dev: hold the camera on the nearest actor whose class name contains Type, at Yaw degrees
	 *  round from its face (0 = straight at its front, + = its left), Pitch and Distance. "None" stops. */
	UFUNCTION(Exec) void CMWatch(FName Type, float Yaw = 40.f, float Pitch = -15.f, float Distance = 900.f);
	TWeakObjectPtr<AActor> WatchActor;
	float WatchYaw = 0.f, WatchPitch = 0.f, WatchDistance = 0.f;
protected:
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Head;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Torso;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ArmL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ArmR;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> LegL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> LegR;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShinL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShinR;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ForearmL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ForearmR;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Sword;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShieldPart;
	/** v0.7.5 (Hero Test 3): wrists and ankles. They drive the HandL/R and FootL/R bones. */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HandL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HandR;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> FootL;
	UPROPERTY(Transient) TObjectPtr<USceneComponent> FootR;
	USceneComponent* AddJoint(FName Name, USceneComponent* Parent, const FVector& OffsetCm);
	/** Where the torso pivot (the hips) rests, in BodyRoot space (cm). */
	FVector TorsoRest = FVector::ZeroVector;
	/** One-shot actions blended over the arms and body: 1 bow, 2 cast, 3 potion, 4 interact, 5 hurt. */
	enum : uint8 { ActBow = 1, ActCast = 2, ActPotion = 3, ActInteract = 4, ActHurt = 5 };
	uint8 ActKind = 0;
	float ActTime = -1.f, ActDuration = 0.f;
	FVector HurtFrom = FVector::ForwardVector;
	void StartAct(uint8 Kind, float Duration);
	/** 0..1 weight of the current action: quick in, held, eased out. */
	float ActWeight() const;
	void AnimateDeath(float DeltaSeconds);
	void PoseRoll(float DeltaSeconds);

	// v0.8.0: cm-anim clips (Content/Anim/Hero) over the procedural poses.
	CMAnim::FLayer AnimBase;   // idle / walk / run, whole body
	CMAnim::FLayer AnimOver;   // charge-up and other upper-body clips, by their mask
	CMAnim::FLayer AnimPreviewLayer;
	TMap<FName, TWeakObjectPtr<USceneComponent>> AnimBones;
	TMap<FName, FVector> AnimRestLoc;
	TMap<FName, FVector> AnimRestScale;
	TMap<FName, FRotator> AnimRestRot;
	bool bAnimPreview = false;
	bool bClipsEnabled = true;
	void BindAnimBones();
	void ApplyClips(float DeltaSeconds, float Speed);
	void ApplyClipPose(const TMap<FName, CMAnim::FBonePose>& Pose);
	void OnClipEvent(FName Event);
	void UpdateClipShows(const TMap<FName, CMAnim::FBonePose>& Pose);
	/** Parts whose visibility a playing clip's show channel set this frame. */
	TSet<FName> ClipShown;
	float AnimLastActTime = -1.f, AnimLastSwingTime = -1.f, AnimLastDodgeTime = -1.f;
	/** True while the BowShot clip drives the shot (its Release event fires the arrow). */
	bool BowClipActive() const;
	// CMAnimPreview: a frame sequence of one clip rendered to Saved/AnimPreview.
	struct FAnimPreviewJob
	{
		FName Clip; int32 Frames = 24; float Fps = 12.f; FString View; int32 Frame = 0; int32 Phase = 0; FString Dir;
		// Contact sheet (the Hero Animation Stage): 8 times x front/side, composed into one jpg.
		bool bSheet = false; FString OutJpg; float Dur = 1.f; bool bLoop = true; FString Source;
		TArray<TArray<FColor>> Shots;
	};
	float SheetTime(const FAnimPreviewJob& J, int32 Index) const;
	void ComposeContactSheet(const FAnimPreviewJob& J);
	// The Hero Animation Stage drives the preview layer directly.
	friend class ACMAnimStage;
	float AnimPreviewRate = 1.f;
	bool bAnimPreviewPaused = false;
	TOptional<FAnimPreviewJob> PreviewJob;
	UPROPERTY(Transient) TObjectPtr<class USceneCaptureComponent2D> PreviewCapture;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> PreviewTarget;
	void TickAnimPreview();
	void EnsurePreviewCapture();
	static FRotator ComposeRest(const FRotator& Rest, const FRotator& Clip);
	bool bClipFootsteps = false;

	// v0.8.0 face rig: parts over the carved face, shown/moved by clips, with an automatic blink.
	struct FFacePart { FName Name; TWeakObjectPtr<UProceduralMeshComponent> Comp; bool bRestShown = false; };
	TArray<FFacePart> FaceParts;
	/** v0.7.8 fringe locks (Content/Models/HeroBangs.json): bones of their own under Head, with an
	 *  always-on BangsSway layer under every other clip. */
	void BuildBangs();
	TArray<FName> BangNames;
	UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> BangParts;
	CMAnim::FLayer AnimBangs;
	TArray<FName> FaceNames;
	void BuildFace();
	void ResetFaceToRest();
	void ApplyFaceVisibility(const TMap<FName, CMAnim::FBonePose>& Pose);
	bool ClipKeysEyes(const CMAnim::FLayer& L) const;
	float NextBlink = 4.f, BlinkLeft = 0.f;
	bool bFaceOn = false;

	// v0.8.0 clip layers: a face layer over base and overlay, and requested ("once") clips.
	CMAnim::FLayer AnimFace;
	FName OnceBase; float OnceBaseHold = 0.f; bool bOnceBaseStarted = false; bool bOnceCancelOnMove = true;
	FName ReqOver; bool bReqOverStarted = false;
	FName ReqFace; bool bReqFaceLoop = false; bool bReqFaceStarted = false;
	float IdleClock = 0.f, NextFidget = 10.f;
	FName LastFidget;
	TMap<TWeakObjectPtr<AActor>, double> WaveCooldown;
	double NextWaveAllowed = 0.0, NextWaveScan = 0.0, NextPickUpClip = 0.0;
	bool bWasInDialogue = false;
	float PrevHealthForPup = -1.f;
	int32 LevelSeen = -1;
	bool bDeathClip = false, bDodgeClip = false;
	bool bActClip = false;
	// Root motion (v0.8.0): a once clip on the base that moves or turns _root on x/y/yaw moves and
	// turns him for real (swept, stopped by walls and ledges), so he ends where the clip ends.
	FName RootMotionClip;
	FVector RootMotionPrev = FVector::ZeroVector; // clip root x, y, yaw last frame
	float RootMotionPrevT = 0.f;
	bool bClipRootXY = false;
	TSet<FName> RootMotionNames;
	bool bOnceNoCancel = false; // moving doesn't end it (slipping, getting up, a chest under a cutscene)
	void TickRootMotion(const CMAnim::FClip* C, float Time);
	FVector DodgeStartLoc = FVector::ZeroVector;
	TArray<FName> UpperBodyNames;
	// Chests opened by a clip: the lid opens on its LidOpen event, the boss chest turns on ChestSpin.
	TWeakObjectPtr<class ACMChest> PendingChest;
	// Slipping on slippery ground (slime puddles): 0 no, 1 slipping and sitting, 2 getting up.
	int32 SlipStage = 0;
	double NextSlipAllowed = 0.0;
	TArray<TWeakObjectPtr<class UCMSlipperyComponent>> InsideSlippery;
	void TickSlip(float DeltaSeconds, float Speed);
	// Falling asleep (after cm.Sleep.After s of standing idle; FallAsleep, then Sleeping until any input)
	// and petting the puppy with the PetaDog clip. Each only when its clip exists.
	int32 SleepStage = 0;          // 0 awake, 1 dozing off (the intro clips), 2 Sleeping
	/** v0.8.0: the dozing-off clips that exist, played in turn (cm.Sleep.Intro), and which one is on. */
	TArray<FName> SleepIntro;
	int32 SleepIntroIdx = 0;
	float SleepClock = 0.f;
	bool bSleepAbsentLogged = false;
	void TickSleep(float DeltaSeconds, float Speed, bool bInput, bool bActing, bool bDialogue);
	TWeakObjectPtr<class ACMPuppy> PettingPup;
	TWeakObjectPtr<class ACMPuppy> BallPup;
	float BallThrowAt = -1.f;   // seconds left until the fallback release (-1: none); waits for the Release event when the clip has one
	bool bBallWaitsForEvent = false;
	void TickBallThrow(float DeltaSeconds);
	float BubbleLife = 1.2f;
	FVector FaceFront() const;     // just in front of his nose, in the world
	void SleepZ();
	void NoseBubble(bool bPop);
public:
	bool IsAsleep() const { return SleepStage > 0; }
	/** Getting up from sleep (the WakeUp clip). */
	bool IsWaking() const { return SleepStage == 3; }
	float WakeClock = 0.f;
	/** The procedural joints' own eased angles (see AnimateBody). */
	FRotator ProcHandL = FRotator::ZeroRotator, ProcHandR = FRotator::ZeroRotator, ProcFootL = FRotator::ZeroRotator, ProcFootR = FRotator::ZeroRotator;
	FRotator ProcArmR = FRotator::ZeroRotator, ProcForearmL = FRotator::ZeroRotator, ProcForearmR = FRotator::ZeroRotator, ProcSword = FRotator::ZeroRotator;
	FRotator ProcLegL = FRotator::ZeroRotator, ProcLegR = FRotator::ZeroRotator, ProcShinL = FRotator::ZeroRotator, ProcShinR = FRotator::ZeroRotator;
	/** Tests: the body's pitch and roll relative to upright (0, 0 when standing). */
	FRotator BodyTiltForTest() const;
	void StandUpright();
	/** Room to lie down here: a level, dry patch about 2 m by 1 m behind him with nothing in it. Why says what is in the way. */
	bool CanNapHere(FString* Why = nullptr) const;
	FString LastNapBlock;
	/** A button while he naps (attack, roll, interact, a tool, a hit): he wakes instead. True if he was asleep. */
	bool NudgeAwake(const TCHAR* Why);
	bool bNudgeWake = false;
	/** Seconds in the sleeping loop (0 when awake or dozing off). */
	float AsleepFor() const { return SleepStage == 2 ? SleepingTime : 0.f; }
	float SleepingTime = 0.f;
	bool IsInDialogue() const; // public for the puppy (v0.8.0 swims)
	int32 SleepStageForTest() const { return SleepStage; }
	/** Pets the puppy: with the PetaDog clip he kneels to it at the clip's reach; false when there is no clip. */
	bool PetWithClip(class ACMPuppy* Pup);
	bool IsSlipping() const { return SlipStage > 0; }
	/** Starts a slip now (tests and CMSlip); false without the Slip clip or when he can't. */
	UFUNCTION(Exec) void CMSlip();
protected:
	bool TryStartSlip(const TCHAR* Why);
	bool NearEnemy(float Range) const;
	void TickClipTriggers(float DeltaSeconds, float Speed);
	bool OnceBlocksLoco() const;
	FName ActClipName() const;
	void OnDialogueChoice(int32 Choice);
	FVector SwordInHandLoc() const;

	// v0.8.0: the bow, drawn in the left hand only while shooting, with a real string and a
	// nocked arrow; the shot leaves from the bow on release.
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BowPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BowStringA;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BowStringB;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> NockArrow;
	bool bArrowPending = false;
	float BowSnapTime = -1.f;
	float BowShownTime = -1.f;
	FVector BowStringPull = FVector::ZeroVector;
	void BuildBow();
	void TickBow(float DeltaSeconds);
	void ReleaseArrow();
	// Lock-on: the nearest enemy in a wide cone ahead.
	TWeakObjectPtr<AActor> LockTarget;
	AActor* FindLockTarget() const;
	FVector AimDirection(const FVector& From, AActor*& OutTarget) const;
	void FaceLockTarget();
	float LockTurnTime = -1.f;
	float LockTurnYaw = 0.f;
	bool bRollPosed = false;
	/** The spin attack's blade swoosh: a see-through ribbon of light that follows the blade round. */
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Swoosh;
	UPROPERTY() TObjectPtr<UMaterialInterface> SwooshBase;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SwooshMat;
	float SwooshFade = -1.f;
	float SwooshHead = 0.f, SwooshArc = 0.f;
	void DrawSwoosh(float HeadYaw, float Arc, float Radius, float Alpha);
	void UpdateSwoosh(float DeltaSeconds);
	/** Leather scabbard worn diagonally across the back, hilt over the right shoulder. */
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Scabbard;
	/** Sword sits in the scabbard after a few idle seconds; attacking draws it instantly. */
	bool bSwordSheathed = true;
	float SwordIdleTime = 0.f;
	/** >= 0 while the reach-back-to-sheathe motion plays. */
	float SheatheAnim = -1.f;
	void SetSwordSheathed(bool bSheathed);
	static FCMVoxelGrid MakeWeaponGrid(const struct FCMItemDef* Def);
	static FCMVoxelGrid MakeTorsoGrid(int32 ArmorLook);
	static FCMVoxelGrid MakeScabbardGrid(int32 BladeLength);
	static FCMVoxelGrid MakeShieldGrid(int32 Look);
	void RebuildPart(UProceduralMeshComponent* Part, const FCMVoxelGrid& Grid, UMaterialInterface* Mat);
	float DefaultSwingReach = -1.f, DefaultSwingDuration = -1.f;
	const struct FCMItemDef* BuiltWeapon = nullptr;
	int32 BuiltShieldLook = -1;
	int32 BuiltArmorLook = -1;
	bool bGearBuilt = false;
	UPROPERTY(Transient) TObjectPtr<UInputAction> BlockAction;
	void OnBlockPressed(const FInputActionValue& V);
	void OnBlockReleased(const FInputActionValue& V);
	bool bBlockHeld = false;
	/** v0.7.8: L1 / left bumper, Left Alt or the second mouse thumb button: with lock-on set to
	 * Hold, shots lock on only while this is held. */
	UPROPERTY(Transient) TObjectPtr<UInputAction> LockHoldAction;
public:
	bool bLockHeld = false;
protected:
	float BlockPose = 0.f, BlockFlash = 0.f;
	bool bLastHitBlocked = false;
	float SlowMul = 1.f, SlowUntil = -1.f;

	// --- Water ---
	/** Swimming ability: until it is found, deep water drowns (and so bounds the world). */
	UPROPERTY(EditAnywhere, Category = "Water")
	bool bHasSwim = false;
	/** >= 0 while sinking in deep water. */
	float DrownTime = -1.f;
	/** Seconds spent floundering in deep water (-1 when not); at FlounderGrace the hero goes under. */
	float FlounderTime = -1.f;
	float FlounderSafeTime = 0.f;
	float NextFlounderFX = 0.f;
	static constexpr float FlounderGrace = 1.8f;
	/** Where to put the hero back after drowning: the last solid ground stood on. */
	FVector LastSafeLocation = FVector::ZeroVector;
	bool bHasSafeLocation = false;
	float NextHeartbeat = 0.f;
	bool bWasInShallows = false;
	float NextSplash = 0.f;
	/** Splashes, ripples and slower wading in shallow water; sinking in deep water. Returns true while drowning. */
	bool UpdateWater(float DeltaSeconds);
	void WaterSplash(const FVector& At, int32 Count, float Speed);
	TArray<FName> Inventory;
	FName Equipped[3];
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> SwordMaterial;

	float InputUp = 0.f;
	float InputRight = 0.f;
	FVector LastMoveDir = FVector(0, 1, 0);

	bool bAttackHeld = false;
	float ChargeHeldTime = 0.f;
	float ChargeProgress = 0.f;
	float SwingTime = -1.f;
	/** Charged spin attack: time since it started (-1 when not spinning). */
	float SpinTime = -1.f;
	int32 SpinStage = 1;
	float SpinStartYaw = 0.f;
	static constexpr float SpinDuration = 0.34f;
	TSet<TWeakObjectPtr<AActor>> SpinVictims;
	float ChargeMoteAcc = 0.f, ChargeRingAcc = 0.f;
	float SpinRadius() const;
	void UpdateSpin(float DeltaSeconds);
	void ChargeBurst();
	void ChargeMotes(float DeltaSeconds);
	bool bSwingHitApplied = false;
	int32 SwingSide = 1;
	TSet<TWeakObjectPtr<AActor>> SwingVictims;

	float DodgeTime = -1.f;
	float DodgeCooldown = 0.f;
	FVector DodgeDir = FVector::ZeroVector;

	float LookYawInput = 0.f;
	float LookPitchInput = 0.f;
	float MouseOrbitDelta = 0.f;
	bool bOrbitHeld = false;
	int32 ZoomLevel = 1;
	float PitchOffset = 0.f;
	float CurPitch = -44.f, CurFOV = 35.f;
	/** v0.7.8 camera collision: the zoom's arm length, and how far the camera may be right now. */
	float ZoomArmLen = -1.f, CollideArmLen = -1.f, CamLift = 0.f;
	/** Pulls the camera in front of walls, cliffs and buildings between it and the hero. */
	void UpdateCameraCollision(float DeltaSeconds);
public:
	/** For tests: how much the camera is pulled in (1 = not at all). */
	float GetCameraLift() const { return CamLift; }
	float GetCameraPullIn() const { return ZoomArmLen > 0.f && CollideArmLen > 0.f ? FMath::Min(1.f, CollideArmLen / ZoomArmLen) : 1.f; }
protected:
	float LandSquash = 0.f;
	float FallSpeed = 0.f;
	float LastStepSign = 0.f;
	float ShakeStrength = 0.f, ShakeTime = 0.f, ShakeDuration = 1.f;

	float BowCooldown = 0.f;
	float FireCooldown = 0.f;

	float WalkPhase = 0.f;
	float MPRegenDelay = 0.f;
};
