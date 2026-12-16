#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMPickup.generated.h"

class UProceduralMeshComponent;

UENUM()
enum class ECMPickupType : uint8 { Gold, Heart, Potion, Bone };

/** Dropped coin or heart. Bobs, drifts toward the hero when close, and expires after a while. */
UCLASS()
class CRYSTALMEMORIA_API ACMPickup : public AActor
{
	GENERATED_BODY()

public:
	ACMPickup();

	static ACMPickup* SpawnPickup(UWorld* World, const FVector& Location, ECMPickupType Type, int32 Amount);

	/** Whether the hero has room for it (potions and bones only fit while his bag has space). */
	bool IsWantedBy(const class ACMHero* Hero) const;
	/** Gives it to the hero (gold, a heal, a potion or a bone) with its sound, and removes it. Also how
	 *  the puppy brings him one (v0.8.0). */
	void CollectFor(class ACMHero* Hero);

	ECMPickupType Type = ECMPickupType::Gold;
	int32 Amount = 1;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mesh;
	float Age = 0.f;
	FVector Velocity = FVector::ZeroVector;
	float GroundZ = 0.f;
};
