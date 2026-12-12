#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMTileMap.h"
#include "CMArea.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UBoxComponent;
class ACMEnemy;

/** World scale constants shared by the voxel world. */
namespace CMWorld
{
	constexpr int32 TileVoxels = 8;          // voxels per 1 m tile edge
	constexpr float VoxelSize = 12.5f;       // cm
	constexpr float TileSize = 100.f;        // cm
	constexpr int32 LevelVoxels = 4;         // one height level = 4 voxels = 50 cm
	constexpr int32 BaseZ = 8;               // voxels of ground below height level 0
	constexpr int32 ChunkTiles = 16;
	constexpr float LevelHeight = LevelVoxels * VoxelSize;
}

/**
 * Builds a playable area from a tile map file: terrain chunks, water, decoration,
 * invisible blockers, enemy spawns and exits. Place one per level and set MapName.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMArea : public AActor
{
	GENERATED_BODY()

public:
	ACMArea();

	/** File name (without .txt) under Content/MapData. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	FString MapName = TEXT("Meadow");

	/** Display name shown when entering the area. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Area")
	FText DisplayName;

	/** Rebuild the terrain in the editor when properties change. */
	UPROPERTY(EditAnywhere, Category = "Area")
	bool bPreviewInEditor = true;

	/** Seconds before a defeated enemy can respawn (only while the hero is far away). */
	UPROPERTY(EditAnywhere, Category = "Area")
	float RespawnDelay = 45.f;

	UPROPERTY(EditAnywhere, Category = "Area")
	TMap<FName, TSubclassOf<ACMEnemy>> EnemyClasses;

	UPROPERTY(EditAnywhere, Category = "Area")
	TObjectPtr<UMaterialInterface> VoxelMaterial;

	/** World location of the center of a tile, standing on its ground. */
	FVector TileToWorld(FIntPoint Tile) const;
	FIntPoint WorldToTile(const FVector& World) const;
	FVector GetPlayerStart() const;
	const FCMTileMap& GetMap() const { return Map; }

	/** Builds the terrain once (safe to call repeatedly). */
	void EnsureBuilt() { if (!bBuilt) { Rebuild(); } }

	/** Build or rebuild all terrain meshes. */
	UFUNCTION(CallInEditor, Category = "Area")
	void Rebuild();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	struct FSpawnSlot
	{
		FCMSpawnEntry Entry;
		TWeakObjectPtr<ACMEnemy> Enemy;
		float DeadTime = -1.f;
	};

	bool LoadMap();
	void BuildChunks();
	void BuildBounds();
	void SpawnAll();
	ACMEnemy* SpawnEnemy(const FCMSpawnEntry& Entry);

	UFUNCTION()
	void OnExitOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> ChunkMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBoxComponent>> BoundsBoxes;

	UPROPERTY(Transient)
	TMap<TObjectPtr<UBoxComponent>, FName> ExitBoxes;

	FCMTileMap Map;
	TArray<FSpawnSlot> Slots;
	FIntPoint StartTile = FIntPoint(1, 1);
	bool bBuilt = false;
};
