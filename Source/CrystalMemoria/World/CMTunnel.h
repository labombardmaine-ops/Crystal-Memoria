#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMTunnel.generated.h"

class UProceduralMeshComponent;
class UBoxComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;

/**
 * The town gate tunnel (v0.7): a stone tunnel with mine-style timber frames, plank lagging on
 * the ceiling, hanging lanterns lit at night, vines and a carved name board at the mouth. It runs
 * from the mouth to the map edge and a little beyond, so the trip to the next area happens in
 * the dark middle. The roof and the wall facing the camera fade out while the hero is inside or
 * behind them; enemies can't come in.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMTunnel : public AActor
{
	GENERATED_BODY()
public:
	ACMTunnel();
	/** Floor size in tiles (along X, across Y); set before BeginPlay. The actor sits at the floor's min corner. */
	int32 LenTiles = 5, WidthTiles = 3;
	/** +1: the mouth is at the far +X end (the map edge is at -X); -1: the mouth is at -X. */
	int32 MouthSide = -1;
	/** v0.8 pass 2: tiles of arched opening in the south wall just inside the mouth (0: none, the Meadow's). */
	int32 SideOpenTiles = 0;
	/** v0.7.9 (open world): the tunnel is walked through; its far end is open, not a dark wall. */
	bool bThrough = false;
	/** Carved on the board over the mouth. */
	FString BoardText = TEXT("MEADOW");
	UPROPERTY() TObjectPtr<UMaterialInterface> VoxelMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> FadeMat;

	/** True if a point is inside any tunnel in this world (dim, echoing). */
	static bool IsInside(const UObject* WorldContext, const FVector& P);
	bool Contains(const FVector& P, float Margin = 0.f) const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void Build();
	void SetFade(UProceduralMeshComponent* M, TObjectPtr<UMaterialInstanceDynamic>& MID, float& Cur, float Target, float Dt);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	/** Floor trim, the far (north) wall, posts and the dark far end: never fades. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Fixed;
	/** Roof slab, lagging, crossbeams and the rock face over the mouth. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Roof;
	/** The near (south) wall. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> NearWall;
	/** Invisible copies of the roof and near wall that keep casting the tunnel's shadow while they fade. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> ShadowCaster;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Board;
	UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Blockers;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lamps;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> LampFlames;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RoofMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WallMID;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlameMID;
	float RoofFade = 0.f, WallFade = 0.f, Time = 0.f, LampOn = 0.f;
	/** Voxel extents along X (may run past the map edge). */
	int32 XA = 0, XB = 40;
};
