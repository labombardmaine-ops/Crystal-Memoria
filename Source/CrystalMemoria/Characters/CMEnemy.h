#pragma once

#include "CoreMinimal.h"
#include "Characters/CMCombatCharacter.h"
#include "CMEnemy.generated.h"

class ACMHero;

/** Base enemy: wander near home, chase or use a special behavior when the hero is close, deal contact damage. */
UCLASS(Abstract)
class CRYSTALMEMORIA_API ACMEnemy : public ACMCombatCharacter
{
	GENERATED_BODY()

public:
	ACMEnemy();

	UPROPERTY(EditAnywhere, Category = "Enemy") float ContactDamage = 4.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float ContactRadius = 60.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float MoveSpeed = 220.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float AggroRadius = 700.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float WanderRadius = 350.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") int32 XPReward = 3;
	UPROPERTY(EditAnywhere, Category = "Enemy") int32 GoldMin = 1;
	UPROPERTY(EditAnywhere, Category = "Enemy") int32 GoldMax = 3;
	UPROPERTY(EditAnywhere, Category = "Enemy") float HeartChance = 0.15f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float PotionChance = 0.1f;

	UPROPERTY() FVector HomeLocation = FVector::ZeroVector;
	/** How much the springy squash-and-stretch moves this body (big bosses less). */
	float SpringAmount = 1.f;
	/** Kick the body spring: positive stretches, negative squashes; Lean tilts it (local pitch/roll degrees/s). */
	void SpringKick(float Stretch, FVector2D Lean = FVector2D::ZeroVector);

	virtual ECMHitResult ReceiveHit(const FCMHit& Hit) override;
	/** v0.8.0: a hit on one of this enemy's weak points (ACMWeakPoint, e.g. a Snapper crystal). */
	virtual ECMHitResult ReceiveWeakPointHit(int32 Index, const FCMHit& Hit) { return ReceiveHit(Hit); }

	/** v0.8.0 stagger: hits fill a gauge (charged waves and heavy blows more); when it fills the
	 *  enemy reels for StaggerTime and the gauge resets. StaggerMax 0 = this enemy can't be staggered. */
	UPROPERTY(EditAnywhere, Category = "Enemy") float StaggerMax = 0.f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float StaggerTime = 2.5f;
	/** Gauge drain per second (as a fraction of StaggerMax) once StaggerDecayDelay passes without a hit. */
	UPROPERTY(EditAnywhere, Category = "Enemy") float StaggerDecay = 0.08f;
	UPROPERTY(EditAnywhere, Category = "Enemy") float StaggerDecayDelay = 2.f;
	bool ShowsStaggerGauge() const { return StaggerMax > 0.f && !bDead; }
	float GetStaggerFraction() const { return StaggerMax > 0.f ? FMath::Clamp(Stagger / StaggerMax, 0.f, 1.f) : 0.f; }
	bool IsStaggered() const { return Now() < StaggerUntil; }
	/** 0..1 through the current stagger (0 when not staggered). */
	float GetStaggerProgress() const { return IsStaggered() ? 1.f - (StaggerUntil - Now()) / FMath::Max(0.01f, StaggerTime) : 0.f; }

protected:
	/** Called when the gauge fills; the default reels the body. Bosses can override to add their own reaction. */
	virtual void OnStaggered();
	float Stagger = 0.f;
	float StaggerUntil = -1.f;
	float LastStaggerHit = -100.f;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Die(const FCMHit& Hit) override;
	/** Default death: the body blasts away from the hero in its own voxels. */
	virtual void DeathBurst(const FCMHit& Hit);

	/** Per-type behavior. Default: wander, chase when the hero is in range. */
	virtual void UpdateAI(float DeltaSeconds);
	/** Whether touching the hero hurts right now. */
	virtual bool IsContactDangerous() const { return true; }
	virtual float CurrentContactDamage() const { return ContactDamage; }

	void Wander(float DeltaSeconds);
	void MoveToward(const FVector& Target, float SpeedScale = 1.f);
	float DistToHero() const;
	FVector DirToHero() const;
	float Now() const;

	UPROPERTY(Transient) TObjectPtr<ACMHero> Hero;
	FVector WanderTarget = FVector::ZeroVector;
	float NextWanderTime = 0.f;
	float StateTime = 0.f;
	float AnimTime = 0.f;
	/** How fast the body turns to face where it walks (degrees a second); big bosses turn slowly. */
	float TurnRate = 540.f;
	/** Bosses keep thinking when hit (no 0.25 s stun) and are not knocked back. */
	bool bNoHitStun = false;

private:
	void TickSpring(float DeltaSeconds);
	/** Sits between the capsule and BodyRoot at the feet: the springy squash, stretch and lean. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> SpringRoot;
	float Sq = 0.f, SqV = 0.f;
	FVector2D Lean = FVector2D::ZeroVector, LeanV = FVector2D::ZeroVector;
	FVector LastVel = FVector::ZeroVector;
	bool bWasFalling = false;
	float StepPhase = 0.f;
};
