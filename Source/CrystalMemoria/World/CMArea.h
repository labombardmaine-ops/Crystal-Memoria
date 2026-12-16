#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMTileMap.h"
#include "World/CMLayout.h"
#include "CMArea.generated.h"

class UProceduralMeshComponent;
class UMaterialInterface;
class UBoxComponent;
class UMaterialInstanceDynamic;
class ACMEnemy;
struct FCMWorldData;

/** World scale constants shared by the voxel world. */
namespace CMWorld
{
	constexpr int32 TileVoxels = 8;          // voxels per 1 m tile edge
	constexpr float VoxelSize = 12.5f;       // cm
	constexpr float TileSize = 100.f;        // cm
	constexpr int32 LevelVoxels = 4;         // one height level = 4 voxels = 50 cm
	constexpr int32 BaseZ = 20;              // voxels of ground below height level 0 (room for deep water)
	constexpr int32 ChunkTiles = 16;
	constexpr float LevelHeight = LevelVoxels * VoxelSize;

	/** One building generated from a rectangular cluster of 'H' tiles. */
	struct FHouse
	{
		FIntPoint Min, Max;     // inclusive tile rectangle
		int32 Door = 0;         // 0 south, 1 north, 2 east, 3 west
		int32 Style = 0;        // roof color variant
		int32 GroundZ = 0;      // first empty voxel above the ground under the house
		int32 TopZ = 0;         // highest voxel of the roof
		int32 Shop = 0;         // 0 home, 1 item shop, 2 weapons and armor
		FIntPoint KeeperVoxel = FIntPoint(-1, -1); // where a shop's keeper stands (world voxels)
		bool bHiddenChest = false;  // a home with a treasure chest tucked behind a folding screen
		/** v0.8: what the inside is (from the map's [props] Building kind=...). */
		int32 Interior = 0;     // 0 home, 1 inn, 2 tavern & trading company, 3 the Hero's House
		uint8 Roof0 = 0, Roof1 = 0; // roof shingle colors (palette indices); 0: by Style as before
		int32 ForgeVX = -1;     // weapon shop: world voxel X of the forge on the north wall (-1: middle)
		/** v0.8 pass 2 (map [props] Building shape=, timber=, smoke=, steps=). */
		int32 RoofShape = 0;    // 0 gable, 1 hip, 2 cross (a front gable over the door), 3 wings
		bool bTimber = false;   // half-timbered walls
		bool bSmoke = false;    // a chimney with smoke
		bool bSteps = false;    // a stone stoop at the door
	};
	/** Interior kinds (FHouse::Interior). */
	enum EHouseInterior : int32 { InteriorHome = 0, InteriorInn = 1, InteriorTavern = 2, InteriorHero = 3 };
	/** Wall height of a house above its floor, in voxels (2.75 m). */
	constexpr int32 HouseWallH = 22;
	/** Upper house pieces that fade: roof, north / south / east / west walls, tall furniture. */
	constexpr int32 HousePieces = 6;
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
	const FString& GetMapName() const { return MapName; }
	/** v0.7.8: one source tile (the middle of each run) per waterfall in this area. */
	const TArray<FIntPoint>& GetWaterfallTiles() const { return WaterfallTiles; }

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

	/** Translucent shimmering material for water surfaces and waterfalls. */
	UPROPERTY(EditAnywhere, Category = "Area")
	TObjectPtr<UMaterialInterface> WaterMaterial;

	/** v0.8.0: voxel material whose plants lean away from nearby characters (blade tufts, ferns, reeds, flowers). */
	UPROPERTY(EditAnywhere, Category = "Area")
	TObjectPtr<UMaterialInterface> SwayMaterial;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> SwayMID;
	/** Feeds the hero's, the puppy's and the nearest creature's places to SwayMID (30 times a second). */
	void UpdateSway();

