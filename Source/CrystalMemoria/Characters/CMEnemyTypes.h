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

/** One crystal shard due to burst out of the ground. */
struct FCMSnapperShard { FVector Location; float Time; bool bDone; };

/**
 * Mini-boss: the Giant Crystal Snapper, a huge snapping turtle with crystals growing from its shell.
 * Stomps toward the hero and bites up close. Signature attack: rears up (telegraph), lunges,
 * slams the ground (shockwave ring to jump over, and a line of crystal shards), then recovers
 * exposed and panting. Its front deflects hits while it rears and lunges.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMCrystalSnapper : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMCrystalSnapper();
	/** Save flag for a defeated Snapper (older saves used "Mossback"). */
	static const FName BossFlag;
protected:
	enum class EState : uint8 { Sleep, Walk, Bite, Rear, Lunge, Impact, Recover };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanBeHurtBy(const FCMHit& Hit) const override;
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const override;
	virtual bool IsContactDangerous() const override { return State != EState::Sleep && State != EState::Recover; }
	virtual float CurrentContactDamage() const override { return State == EState::Lunge ? 18.f : ContactDamage; }
	virtual void Die(const FCMHit& Hit) override;
	virtual void DeathBurst(const FCMHit& Hit) override;
	void SetState(EState S);
	bool IsEnraged() const { return Health < MaxHealth * 0.5f; }
	bool IsFromFront(const FCMHit& Hit) const;
	FVector Forward() const { return FRotator(0, BodyYaw, 0).Vector(); }
	void StartImpact();
	void TickEffects(float DeltaSeconds);
	void HurtHero(float Damage, const FVector& From, float Knockback);

	EState State = EState::Sleep;
	FVector LungeDir = FVector::ForwardVector;
	FVector LungeTarget = FVector::ZeroVector;
	float NextSignature = 0.f;
	float NextBite = 0.f;
	bool bBiteHit = false;
	float StepPhase = 0.f;

	/** Expanding shockwave ring after the slam. */
	FVector WaveCenter = FVector::ZeroVector;
	float WaveAge = -1.f;
	bool bWaveHit = false;
	/** Crystal shards erupting along a line, one after another. */
	TArray<FCMSnapperShard> Shards;
	bool bShardHit = false;

	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShellPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> NeckPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeadPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> JawPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> TailPart;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> FrontLegs;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> BackLegs;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Crystals;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> CrystalMaterial;
	float CrystalGlow = 0.1f;
};

