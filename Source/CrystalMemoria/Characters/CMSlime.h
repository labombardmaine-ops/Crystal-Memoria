#pragma once

#include "CoreMinimal.h"
#include "Characters/CMEnemy.h"
#include "CMSlime.generated.h"

class UProceduralMeshComponent;
class UMaterialInstanceDynamic;

/**
 * Slime: a see-through blue jelly with a dark core and a cheeky face. Wobbles about, then squashes
 * down, charges up and leaps at the hero, landing in a splash. Every landing leaves a glossy wet
 * puddle that fades over a few seconds. Replaces the Shoalcrab (maps that say Shoalcrab get one).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMSlime : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMSlime();
protected:
	enum class EState : uint8 { Idle, Charge, Leap, Splash, Recover };
	virtual void BeginPlay() override;
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual bool IsContactDangerous() const override { return State == EState::Leap || State == EState::Splash; }
	void SetState(EState S) { State = S; StateTime = 0.f; }
	void SpawnResidue(float Size);
	EState State = EState::Idle;
	float NextHop = 1.f;
	FVector LeapDir = FVector::ForwardVector;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Jelly;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Core;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> JellyMaterial;
};

/** A thin wet puddle left by a slime: glossy, see-through, fades away over a few seconds. */
UCLASS()
class CRYSTALMEMORIA_API ACMSlimeResidue : public AActor
{
	GENERATED_BODY()
public:
	ACMSlimeResidue();
	float Size = 1.f;
	float Life = 4.5f;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
	/** v0.8.0: wet and slippery until it has nearly dried (UCMSlipperyComponent). */
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UCMSlipperyComponent> Slippery;
	float Age = 0.f;
};

/**
 * A slow drifting puff of spores spat by a Capling. Touching it hurts a little and slows the
 * hero briefly. It drifts about 2 m/s, swells and thins out after a couple of seconds.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMSporePuff : public AActor
{
	GENERATED_BODY()
public:
	ACMSporePuff();
	FVector Velocity = FVector::ZeroVector;
	float Damage = 3.f;
	TWeakObjectPtr<AActor> Shooter;
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	float Age = 0.f;
	float NextMote = 0.f;
	bool bHit = false;
};