	/** Masked voxel material with a dithered "Fade" (house roofs and walls fade with it). */
	UPROPERTY(EditAnywhere, Category = "Area")
	TObjectPtr<UMaterialInterface> FadeMaterial;

	/** Cuts tall grass within Radius of a point (sword swings). Returns how many tufts were cut. */
	int32 CutGrass(const FVector& Center, float Radius);

	/** Index of the house containing a world point, or -1. */
	int32 HouseAt(const FVector& World) const;

	/** World location of the center of a tile, standing on its ground. */
	FVector TileToWorld(FIntPoint Tile) const;
	FIntPoint WorldToTile(const FVector& World) const;
	/** A tile of a secret shelf not yet found (the maps draw it as rock). */
	bool IsHiddenSecretTile(int32 TX, int32 TY) const;
	FName SecretFlag(FIntPoint S) const;
	void SpawnFoam();
	/** Where the hero appears: the "Entry_<FromArea>" spawn if the map has one, else "Start". */
	FVector GetPlayerStart(FName FromArea = NAME_None) const;
	/** v0.8: the facing for arriving from an area, from a [props] "Arrival ... from=<Area> yaw=<deg>" line; false if none. */
	bool GetArrivalYaw(FName FromArea, float& OutYaw) const;
	/**
	 * v0.8: a crystal respawn point from a save, kept if it lies by one of this map's Memory
	 * Crystals, else moved beside the nearest one (saves made before the area's layout changed).
	 */
	FVector SnapToCrystal(const FVector& Respawn) const;
	/**
	 * v0.8.0: every respawn point a rest can set in this map: beside each Memory Crystal ('Y'
	 * tiles), each waystation crystal ("Waystation" spawns) and the bed in the Hero's House.
	 */
	TArray<FVector> GetRestSpots() const;
	/** v0.8.0: the bed in the Hero's House: its middle, where he wakes beside it and his facing then. False if there is none. */
	bool GetHeroBed(FVector& OutCenter, FVector& OutWake, float& OutWakeYaw) const;
	const FCMTileMap& GetMap() const { return Map; }
	/** v0.7.8: the Town Layout Editor's suggestion boxes for this area (dev and test builds). */
	TArray<CMLayout::FSuggestion> LayoutSuggestions;
	const TArray<CMWorld::FHouse>& GetHouses() const { return Houses; }
	/** For tests: how far piece P (0 roof and gables, 1-4 upper walls N S E W) of house I has faded. */
	float GetHousePieceFade(int32 I, int32 P) const { const int32 K = I * 6 + P; return PieceFade.IsValidIndex(K) ? PieceFade[K] : -1.f; }

	// --- v0.7.9: the open world ---
	/**
	 * Makes this area one region of the world: it sits at the region's offset and reads its map from
	 * the world data (which also shows it its neighbors' ground). Call before the first build.
	 */
	void SetWorld(const TSharedPtr<FCMWorldData>& InWorld, int32 InRegion);
	bool IsInWorld() const { return WorldData.IsValid(); }
	/** True if the tile (this area's frame) is this region's to build: inside it, or nearer to it than to any other. */
	bool OwnsTile(FIntPoint Tile) const;
	/** True if this area is the one a world point belongs to. */
	bool OwnsPoint(const FVector& World) const { return OwnsTile(WorldToTile(World)); }
	/** The area the hero is in (the game mode's current area); null outside a game. */
	static ACMArea* Current(const UObject* WorldContext);
	/**
	 * Terrain chunks come and go around the hero. This builds the ones right around a point at once,
	 * collision included (before the hero appears there, or after he is moved far).
	 */
	void PrimeStreaming(const FVector& Focus);
	/** True where the ground is built, solid, and not about to be put away: characters may move there. */
	bool IsGroundLive(const FVector& World) const;
	/** Builds every chunk and keeps them (the overhead picture tool). */
	void ForceLoadAll();
	/** Every enemy of this region is back at its post (resting at a Memory Crystal). */
	void ResetEnemies();

