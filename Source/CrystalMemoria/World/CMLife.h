#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMInteractable.h"
#include "CMLife.generated.h"

class UProceduralMeshComponent;
class ACMHero;

/**
 * A town animal that potters about near home: a cat, a chicken or a dog. Walk up and Pet it
 * (cats, dogs) or Talk to it (chickens) and it answers with a meow, a cluck or a bark and a little
 * speech bubble. The dog trots after you for a while when you're close.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMAnimal : public AActor, public ICMInteractable
{
	GENERATED_BODY()
public:
	ACMAnimal();
	/** "Cat", "Chicken" or "Dog"; Variant picks the coat. Set before BeginPlay. */
	FName Kind = TEXT("Cat");
	int32 Variant = 0;

	virtual FText GetInteractVerb() const override;
	virtual FVector GetInteractPoint() const override { return GetActorLocation(); }
	virtual float GetInteractRange() const override { return 150.f; }
	virtual void Interact(ACMHero* Hero) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> BodyRoot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Head;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Tail;
	void Build();
	bool PickTarget();
	float GroundAt(const FVector& P, bool& bOk) const;
	FVector Home, Target;
	float Yaw = 0.f;
	float IdleTime = 1.f;
	float Speed = 80.f;
	float Phase = 0.f;
	float ReactTime = -1.f;
	float FollowTime = 0.f;
	bool bWalking = false;
	float V = 5.f; // voxel size
};

/**
 * Lilytoad: a plump pond toad on the river banks, a harmless native animal (it was an enemy
 * once). It hops about near home, sits puffing its throat and croaking, and now and then
 * flicks its tongue at a passing fly. Come too close and it hops away, or plops into the water
 * and comes up again a little later. Nothing hurts it: it has no collision, so swords, arrows
 * and fire pass straight through. Look at it for a croak and a bubble.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMPondToad : public AActor, public ICMInteractable
{
	GENERATED_BODY()
public:
	ACMPondToad();
	virtual FText GetInteractVerb() const override;
	virtual FVector GetInteractPoint() const override { return GetActorLocation(); }
	virtual float GetInteractRange() const override { return bUnder ? 0.f : 170.f; }
	virtual void Interact(ACMHero* Hero) override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> BodyRoot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Throat;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Tongue;
	void Build();
	/** Where a toad can sit: 0 no, 1 land, 2 water. Z is the surface it sits on. */
	int32 SpotAt(const FVector& P, float& Z) const;
	bool StartHop(const FVector& Dir, float MinDist, float MaxDist, bool bAllowWater);
	void Splash(const FVector& At, int32 Count) const;
	FVector Home;
	FVector HopFrom, HopTo;
	float HopTime = -1.f, HopDur = 0.45f, HopHeight = 32.f;
	bool bHopToWater = false;
	bool bUnder = false;      // dived: hidden under the surface
	float UnderTime = 0.f;
	float Yaw = 0.f;
	float Phase = 0.f;
	float NextHop = 2.f;
	float NextCroak = 3.f;
	float NextFlick = 6.f;
	float FlickTime = -1.f;
	float CroakTime = -1.f;
	float CalmTime = 0.f;     // after being looked at it stays put a moment
	float V = 6.f;
};

