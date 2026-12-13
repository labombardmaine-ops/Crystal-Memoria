#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMArena.generated.h"

class UProceduralMeshComponent;
class UBoxComponent;

/**
 * A boulder in the Snapper's clearing. The hero can hide behind it: it stops the Snapper's lunge,
 * its bite and its lines of crystal shards. A lunge or a bite shatters it (and staggers the
 * Snapper); a shard line only cracks it. What is left is low rubble that blocks nothing.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMArenaRock : public AActor
{
	GENERATED_BODY()
public:
	ACMArenaRock();
	int32 Variant = 0;
	/** Save flag set when it's broken in the fight the hero won (so it stays broken). */
	FName Flag;
	bool IsIntact() const { return !bBroken; }
	float Radius() const { return 95.f; }
	/** A glancing blow: cracks it the first time, shatters it the second. */
	void Crack(const FVector& From);
	void Smash(const FVector& From);
	/** Whole again (a new attempt at the fight). */
	void Restore();
	/** The fight was won: remember which rocks are broken. */
	void Commit();
protected:
	virtual void BeginPlay() override;
private:
	void BuildRock();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	bool bBroken = false, bCracked = false;
};

/**
 * A tall dead pine at the mouth of the clearing. When the Snapper roars it creaks and crashes
 * down across the path, shutting the hero in; once the Snapper is beaten it splinters apart.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMArenaTree : public AActor
{
	GENERATED_BODY()
public:
	ACMArenaTree();
	/** Direction (yaw, degrees) it falls toward. */
	float FallYaw = 90.f;
	void Fall();
	void Splinter();
	void Raise();
	bool IsDown() const { return FallTime >= 0.f && !bSplintered; }
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Pivot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	float FallTime = -1.f;
	bool bLanded = false, bSplintered = false;
	float Length = 0.f;
};
