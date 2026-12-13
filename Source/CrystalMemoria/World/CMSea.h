#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMSea.generated.h"

class UProceduralMeshComponent;

namespace CMSea
{
	/**
	 * Height of the sea surface above its rest level (cm) at world position WP, time T (s), where
	 * D is the signed distance to the shoreline in tiles (negative on the beach) and Fade scales it
	 * (0 where the sheet meets the flat far sea). Must match SWELL in Content/Python/cm_sea.py.
	 */
	CRYSTALMEMORIA_API float SwellOffset(float D, const FVector& WP, float T, float Fade = 1.f);
}

/**
 * v0.7.1: the sea in Tidewell. A tessellated sheet over the salt water whose material
 * (M_SeaSwell) swells it, breaks it on the beach and leaves foam; the boats ride on it here.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMSea : public AActor
{
	GENERATED_BODY()
public:
	ACMSea();
	static ACMSea* Get(const UObject* WorldContext);

	/** Signed shore distances (tiles) at tile centers, over W x H tiles starting at tile Min. */
	void SetDistances(TArray<float>&& InDist, FIntPoint InMin, int32 InW, int32 InH, float InTileSize);
	float DistAt(const FVector& WorldPos) const;
	/** How far the surface at WorldPos is above its rest level right now (cm). */
	float SwellAt(const FVector& WorldPos) const;
	/** A component that rides the swell (a boat): it bobs and rocks around its current place. */
	void AddRider(USceneComponent* C, float Amount = 1.f);

	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Sheet;

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	TArray<float> Dist;
	FIntPoint Min = FIntPoint::ZeroValue;
	int32 W = 0, H = 0;
	float TileSize = 100.f;
	struct FRider { TWeakObjectPtr<USceneComponent> C; FVector Base; FRotator BaseRot; float Amount; };
	TArray<FRider> Riders;
};
