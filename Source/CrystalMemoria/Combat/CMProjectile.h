#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMProjectile.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UENUM()
enum class ECMProjectileKind : uint8 { Arrow, Fireball };

/** The hero's ranged attacks: a voxel arrow, or a fireball that bursts on the first enemy or wall. */
UCLASS()
class CRYSTALMEMORIA_API ACMProjectile : public AActor
{
	GENERATED_BODY()

public:
	ACMProjectile();
	/** Call between deferred spawn and FinishSpawning. */
	void Setup(ECMProjectileKind InKind, float InAttack);
	/** Lock-on: a fireball curves gently toward this actor while it flies. */
	void SetHoming(AActor* Target) { HomingTarget = Target; }
	/** v0.8.0: the arrow's voxels along +X, nock at x = 0 (20 x 3 x 3): wooden shaft, steel head, red fletching. */
	static struct FCMVoxelGrid MakeArrowGrid();
	/** World size of one arrow voxel (cm). */
	static constexpr float ArrowVoxel = 3.2f;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void HitEnemy(class ACMEnemy* Enemy);
	/** v0.8.0: a shot reaching a weak point (a Snapper crystal) at At. */
	void HitWeakPoint(class ACMWeakPoint* WP, const FVector& At);
	/** The fireball's blast skips this enemy (its weak point already took the hit). */
	TWeakObjectPtr<class ACMEnemy> BlastSkip;
	void Explode(const FVector& At);
	void BuildArrow();
	/** Arrows stay where they land for 15-30 s (the hero can pick them up), then shrink away. */
	void Stick(const FVector& At, AActor* Into);
	void BuildFireball();
	/** True if the tile map has something solid at this point: cliffs, ledges, trees, rocks, fences, houses. */
	bool IsBlocked(const FVector& P) const;

	TWeakObjectPtr<class ACMArea> Area;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;

	ECMProjectileKind Kind = ECMProjectileKind::Arrow;
	float AttackPower = 6.f;
	float Speed = 1800.f;
	float Range = 900.f;
	float Traveled = 0.f;
	float Age = 0.f;
	/** Time since the fireball burst; negative while flying. */
	float BurstTime = -1.f;
	float StuckTime = -1.f;
	float StuckLife = 7.f;
	bool bStuckToActor = false;
	TWeakObjectPtr<AActor> HomingTarget;
	/** Falls out of an enemy (dead, or after a while) and lies on the ground to be picked up. */
	void DropToGround();
	void TryPickup();
	/** Flames, embers and smoke shed while the fireball flies, along the whole step it just flew. */
	float FlameAcc = 0.f, SmokeAcc = 0.f, EmberAcc = 0.f;
	void ShedFlames(float DeltaSeconds, const FVector& Fwd, float StepLen);
	/** v0.7.8: the flame clump flickers through a few shapes (one mesh section each). */
	static constexpr int32 FireFrames = 4;
	int32 FireFrame = 0;
	float FrameTime = 0.f;
public:
	/** v0.7.8: how far the last fireball flew, and what stopped it (for tests). */
	static float LastFireTravel;
	static FString LastFireEnd;
private:
};
