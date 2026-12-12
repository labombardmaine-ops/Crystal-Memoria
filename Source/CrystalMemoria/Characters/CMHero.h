#pragma once

#include "CoreMinimal.h"
#include "Characters/CMCombatCharacter.h"
#include "InputActionValue.h"
#include "CMHero.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UProceduralMeshComponent;
struct FCMHeroState;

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
	float TiltShiftSensorWidth = 120.f;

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
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float Attack = 6.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float MaxMP = 30.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float MP = 30.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stats") float ChargeSpeed = 1.f;

	int32 XPToNextLevel() const;
	void AddXP(int32 Amount);
	void AddGold(int32 Amount) { Gold += Amount; }
	void RestoreMP(float Amount) { MP = FMath::Min(MaxMP, MP + Amount); }

	/** 0..3 charge stages plus fraction toward the next one (for the HUD). */
	float GetChargeProgress() const { return ChargeProgress; }
	bool IsCharging() const { return bAttackHeld && ChargeHeldTime > 0.2f; }

	/** Full heal and move to a location (used on respawn). */
	void Revive(const FVector& Location);

	/** Copy progress to/from the game instance across level travel. */
	void SaveState(FCMHeroState& Out) const;
	void LoadState(const FCMHeroState& In);

	/** Nearest NPC or Memory Crystal in reach, and the HUD prompt for it (empty if none). */
	AActor* GetInteractTarget() const { return InteractTarget.Get(); }
	FText GetInteractPrompt() const;

	// --- Developer console commands (also usable via -ExecCmds="...") ---
	/** Teleports to a tile of the current area. */
	UFUNCTION(Exec) void CMGoto(int32 TileX, int32 TileY);
	/** Interacts with whatever is in reach (or advances the dialogue). */
	UFUNCTION(Exec) void CMInteract();
	UFUNCTION(Exec) void CMGiveXP(int32 Amount);

	virtual ECMHitResult ReceiveHit(const FCMHit& Hit) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void BuildBody() override;
	virtual void Die(const FCMHit& Hit) override;

private:
	void CreateInput();
	void OnMoveUp(const FInputActionValue& V) { InputUp = V.Get<float>(); }
	void OnMoveRight(const FInputActionValue& V) { InputRight = V.Get<float>(); }
	void OnMoveUpDone(const FInputActionValue& V) { InputUp = 0.f; }
	void OnMoveRightDone(const FInputActionValue& V) { InputRight = 0.f; }
	void OnAttackPressed(const FInputActionValue& V);
	void OnAttackReleased(const FInputActionValue& V);
	void OnDodge(const FInputActionValue& V);
	void OnHealSpell(const FInputActionValue& V);
	void OnZoom(const FInputActionValue& V);
	void OnInteract(const FInputActionValue& V);
	bool IsInDialogue() const;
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
	UPROPERTY(Transient) TObjectPtr<UInputAction> HealAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ZoomAction;
	UPROPERTY(Transient) TObjectPtr<UInputAction> InteractAction;
	TWeakObjectPtr<AActor> InteractTarget;

	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Head;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Torso;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ArmL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ArmR;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> LegL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> LegR;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Sword;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ScarfTail;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> SwordMaterial;

	float InputUp = 0.f;
	float InputRight = 0.f;
	FVector LastMoveDir = FVector(0, 1, 0);

	bool bAttackHeld = false;
	float ChargeHeldTime = 0.f;
	float ChargeProgress = 0.f;
	float SwingTime = -1.f;
	bool bSwingHitApplied = false;
	int32 SwingSide = 1;
	TSet<TWeakObjectPtr<AActor>> SwingVictims;

	float DodgeTime = -1.f;
	float DodgeCooldown = 0.f;
	FVector DodgeDir = FVector::ZeroVector;

	float WalkPhase = 0.f;
	float MPRegenDelay = 0.f;
};
