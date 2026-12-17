#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMModelProp.generated.h"

class UProceduralMeshComponent;
class UBoxComponent;
class UMaterialInterface;
struct FCMPropModel;

/** How a model prop blocks the hero. Auto picks by the model's kind (prop: a box; structure: the voxels; plant: none). */
enum class ECMPropCollision : uint8 { Auto, None, Box, Voxel };

/**
 * A prop built from a voxel model file, Content/Models/Props/<Model>.cmmodel.json: the rocks,
 * plants and structures made in the Asset Extractor (baked by Tools/props/bake_props.js).
 *
 * Each part of the model is its own mesh, attached at its pivot, so plants can sway: the file's
 * "baked" clips are keyframes per part (pitch, yaw, roll, x, y, z), and the first clip loops,
 * started at a random point so neighbours don't move together. Models are read once and shared.
 *
 * Placed by the map's [props] lines, e.g.
 *   Model 9 42 30 46 name=rock1 count=3 yaw=random scale=0.8-1.2 seed=5
 * (see ACMArea::SpawnModelProps for every key).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMModelProp : public AActor
{
	GENERATED_BODY()
public:
	ACMModelProp();

	/** Set these before FinishSpawning. */
	FName Model;
	float Scale = 1.f;
	ECMPropCollision Collision = ECMPropCollision::Auto;
	TObjectPtr<UMaterialInterface> Material;
	/** Seconds into the loop to start at (random when negative). */
	float AnimStart = -1.f;

	/** Model-space facts from the file, in cm at scale 1 (false if the file can't be read). */
	static bool GetBounds(FName Model, FBox& OutBounds);
	/** Height of a structure's walkable deck above its lowest voxel (cm), or -1. */
	static float GetDeckTop(FName Model);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void Build();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Blocker;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> PartMeshes;

	/** Per part mesh: its rest location and its track in the clip (INDEX_NONE: still). */
	TArray<FVector> Rest;
	TArray<int32> Track;
	TSharedPtr<const FCMPropModel> Data;
	float AnimT = 0.f;
};
