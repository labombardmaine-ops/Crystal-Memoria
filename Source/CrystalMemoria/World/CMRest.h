#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMInteractable.h"
#include "CMRest.generated.h"

class ACMHero;
class ACMArea;

/**
 * v0.8.0: resting. One place for what a rest does, shared by the Memory Crystal, the waystation
 * crystals, the bed in the Hero's House and (later) the inns of other towns.
 */
namespace CMRest
{
	/**
	 * Full health and magic, Respawn becomes where the hero comes back after falling (and where a
	 * file saved now starts), and the enemies of the region Respawn lies in return to their posts.
	 */
	CRYSTALMEMORIA_API void Rest(ACMHero* Hero, const FVector& Respawn, bool bResetEnemies = true);
	/** The area a world point belongs to (the open world has one per region); the current one as a fallback. */
	CRYSTALMEMORIA_API ACMArea* AreaAt(const UObject* WorldContext, const FVector& Point);
}

/**
 * A bed the hero can sleep in (A / E: "Sleep"). It asks first; then the screen goes dark behind
 * the letterbox bars, he rests (CMRest::Rest, and a night passes to morning), and he wakes standing
 * beside it with a stretch. Spawned by ACMArea at the bed in the Hero's House. An inn's bed is the
 * same actor with a Price and its own lines (not placed yet: the Tidewell Inn is being renovated).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMBed : public AActor, public ICMInteractable
{
	GENERATED_BODY()

public:
	ACMBed();

	/** Where the hero stands when he wakes (set before spawning); facing WakeYaw. */
	UPROPERTY(EditAnywhere) FVector WakeSpot = FVector::ZeroVector;
	UPROPERTY(EditAnywhere) float WakeYaw = 0.f;
	/** Gold a night costs (0: free, the hero's own bed). */
	UPROPERTY(EditAnywhere) int32 Price = 0;
	/** Who asks (dialogue speaker) and what; empty: the home bed's own words. */
	UPROPERTY(EditAnywhere) FText Speaker;
	UPROPERTY(EditAnywhere) FText Question;

	virtual FText GetInteractVerb() const override;
	virtual float GetInteractRange() const override { return 190.f; }
	virtual FVector GetInteractPoint() const override { return GetActorLocation(); }
	virtual bool CanInteract(const ACMHero* Hero) const override { return SleepTime < 0.f; }
	virtual void Interact(ACMHero* Hero) override;

	/** Starts sleeping at once (no question). Tests call this. */
	void Sleep(ACMHero* Hero);
	bool IsSleeping() const { return SleepTime >= 0.f; }

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	TWeakObjectPtr<ACMHero> Sleeper;
	float SleepTime = -1.f;
	bool bRested = false, bFadedIn = false;
	void Fade(float From, float To, float Seconds);
};
