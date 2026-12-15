#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "CMVoxelFX.generated.h"

class UInstancedStaticMeshComponent;
class ACMArea;

/** One flying voxel to add to the pool. */
struct FCMVoxelParticle
{
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FLinearColor Color = FLinearColor::White;
	float Size = 10.f;          // cube edge in cm
	float Life = 1.f;           // seconds
	float FadeStart = 0.5f;     // fraction of life when shrinking / fading starts
	float Gravity = 980.f;      // cm/s^2 (negative floats upward)
	float Drag = 0.f;           // per second
	float Glow = 0.f;           // emissive at spawn
	float GlowDecay = 6.f;      // per second
	float MinGlow = 0.f;        // glow it settles to (crystal shards)
	float SpinSpeed = 0.f;      // degrees per second
	float Grow = 0.f;           // size growth per second (dust puffs up)
	bool bBounce = false;       // bounces off the ground of the area
	/** v0.7.8: when set, the color runs Color -> ColorMid (at half life) -> ColorEnd over the life. */
	bool bColorOverLife = false;
	FLinearColor ColorMid = FLinearColor::White, ColorEnd = FLinearColor::White;
};

/**
 * Pooled voxel effects for one world: death bursts and dust. Every particle is an instance of
 * one cube in a single instanced static mesh, colored through per-instance custom data
 * (M_VoxelDebris: 0-2 RGB, 3 fade, 4 glow), updated in one batch per frame, no collision.
 */
UCLASS()
class CRYSTALMEMORIA_API UCMVoxelFX : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UCMVoxelFX* Get(const UObject* WorldContext);

	void Add(const FCMVoxelParticle& P);

	/**
	 * Dust kicked up at a point on the ground, colored from the tile under it.
	 * Dir biases the puff (e.g. backwards from a charge); Spread is the outward speed.
	 */
	void Dust(const FVector& Ground, int32 Count, float Spread, float Size, float Life, const FVector& Dir = FVector::ZeroVector);
	/** A flat ring of dust (landings, heavy stops). */
	void DustRing(const FVector& Ground, int32 Count, float Speed, float Size, float Life);

	/** Ground height (top surface) of the area at a point, or the point's own Z if there is no area. */
	float GroundZ(const FVector& P) const;

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCMVoxelFX, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return Alive > 0 || bDirty; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

	static constexpr int32 MaxParticles = 6000;

private:
	struct FSlot
	{
		FCMVoxelParticle P;
		FQuat Rot = FQuat::Identity;
		FVector SpinAxis = FVector::UpVector;
		float Age = 0.f;
		int32 Bounces = 0;
		bool bAlive = false;
	};

	bool EnsureComponent();
	FLinearColor DustColor(const FVector& P) const;
	ACMArea* GetArea() const;

	UPROPERTY(Transient) TObjectPtr<AActor> Holder;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> ISM;
	mutable TWeakObjectPtr<ACMArea> CachedArea;

	TArray<FSlot> Slots;
	TArray<int32> FreeList;
	int32 Alive = 0;
	int32 NextRecycle = 0;
	bool bDirty = false;
	TArray<FTransform> Xforms;
};
