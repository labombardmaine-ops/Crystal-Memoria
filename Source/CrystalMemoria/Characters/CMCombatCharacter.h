#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Voxel/CMVoxelTypes.h"
#include "CMCombatCharacter.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;

/** One hit delivered by an attack. */
USTRUCT(BlueprintType)
struct FCMHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite) float Damage = 1.f;
	UPROPERTY(BlueprintReadWrite) TObjectPtr<AActor> Source = nullptr;
	/** Direction the hit travels (from attacker toward victim). */
	UPROPERTY(BlueprintReadWrite) FVector Direction = FVector::ForwardVector;
	UPROPERTY(BlueprintReadWrite) float Knockback = 400.f;
	/** 0 for a normal swing, 1-3 for Memory Charge waves. */
	UPROPERTY(BlueprintReadWrite) int32 ChargeLevel = 0;
	/** Fire spell damage (the Crystal Snapper's moss takes extra). */
	UPROPERTY(BlueprintReadWrite) bool bFire = false;
	/** A heavy blow (a goring boar, a slam): a raised shield still gets pushed back a little. */
	UPROPERTY(BlueprintReadWrite) bool bHeavy = false;
};

UENUM()
enum class ECMHitResult : uint8 { Ignored, Blocked, Damaged, Killed };

/**
 * Base for the hero and enemies: health, hit reactions and a body built from
 * voxel parts (procedural meshes) that are animated in code.
 */
UCLASS(Abstract)
class CRYSTALMEMORIA_API ACMCombatCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ACMCombatCharacter();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	float MaxHealth = 20.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Combat")
	float Health = 20.f;

	/** Invulnerability after being hit (seconds). */
	UPROPERTY(EditAnywhere, Category = "Combat")
	float HitInvulnerability = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Voxel")
	float BodyVoxelSize = 7.5f;

	/** Multiplies a voxel size read from the model file (.cmvox / .cmmodel.json), so a scaled-up
	 *  character (the 3x Snapper) keeps its scale when the model names its own density. */
	float ModelVoxelScale = 1.f;

	virtual ECMHitResult ReceiveHit(const FCMHit& Hit);

	bool IsDead() const { return bDead; }
	bool IsInvulnerable() const;
	float GetHealthFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
	void Heal(float Amount);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Subclasses create their parts here (called from BeginPlay). */
	virtual void BuildBody() {}
	/** Return false to block the hit (shields, invulnerable phases). */
	virtual bool CanBeHurtBy(const FCMHit& Hit) const { return true; }
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const { return Damage; }
	virtual void OnHurt(const FCMHit& Hit) {}
	/** Sound played where this character is hurt (none: it plays its own). */
	virtual FName GetHurtSound() const { return TEXT("Hit"); }
	virtual void OnBlocked(const FCMHit& Hit);
	virtual void Die(const FCMHit& Hit);

	/**
	 * Adds a voxel part. Pivot is the voxel coordinate (can be fractional) that sits at the
	 * component origin, so rotating the part rotates about that point.
	 */
	UProceduralMeshComponent* AddPart(FName Name, const FCMVoxelGrid& Grid, const FVector& Pivot,
		USceneComponent* Parent, const FVector& LocalOffsetVoxels);

	/**
	 * Builds the body from a voxelized model file, Content/Models/<Name>.cmvox (made by
	 * Tools/voxelize_model.py). Every part becomes a voxel part with its parent and pivot from the
	 * file; parts marked glow get GlowMaterial. Returns the parts by name (empty if it failed).
	 */
	TMap<FName, UProceduralMeshComponent*> LoadVoxelModel(const FString& Name, UMaterialInterface* GlowMaterial = nullptr);

	/**
	 * Hides the body and throws every voxel of it into the voxel FX pool.
	 * Away: point the burst flies away from (the hero). Radial bursts fly out in every direction.
	 * GlowColor: palette index whose voxels become glowing shards that fly highest and fade last.
	 */
	void BurstIntoVoxels(const FVector& Away, int32 MaxVoxels, bool bRadial, float Power, float LifeScale, uint8 GlowColor = 0);

	/** Ground point under the capsule, for dust. */
	FVector FeetLocation() const;

	/** Flash all parts (0..1 strength), decays over time. */
	void Flash(float Strength = 1.f, FLinearColor Color = FLinearColor::White);

	/** Rotates BodyRoot toward a yaw, snapping to 8 directions if requested. */
	void FaceYaw(float TargetYaw, float DeltaSeconds, float DegreesPerSecond, bool bSnap8);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Voxel")
	TObjectPtr<USceneComponent> BodyRoot;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> Parts;
	/** Voxel grids and pivots of each part, kept for death bursts. */
	TArray<FCMVoxelGrid> PartGrids;
	TArray<FVector> PartPivots;
	/** Palette indices that burst as glowing crystal shards (from glowing model parts). */
	TSet<uint8> GlowColors;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BodyMaterial;

	/** v0.7.8, for big creatures (the Snapper): the parts standing between the camera and the hero
	 *  fade to a see-through dither, so he is never lost behind it. Call each tick. */
	void UpdateSeeThrough(float DeltaSeconds);
	TArray<float> SeeFade;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> SeeOrigMat;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> SeeMID;
public:
	/** Tests: the most any part is faded now (0 solid .. 1). */
	const TArray<float>& SeeFadesForTest() const { return SeeFade; }
	float SeeThroughForTest() const { float M = 0.f; for (const float F : SeeFade) { M = FMath::Max(M, F); } return M; }
protected:

	bool bDead = false;
	float LastHitTime = -100.f;
	float FlashAmount = 0.f;
	float DeathTime = 0.f;
	/** The subclass poses its own death (the hero falls over) instead of the shrink-and-vanish. */
	bool bOwnDeathAnim = false;
	float BodyYaw = 0.f;
};