/**
 * A few birds (gulls by the water, sparrows in town) pecking about on the ground. Come too close
 * and they burst up and fly off; a while after you've gone they glide back in and land.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMBirdFlock : public AActor
{
	GENERATED_BODY()
public:
	ACMBirdFlock();
	bool bGulls = false;
	int32 Count = 4;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	struct FBird
	{
		TObjectPtr<UProceduralMeshComponent> Body;
		TObjectPtr<UProceduralMeshComponent> WingL;
		TObjectPtr<UProceduralMeshComponent> WingR;
		FVector Spot;      // where it sits, relative to the actor
		FVector Pos;       // current, relative
		FVector FlyDir;
		float Yaw = 0.f, Phase = 0.f, Hop = 0.f;
	};
	TArray<FBird> Birds;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	enum class EState : uint8 { Ground, Flee, Away, Return } State = EState::Ground;
	float StateTime = 0.f;
};

/**
 * A little school of fish under the water's surface. They drift and turn in lazy circles; when
 * the hero splashes near they dart away in all directions, then gather back.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMFishSchool : public AActor
{
	GENERATED_BODY()
public:
	ACMFishSchool();
	int32 Count = 5;
	float Radius = 140.f;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	struct FFish { TObjectPtr<UProceduralMeshComponent> Mesh; FVector Pos, Vel; float Phase = 0.f; float Scatter = 0.f; };
	TArray<FFish> Fish;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	float Cooldown = 0.f;
};

/**
 * Foam: bits of white water that bob and fizz along shores, around the dock posts and where the
 * waterfalls land, spawned only near the hero.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMFoam : public AActor
{
	GENERATED_BODY()
public:
	ACMFoam();
	/** World points along shores (surface level) and at waterfall feet. */
	TArray<FVector> ShorePoints;
	/** For each shore point, the direction from the water to the land (unit, flat). */
	TArray<FVector> ShoreDirs;
	/** False where the land is a dock: the swell rolls under it instead of breaking. */
	TArray<bool> ShoreBeach;
	TArray<FVector> FallPoints;
	/** The sea: slow swells roll in and break on the shore in white foam. */
	bool bOcean = false;
protected:
	virtual void Tick(float DeltaSeconds) override;
private:
	float Acc = 0.f;
	struct FWave { FVector Center; FVector Dir; FVector Side; float HalfLen = 150.f; float T = 0.f; float Dur = 3.f; bool bBroke = false; };
	TArray<FWave> Waves;
	float NextWave = 1.f;
	void TickWaves(float Dt, const FVector& HeroLoc, class UCMVoxelFX* FX);
};

/**
 * The evergreens' canopies, each its own mesh pivoting at the top of its trunk: a gentle wind
 * sway, every tree a little out of step, and a shiver and lean away when the hero or an enemy
 * brushes past.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMTreeSway : public AActor
{
	GENERATED_BODY()
public:
	ACMTreeSway();
	/** Adds a canopy (grid pivot at its trunk's centre, canopy base) at a world location. */
	void AddTree(const struct FCMVoxelGrid& Grid, const FVector& PivotVoxel, const FVector& Location, float VoxelSize, class UMaterialInterface* Mat, bool bBroadleaf = false);
	int32 Num() const { return Trees.Num(); }
	int32 NumBroadleaf() const { return Trees.FilterByPredicate([](const FTree& T) { return T.bBroadleaf; }).Num(); }
	/** Leaves fallen so far (for tests): from the wind, and from someone brushing past. */
	int32 LeavesWind = 0, LeavesBrushed = 0;
	/** The broadleaf crown nearest a point (its pivot), for tests. */
	bool NearestBroadleaf(const FVector& P, FVector& Out) const
	{
		float Best = MAX_flt;
		for (const FTree& T : Trees) { const float D = FVector::DistSquared2D(T.Loc, P); if (T.bBroadleaf && D < Best) { Best = D; Out = T.Loc; } }
		return Best < MAX_flt;
	}
protected:
	virtual void Tick(float DeltaSeconds) override;
private:
	struct FTree
	{
		TObjectPtr<UProceduralMeshComponent> Mesh;
		FVector Loc;
		float Phase = 0.f, Rate = 1.f;
		FVector2D Lean = FVector2D::ZeroVector, LeanVel = FVector2D::ZeroVector; // degrees (pitch-ish, roll-ish)
		/** v0.7.8: a round leafy crown: it rustles, drops a leaf now and then, and more when brushed. */
		bool bBroadleaf = false;
		float NextLeaf = 0.f, BrushCool = 0.f;
	};
	void DropLeaves(const FTree& T, int32 Count, const FVector2D& Push);
	TArray<FTree> Trees;
	/** v0.8.0: crowns over ground that is not built (out of the streaming range) are not drawn; checked a few times a second. */
	void UpdateShown();
	float ShownCheck = 0.f;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	float Time = 0.f;
};
