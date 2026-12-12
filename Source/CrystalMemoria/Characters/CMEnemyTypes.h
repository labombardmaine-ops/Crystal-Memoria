#pragma once

#include "CoreMinimal.h"
#include "Characters/CMEnemy.h"
#include "CMEnemyTypes.generated.h"

class UProceduralMeshComponent;

/** Blue mushroom that hops toward the hero. Training enemy. */
UCLASS()
class CRYSTALMEMORIA_API ACMCapling : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMCapling();
protected:
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;
	float NextHop = 0.f;
};

/** Grass beetle: hides low in tall grass, lunges when the hero comes close, then recovers. */
UCLASS()
class CRYSTALMEMORIA_API ACMReedskitter : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMReedskitter();
protected:
	enum class EState : uint8 { Lurk, Lunge, Recover };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool IsContactDangerous() const override { return State == EState::Lunge; }
	EState State = EState::Lurk;
	FVector LungeDir = FVector::ForwardVector;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Legs;
};

/** Riverbank crab: sidesteps, blocks hits from the front unless they are charged to stage 2+. */
UCLASS()
class CRYSTALMEMORIA_API ACMShoalcrab : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMShoalcrab();
protected:
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanBeHurtBy(const FCMHit& Hit) const override;
	float DustTimer = 0.f;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ClawL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ClawR;
	float StrafeSign = 1.f;
};

/** Horned brute: paws the ground, then charges in a straight line. Stuns itself on obstacles. */
UCLASS()
class CRYSTALMEMORIA_API ACMThornhorn : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMThornhorn();
protected:
	enum class EState : uint8 { Roam, Windup, Charge, Stunned };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const override;
	virtual float CurrentContactDamage() const override { return State == EState::Charge ? ContactDamage * 1.6f : ContactDamage; }
	virtual bool IsContactDangerous() const override { return State != EState::Stunned; }
	EState State = EState::Roam;
	FVector ChargeDir = FVector::ForwardVector;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Legs;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeadPart;
};

/** Mini-boss: giant mossy tortoise. Rolls in its shell (invulnerable), then rests with its crystal exposed. */
UCLASS()
class CRYSTALMEMORIA_API ACMMossback : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMMossback();
protected:
	enum class EState : uint8 { Sleep, Walk, Roll, Rest };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanBeHurtBy(const FCMHit& Hit) const override { return State == EState::Rest || State == EState::Walk; }
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const override;
	virtual float CurrentContactDamage() const override { return State == EState::Roll ? ContactDamage * 1.5f : ContactDamage; }
	virtual void Die(const FCMHit& Hit) override;
	virtual void DeathBurst(const FCMHit& Hit) override;
	void SetState(EState S);
	EState State = EState::Sleep;
	FVector RollDir = FVector::ForwardVector;
	float NextSteer = 0.f;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShellPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeadPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> CrystalPart;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Legs;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> CrystalMaterial;
};