	/** Builds the terrain once (safe to call repeatedly). */
	void EnsureBuilt() { if (!bBuilt) { Rebuild(); } }

	/** Build or rebuild all terrain meshes. */
	UFUNCTION(CallInEditor, Category = "Area")
	void Rebuild();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	TArray<FIntPoint> Secrets;
	struct FSpawnSlot
	{
		FCMSpawnEntry Entry;
		TWeakObjectPtr<ACMEnemy> Enemy;
		float DeadTime = -1.f;
	};

	bool LoadMap();
	void BuildChunks();
	/** v0.7.9: chunk streaming (the state and its chunk data live in the .cpp). */
	struct FStreamState;
	TSharedPtr<FStreamState> Stream;
	void ClearChunks();
	void UpdateStreaming(const FVector& Focus);
	/** One step of putting a built chunk into the world: its mesh, then its collision. */
	void StepChunk(FIntPoint Coord, bool bSyncCook);
	/** 0: none of the chunk's tiles are this region's, 1: some, 2: all. */
	int32 ChunkOwnership(FIntPoint Coord) const;
	bool ChunkInRange(FIntPoint Coord) const;
	TSharedPtr<FCMWorldData> WorldData;
	int32 RegionIndex = -1;
	float SecretCheckTime = 0.f;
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

	void FindHouses();
	void BuildHouseMeshes();
	/** Hides the roof of any house that hides the hero from the camera. */
	void UpdateRoofCutaway();
	void SpawnTownFolk();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> HouseWalls;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> HouseRoofs;

	FTimerHandle RoofTimer;
	int32 HeroHouse = -1;
	bool bHouseFadesPrimed = false;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> WaterSound;
	FTimerHandle WaterSoundTimer;
	float WaterVolume = 0.f;
	void UpdateWaterSound();
	/** Per house and piece: current fade (0 solid .. 1 gone) and target. */
	TArray<float> PieceFade, PieceTarget;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PieceMIDs;
	void UpdateHouseFades(float Dt);

	struct FGrassTuft
	{
		FIntPoint Tile;
		UProceduralMeshComponent* Mesh = nullptr;
		FVector2D Bend = FVector2D::ZeroVector, BendVel = FVector2D::ZeroVector;
		bool bCut = false;
	};
	TArray<FGrassTuft> Grass;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> GrassMeshes;
	FTimerHandle GrassTimer;
	void BuildGrass();
	void BuildDeepWaterBlocker();
	/** Open sea out to the horizon beyond the water margins, so the edge of the world never shows. */
	void BuildFarSea();
	/** v0.8.0: a ground-coloured skin just under every land tile, so hairline cracks in the voxel
	 *  surface (greedy-mesh T-junctions, chunk seams) show earth instead of the sky below the world. */
	void BuildUnderlay();
	/** v0.7.1: the swelling sea sheet and the boats riding it (Tidewell). */
	void BuildSea();
	/** v0.8: the animated water sheets, spray and foam of the waterfalls. */
	void BuildWaterfalls();
	UPROPERTY(Transient) TObjectPtr<class ACMWaterfalls> Waterfalls;
	TArray<FIntPoint> WaterfallTiles;
	/** Gatherable crystal clusters in the grass (they grow back each time the area is entered). */
	void SpawnShardClusters();
	/** The evergreens' canopies as swaying meshes (the trunks stay in the terrain). */
	void SpawnSwayTrees();
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> FarSea;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> Underlay;
	UPROPERTY(Transient)
	TObjectPtr<UProceduralMeshComponent> DeepWaterBlocker;
	void UpdateGrass();

	FCMTileMap Map;
	TArray<CMWorld::FHouse> Houses;
	TArray<FSpawnSlot> Slots;
	FIntPoint StartTile = FIntPoint(1, 1);
	bool bBuilt = false;
};
