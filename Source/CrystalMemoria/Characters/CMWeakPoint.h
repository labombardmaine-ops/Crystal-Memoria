#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Characters/CMCombatCharacter.h"
#include "CMWeakPoint.generated.h"

class ACMEnemy;

/**
 * v0.8.0: a weak point on a big enemy (the Giant Crystal Snapper's crystal clusters). It rides on a
 * part of the enemy's body, lock-on can pick it (the hero's arrows and fire then aim at it), and a
 * shot that reaches it is passed to its enemy as a weak-point hit. It has no collision of its own:
 * shots test their path against Radius.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMWeakPoint : public AActor
{
	GENERATED_BODY()
public:
	ACMWeakPoint();
	/** Rides on Part (of Enemy) at Offset, in Part's own space. */
	void Setup(ACMEnemy* Enemy, int32 InIndex, USceneComponent* Part, const FVector& Offset, float InRadius);
	ACMEnemy* GetEnemy() const { return Enemy.Get(); }
	int32 GetIndex() const { return Index; }
	float GetRadius() const { return Radius; }
	/** Lock-on may pick it: switched on, its enemy alive and visible. */
	bool IsTargetable() const;
	/** A shot reached it. */
	ECMHitResult ReceiveHit(const FCMHit& Hit);
	/** Shown by the HUD's weak-point marker: how bright it glows (0..1) and in what colour. */
	float Glow = 0.f;
	FLinearColor Color = FLinearColor(0.2f, 0.8f, 1.f);
	bool bActive = true;
	/** The nearest active weak point of an enemy to the line Origin + Dir (degrees off that line). */
	static ACMWeakPoint* BestFor(const ACMEnemy* Enemy, const FVector& Origin, const FVector& Dir);
	/** Where a path From..To first comes within Radius of an active weak point (any enemy). */
	static ACMWeakPoint* FirstOnPath(UWorld* World, const FVector& From, const FVector& To, float Extra, FVector& OutAt);
private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	TWeakObjectPtr<ACMEnemy> Enemy;
	int32 Index = 0;
	float Radius = 80.f;
};
