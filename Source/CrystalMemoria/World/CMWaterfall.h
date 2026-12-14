#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMWaterfall.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UCMVoxelFX;

/**
 * v0.8: the waterfalls of an area. The rock face of the cliff stays (wet and dark); in front of it
 * hangs a curved translucent sheet of falling water (M_Waterfall: streaks and bands scroll down,
 * the rock shows between them), a fainter sheet behind it for depth, and a patch of foam rings on
 * the pool. Voxel spray comes off the lip, and splash, mist and spreading foam rise at the foot.
 * ACMArea builds one per area from the waterfall tiles of its map.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMWaterfalls : public AActor
{
	GENERATED_BODY()

public:
	ACMWaterfalls();

	/** One fall, in the actor's space: it pours south (+Y) off a cliff face. */
	struct FFall
	{
		float X0 = 0.f, X1 = 0.f; // left and right edges (cm)
		float FaceY = 0.f;        // the rock face
		float TopZ = 0.f;         // the cliff top it pours over
		float PoolZ = 0.f;        // the water surface it lands in
	};

	void Build(const TArray<FFall>& InFalls, UMaterialInterface* Material);

	/** How far out from the face the sheet hangs at a drop of Drop cm below the lip. */
	static float SheetOut(float Drop) { return 4.f + 1.9f * FMath::Sqrt(FMath::Max(Drop, 0.f)); }

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Sheet;

	TArray<FFall> Falls;
	/** Particles owed per fall and kind (spray, splash, mist, ring), accumulated each frame. */
	TArray<FVector4f> Owed;

	void Emit(const FFall& F, FVector4f& Acc, float Dt, UCMVoxelFX* FX);
};
