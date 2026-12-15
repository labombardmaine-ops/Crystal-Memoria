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
