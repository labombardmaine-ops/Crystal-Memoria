#include "World/CMArea.h"
#include "CrystalMemoria.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMEnemyTypes.h"
#include "Characters/CMHero.h"
#include "Game/CMGameMode.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"
#include "Async/ParallelFor.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Engine/CollisionProfile.h"
#include "UObject/ConstructorHelpers.h"

using namespace CMWorld;

namespace
{
	enum EChunkSection : int32
	{
		SecSolid = 0,   // terrain, trees, rocks, bridges (collision)
		SecDecor = 1,   // water, tall grass, flowers (no collision)
		SecBlock = 2,   // invisible blockers (collision only)
	};

	bool IsWalkableGround(TCHAR T)
	{
		return T == 'G' || T == 'g' || T == 'T' || T == 'S' || T == 'D' || T == 'X' || T == 'E' || T == 'O';
	}

	uint8 PickGrass(int32 VX, int32 VY)
	{
		const float N = CMHash01(VX >> 1, VY >> 1, 0, 11);
		return N < 0.3f ? CMPal::Grass0 : N < 0.6f ? CMPal::Grass1 : N < 0.85f ? CMPal::Grass2 : CMPal::Grass3;
	}

	uint8 PickRock(int32 VX, int32 VY, int32 Z)
	{
		// Diagonal stripes like layered sandstone.
		const int32 Band = ((Z + ((VX + VY) >> 2)) >> 1) & 3;
		static const uint8 Bands[4] = { CMPal::Rock0, CMPal::Rock1, CMPal::Rock2, CMPal::Rock3 };
		return Bands[Band];
	}

	/** Builds the voxel grids for one chunk. Pure data, safe to run off the game thread. */
	struct FChunkBuild
	{
		FIntPoint ChunkTile;            // first tile of the chunk
		FCMVoxelGrid Solid, Decor, Block;
		FCMMeshData SolidMesh, DecorMesh, BlockMesh;
	};

	int32 GroundTop(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY)
	{
		const TCHAR T = Map.TerrainAt(TX, TY);
		const int32 H = Map.HeightAt(TX, TY);
		int32 Top = BaseZ + H * LevelVoxels;

		// Stair tiles: ramp in single-voxel steps between differing neighbors.
		if (T == 'D')
		{
			const int32 HN = Map.HeightAt(TX, TY - 1), HS = Map.HeightAt(TX, TY + 1);
			const int32 HW = Map.HeightAt(TX - 1, TY), HE = Map.HeightAt(TX + 1, TY);
			const bool bNS = IsWalkableGround(Map.TerrainAt(TX, TY - 1)) && IsWalkableGround(Map.TerrainAt(TX, TY + 1)) && FMath::Abs(HN - HS) == 2 && H == (HN + HS) / 2;
			const bool bEW = IsWalkableGround(Map.TerrainAt(TX - 1, TY)) && IsWalkableGround(Map.TerrainAt(TX + 1, TY)) && FMath::Abs(HW - HE) == 2 && H == (HW + HE) / 2;
			if (bNS)
			{
				const float A = BaseZ + (H + (HN - H) * 0.5f) * LevelVoxels;
				const float B = BaseZ + (H + (HS - H) * 0.5f) * LevelVoxels;
				Top = FMath::RoundToInt(FMath::Lerp(A, B, (LY + 0.5f) / TileVoxels));
			}
			else if (bEW)
			{
				const float A = BaseZ + (H + (HW - H) * 0.5f) * LevelVoxels;
				const float B = BaseZ + (H + (HE - H) * 0.5f) * LevelVoxels;
				Top = FMath::RoundToInt(FMath::Lerp(A, B, (LX + 0.5f) / TileVoxels));
			}
		}
		if (T == 'R')
		{
			// Stepped, uneven cliff tops.
			Top += (int32)(CMHash01((TX * TileVoxels + LX) >> 1, (TY * TileVoxels + LY) >> 1, 0, 5) * 2.f);
		}
		return Top;
	}

	void BuildTree(FCMVoxelGrid& G, int32 CX, int32 CY, int32 Z0, uint32 Seed)
	{
		const int32 TrunkH = 5 + (Seed % 2);
		G.Box(CX - 1, CY - 1, Z0, CX, CY, Z0 + TrunkH, CMPal::Trunk);
		const int32 Layers = 4;
		int32 Z = Z0 + 3;
		for (int32 L = 0; L < Layers; ++L)
		{
			const float R = 5.5f - L * 1.2f;
			const int32 LayerH = 5;
			for (int32 DZ = 0; DZ < LayerH; ++DZ)
			{
				const float RR = R * (1.f - DZ / (float)(LayerH + 1));
				for (int32 DY = -6; DY <= 6; ++DY)
					for (int32 DX = -6; DX <= 6; ++DX)
					{
						const float D = FMath::Sqrt(FMath::Square(DX + 0.5f) + FMath::Square(DY + 0.5f));
						if (D <= RR)
						{
							const float N = CMHash01(CX + DX, CY + DY, Z + DZ, Seed);
							G.Set(CX + DX, CY + DY, Z + DZ, N < 0.4f ? CMPal::Pine0 : N < 0.75f ? CMPal::Pine1 : CMPal::Pine2);
						}
					}
			}
			Z += LayerH - 1;
		}
		G.Box(CX - 1, CY - 1, Z, CX, CY, Z + 1, CMPal::Pine1);
	}

	void BuildChunkGrids(const FCMTileMap& Map, FChunkBuild& C)
	{
		const int32 N = ChunkTiles * TileVoxels;
		int32 MaxTop = BaseZ;
		bool bHasTree = false;
		for (int32 TY = C.ChunkTile.Y - 1; TY <= C.ChunkTile.Y + ChunkTiles; ++TY)
			for (int32 TX = C.ChunkTile.X - 1; TX <= C.ChunkTile.X + ChunkTiles; ++TX)
			{
				MaxTop = FMath::Max(MaxTop, BaseZ + Map.HeightAt(TX, TY) * LevelVoxels + 2);
				bHasTree |= Map.TerrainAt(TX, TY) == 'E';
			}
		const int32 SZ = MaxTop + (bHasTree ? 30 : 8);
		C.Solid.Init(N, N, SZ);
		C.Decor.Init(N, N, SZ);
		C.Block.Init(N, N, SZ);

		const int32 OX = C.ChunkTile.X * TileVoxels; // world voxel offset of this chunk
		const int32 OY = C.ChunkTile.Y * TileVoxels;

		// Pass 1: ground columns, water, decoration.
		for (int32 VY = 0; VY < N; ++VY)
		{
			for (int32 VX = 0; VX < N; ++VX)
			{
				const int32 WX = OX + VX, WY = OY + VY;
				// Floor division: the margin ring outside the map has negative coordinates.
				const int32 TX = FMath::FloorToInt((float)WX / TileVoxels), TY = FMath::FloorToInt((float)WY / TileVoxels);
				const int32 LX = WX - TX * TileVoxels, LY = WY - TY * TileVoxels;
				// Out-of-bounds tiles read as rock (TerrainAt/HeightAt), forming a cliff margin around the map.
				const TCHAR T = Map.TerrainAt(TX, TY);

				if (T == 'W' || T == 'B')
				{
					// River bed and water.
					const int32 Bed = BaseZ - 4;
					C.Solid.Box(VX, VY, 0, VX, VY, Bed - 1, CMPal::RiverBed);
					// Foam along banks.
					bool bEdge = false;
					if (LX == 0 && !(Map.TerrainAt(TX - 1, TY) == 'W' || Map.TerrainAt(TX - 1, TY) == 'B')) bEdge = true;
					if (LX == TileVoxels - 1 && !(Map.TerrainAt(TX + 1, TY) == 'W' || Map.TerrainAt(TX + 1, TY) == 'B')) bEdge = true;
					if (LY == 0 && !(Map.TerrainAt(TX, TY - 1) == 'W' || Map.TerrainAt(TX, TY - 1) == 'B')) bEdge = true;
					if (LY == TileVoxels - 1 && !(Map.TerrainAt(TX, TY + 1) == 'W' || Map.TerrainAt(TX, TY + 1) == 'B')) bEdge = true;
					const float WN = CMHash01(WX >> 1, WY >> 2, 0, 3);
					const uint8 Surface = bEdge && WN < 0.7f ? CMPal::Foam : (WN < 0.5f ? CMPal::Water0 : WN < 0.85f ? CMPal::Water1 : CMPal::WaterDeep);
					C.Decor.Box(VX, VY, Bed, VX, VY, BaseZ - 3, CMPal::WaterDeep);
					C.Decor.Set(VX, VY, BaseZ - 2, Surface);

					if (T == 'W')
					{
						C.Block.Box(VX, VY, BaseZ - 1, VX, VY, FMath::Min(BaseZ + 16, C.Block.SZ - 1), 1);
					}
					else
					{
						// Bridge deck: planks run across the direction of travel.
						const bool bAlongX = Map.TerrainAt(TX - 1, TY) == 'B' || Map.TerrainAt(TX + 1, TY) == 'B';
						const int32 Across = bAlongX ? WX : WY;
						const uint8 Plank = (Across % 3 == 2) ? CMPal::WoodDark : ((Across / 3) % 2 ? CMPal::Wood0 : CMPal::Wood1);
						C.Solid.Set(VX, VY, BaseZ - 1, Plank);
						// Rails on the open sides.
						const bool bRailSide = bAlongX
							? ((LY == 0 && Map.TerrainAt(TX, TY - 1) != 'B') || (LY == TileVoxels - 1 && Map.TerrainAt(TX, TY + 1) != 'B'))
							: ((LX == 0 && Map.TerrainAt(TX - 1, TY) != 'B') || (LX == TileVoxels - 1 && Map.TerrainAt(TX + 1, TY) != 'B'));
						if (bRailSide)
						{
							const int32 Along = bAlongX ? WX : WY;
							if (Along % 4 == 0) { C.Solid.Box(VX, VY, BaseZ, VX, VY, BaseZ + 4, CMPal::WoodDark); }
							else { C.Solid.Set(VX, VY, BaseZ + 3, CMPal::Rope); }
							C.Block.Box(VX, VY, BaseZ, VX, VY, BaseZ + 12, 1);
						}
						// Posts under the deck.
						if ((WX % 8 == 0) && (WY % 8 == 0)) { C.Solid.Box(VX, VY, BaseZ - 6, VX, VY, BaseZ - 2, CMPal::WoodDark); }
					}
					continue;
				}

				const int32 Top = GroundTop(Map, TX, TY, LX, LY); // first empty voxel
				for (int32 Z = 0; Z < Top && Z < C.Solid.SZ; ++Z)
				{
					uint8 Col;
					const int32 Depth = Top - 1 - Z;
					if (T == 'R')
					{
						Col = Depth == 0 ? (CMHash01(WX, WY, Z, 7) < 0.5f ? CMPal::Rock1 : CMPal::Rock3) : PickRock(WX, WY, Z);
					}
					else if (T == 'C')
					{
						Col = CMPal::Black;
					}
					else if (Depth == 0)
					{
						switch (T)
						{
						case 'S': case 'X':
						{
							const float S = CMHash01(WX, WY, 0, 17);
							Col = S < 0.04f ? CMPal::Pebble : S < 0.45f ? CMPal::Sand0 : S < 0.8f ? CMPal::Sand1 : CMPal::Sand2;
							break;
						}
						case 'D':
							Col = CMHash01(WX >> 1, WY >> 1, 0, 19) < 0.5f ? CMPal::Path0 : CMPal::Path1;
							break;
						case 'T':
							Col = CMHash01(WX, WY, 0, 23) < 0.5f ? CMPal::GrassDark0 : CMPal::GrassDark2;
							break;
						default:
							Col = PickGrass(WX, WY);
							break;
						}
					}
					else if (Depth <= 2 && T != 'S' && T != 'X')
					{
						Col = (Depth == 1 && (T == 'G' || T == 'g' || T == 'T' || T == 'E' || T == 'O')) ? CMPal::GrassDark1 : CMPal::Dirt0;
					}
					else if (T == 'S' || T == 'X')
					{
						Col = CMPal::Sand1;
					}
					else
					{
						Col = PickRock(WX, WY, Z);
					}
					C.Solid.Set(VX, VY, Z, Col);
				}

				// Cave mouth: dark void with a rock lintel above.
				if (T == 'C')
				{
					C.Solid.Box(VX, VY, Top, VX, VY, Top + 14, LY < 2 ? CMPal::Black : CMPal::Empty);
					C.Solid.Box(VX, VY, Top + 15, VX, VY, Top + 20, PickRock(WX, WY, Top + 15));
					C.Block.Box(VX, VY, Top, VX, VY, Top + 14, 1);
				}

				// Decoration on walkable tiles.
				if (T == 'T')
				{
					const float R = CMHash01(WX, WY, 1, 29);
					if (R < 0.7f)
					{
						const int32 BladeH = 2 + (int32)(CMHash01(WX, WY, 2, 31) * 4.f);
						for (int32 Z = 0; Z < BladeH; ++Z)
						{
							const uint8 Col = Z == BladeH - 1 ? CMPal::GrassTip : (R < 0.35f ? CMPal::GrassDark0 : CMPal::GrassDark1);
							C.Decor.Set(VX, VY, Top + Z, Col);
						}
					}
				}
				else if (T == 'G' || T == 'g')
				{
					const float R = CMHash01(WX, WY, 3, 37);
					const float FlowerChance = T == 'g' ? 0.035f : 0.004f;
					if (R < FlowerChance)
					{
						static const uint8 Flowers[4] = { CMPal::FlowerPink, CMPal::FlowerWhite, CMPal::FlowerYellow, CMPal::FlowerBlue };
						C.Decor.Set(VX, VY, Top, CMPal::GrassDark1);
						C.Decor.Set(VX, VY, Top + 1, Flowers[CMHash(WX, WY, 4, 41) % 4]);
					}
					else if (R < 0.06f)
					{
						C.Decor.Set(VX, VY, Top, CMPal::GrassTip); // short grass tufts
					}
				}
			}
		}

		// Pass 2: trees and boulders (centered on tiles, may spill into neighbors).
		for (int32 TY = C.ChunkTile.Y - 1; TY <= C.ChunkTile.Y + ChunkTiles; ++TY)
		{
			for (int32 TX = C.ChunkTile.X - 1; TX <= C.ChunkTile.X + ChunkTiles; ++TX)
			{
				const TCHAR T = Map.TerrainAt(TX, TY);
				if (T != 'E' && T != 'O') continue;
				const int32 CX = TX * TileVoxels + TileVoxels / 2 - OX;
				const int32 CY = TY * TileVoxels + TileVoxels / 2 - OY;
				const int32 Z0 = BaseZ + Map.HeightAt(TX, TY) * LevelVoxels;
				const uint32 Seed = CMHash(TX, TY, 0, 53);
				if (T == 'E')
				{
					const int32 JX = (int32)(Seed % 3) - 1, JY = (int32)((Seed >> 4) % 3) - 1;
					BuildTree(C.Solid, CX + JX, CY + JY, Z0, Seed);
				}
				else
				{
					FCMVoxelGrid& G = C.Solid;
					for (int32 Z = Z0; Z < Z0 + 5; ++Z)
						for (int32 Y = CY - 4; Y < CY + 4; ++Y)
							for (int32 X = CX - 4; X < CX + 4; ++X)
							{
								const float DX = (X + 0.5f - CX) / 3.6f, DY = (Y + 0.5f - CY) / 3.4f, DZ = (Z + 0.5f - Z0) / 4.5f;
								if (DX * DX + DY * DY + DZ * DZ <= 1.f)
								{
									const float NS = CMHash01(X + OX, Y + OY, Z, Seed);
									G.Set(X, Y, Z, Z >= Z0 + 3 ? CMPal::Stone2 : (NS < 0.5f ? CMPal::Stone0 : CMPal::Stone1));
								}
							}
				}
			}
		}
	}
}

ACMArea::ACMArea()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.f;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	DisplayName = NSLOCTEXT("CM", "Meadow", "Brackenfold Meadow");

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	if (Mat.Succeeded()) { VoxelMaterial = Mat.Object; }

	EnemyClasses.Add(TEXT("Capling"), ACMCapling::StaticClass());
	EnemyClasses.Add(TEXT("Reedskitter"), ACMReedskitter::StaticClass());
	EnemyClasses.Add(TEXT("Shoalcrab"), ACMShoalcrab::StaticClass());
	EnemyClasses.Add(TEXT("Thornhorn"), ACMThornhorn::StaticClass());
	EnemyClasses.Add(TEXT("Mossback"), ACMMossback::StaticClass());
}

bool ACMArea::LoadMap()
{
	Map = FCMTileMap();
	FString Error;
	if (!Map.LoadFromFile(FCMTileMap::MapDataPath(MapName), Error))
	{
		UE_LOG(LogCrystal, Error, TEXT("ACMArea: %s"), *Error);
		return false;
	}
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		if (E.Type == TEXT("Start")) { StartTile = E.Tile; }
	}
	return true;
}

void ACMArea::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
#if WITH_EDITOR
	if (bPreviewInEditor && GetWorld() && !GetWorld()->IsGameWorld())
	{
		bBuilt = false;
		Rebuild();
	}
#endif
}

void ACMArea::Rebuild()
{
	if (!LoadMap()) return;
	BuildChunks();
	BuildBounds();
	bBuilt = true;
}

void ACMArea::BuildChunks()
{
	for (UProceduralMeshComponent* C : ChunkMeshes)
	{
		if (C) { C->DestroyComponent(); }
	}
	ChunkMeshes.Reset();

	// One extra ring of chunks on every side renders a rock margin so no void shows past the map edge.
	const int32 Margin = 1;
	const int32 CX = FMath::DivideAndRoundUp(Map.Width, ChunkTiles) + 2 * Margin;
	const int32 CY = FMath::DivideAndRoundUp(Map.Height, ChunkTiles) + 2 * Margin;
	TArray<FChunkBuild> Builds;
	Builds.SetNum(CX * CY);
	for (int32 Y = 0; Y < CY; ++Y)
		for (int32 X = 0; X < CX; ++X)
			Builds[Y * CX + X].ChunkTile = FIntPoint((X - Margin) * ChunkTiles, (Y - Margin) * ChunkTiles);

	const double T0 = FPlatformTime::Seconds();
	const FCMTileMap& MapRef = Map;
	ParallelFor(Builds.Num(), [&Builds, &MapRef](int32 I)
	{
		FChunkBuild& B = Builds[I];
		BuildChunkGrids(MapRef, B);
		const FVector Origin(0, 0, -BaseZ * VoxelSize);
		CMVoxelMesher::Build(B.Solid, VoxelSize, Origin, B.SolidMesh);
		CMVoxelMesher::Build(B.Decor, VoxelSize, Origin, B.DecorMesh);
		CMVoxelMesher::Build(B.Block, VoxelSize, Origin, B.BlockMesh);
		B.Solid.Data.Empty(); B.Decor.Data.Empty(); B.Block.Data.Empty();
	});

	TArray<FProcMeshTangent> NoTangents;
	for (FChunkBuild& B : Builds)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		Mesh->bUseAsyncCooking = false; // collision must exist before the hero lands
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(FVector(B.ChunkTile.X * TileSize, B.ChunkTile.Y * TileSize, 0));
		Mesh->RegisterComponent();
		Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

		if (!B.SolidMesh.IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(SecSolid, B.SolidMesh.Vertices, B.SolidMesh.Triangles, B.SolidMesh.Normals,
				B.SolidMesh.UVs, B.SolidMesh.Colors, NoTangents, true);
		}
		if (!B.DecorMesh.IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(SecDecor, B.DecorMesh.Vertices, B.DecorMesh.Triangles, B.DecorMesh.Normals,
				B.DecorMesh.UVs, B.DecorMesh.Colors, NoTangents, false);
		}
		if (!B.BlockMesh.IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(SecBlock, B.BlockMesh.Vertices, B.BlockMesh.Triangles, B.BlockMesh.Normals,
				B.BlockMesh.UVs, B.BlockMesh.Colors, NoTangents, true);
			Mesh->SetMeshSectionVisible(SecBlock, false);
		}
		if (VoxelMaterial)
		{
			for (int32 S = 0; S < Mesh->GetNumSections(); ++S) { Mesh->SetMaterial(S, VoxelMaterial); }
		}
		Mesh->SetCastShadow(true);
		ChunkMeshes.Add(Mesh);
	}
	UE_LOG(LogCrystal, Log, TEXT("ACMArea: built %d chunks for '%s' in %.2fs"), Builds.Num(), *MapName, FPlatformTime::Seconds() - T0);
}

void ACMArea::BuildBounds()
{
	for (UBoxComponent* B : BoundsBoxes) { if (B) B->DestroyComponent(); }
	BoundsBoxes.Reset();
	for (auto& Pair : ExitBoxes) { if (Pair.Key) Pair.Key->DestroyComponent(); }
	ExitBoxes.Reset();

	const float W = Map.Width * TileSize, H = Map.Height * TileSize;
	auto AddWall = [this](const FVector& Center, const FVector& Extent)
	{
		UBoxComponent* Box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
		Box->SetupAttachment(Root);
		Box->SetBoxExtent(Extent);
		Box->SetRelativeLocation(Center);
		Box->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Box->SetHiddenInGame(true);
		Box->RegisterComponent();
		BoundsBoxes.Add(Box);
	};
	AddWall(FVector(-50, H / 2, 500), FVector(50, H / 2 + 100, 1000));
	AddWall(FVector(W + 50, H / 2, 500), FVector(50, H / 2 + 100, 1000));
	AddWall(FVector(W / 2, -50, 500), FVector(W / 2 + 100, 50, 1000));
	AddWall(FVector(W / 2, H + 50, 500), FVector(W / 2 + 100, 50, 1000));

	// Exit triggers.
	for (int32 Y = 0; Y < Map.Height; ++Y)
		for (int32 X = 0; X < Map.Width; ++X)
		{
			const TCHAR T = Map.TerrainAt(X, Y);
			if (const FName* Target = Map.Exits.Find(T))
			{
				UBoxComponent* Box = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
				Box->SetupAttachment(Root);
				Box->SetBoxExtent(FVector(40, 40, 120));
				Box->SetRelativeLocation(TileToWorld(FIntPoint(X, Y)) - GetActorLocation() + FVector(0, 0, 100));
				Box->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
				Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
				Box->SetCollisionResponseToAllChannels(ECR_Ignore);
				Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
				Box->SetGenerateOverlapEvents(true);
				Box->OnComponentBeginOverlap.AddDynamic(this, &ACMArea::OnExitOverlap);
				Box->RegisterComponent();
				ExitBoxes.Add(Box, *Target);
			}
		}
}

FVector ACMArea::TileToWorld(FIntPoint Tile) const
{
	const float Z = Map.HeightAt(Tile.X, Tile.Y) * LevelHeight;
	return GetActorLocation() + FVector((Tile.X + 0.5f) * TileSize, (Tile.Y + 0.5f) * TileSize, Z);
}

FIntPoint ACMArea::WorldToTile(const FVector& World) const
{
	const FVector L = World - GetActorLocation();
	return FIntPoint(FMath::FloorToInt(L.X / TileSize), FMath::FloorToInt(L.Y / TileSize));
}

FVector ACMArea::GetPlayerStart() const
{
	return TileToWorld(StartTile) + FVector(0, 0, 100);
}

void ACMArea::BeginPlay()
{
	Super::BeginPlay();
	EnsureBuilt();
	SpawnAll();
}

void ACMArea::SpawnAll()
{
	Slots.Reset();
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		if (!EnemyClasses.Contains(E.Type)) continue;
		FSpawnSlot Slot;
		Slot.Entry = E;
		Slot.Enemy = SpawnEnemy(E);
		Slots.Add(Slot);
	}
}

ACMEnemy* ACMArea::SpawnEnemy(const FCMSpawnEntry& Entry)
{
	const TSubclassOf<ACMEnemy>* Cls = EnemyClasses.Find(Entry.Type);
	if (!Cls || !*Cls || !GetWorld()) return nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	const FVector Loc = TileToWorld(Entry.Tile) + FVector(0, 0, 120);
	const FRotator Rot(0, FMath::RandRange(0, 7) * 45.f, 0);
	ACMEnemy* Enemy = GetWorld()->SpawnActor<ACMEnemy>(*Cls, Loc, Rot, Params);
	if (Enemy) { Enemy->HomeLocation = Loc; }
	return Enemy;
}

void ACMArea::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	if (!World) return;
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Now = World->GetTimeSeconds();
	for (FSpawnSlot& Slot : Slots)
	{
		if (Slot.Enemy.IsValid() && !Slot.Enemy->IsDead()) continue;
		if (Slot.DeadTime < 0.f) { Slot.DeadTime = Now; continue; }
		if (Now - Slot.DeadTime < RespawnDelay) continue;
		if (Slot.Entry.Type == TEXT("Mossback")) continue; // mini-boss stays defeated
		if (Player && FVector::Dist2D(Player->GetActorLocation(), TileToWorld(Slot.Entry.Tile)) < 2000.f) continue;
		Slot.Enemy = SpawnEnemy(Slot.Entry);
		Slot.DeadTime = -1.f;
	}
}

void ACMArea::OnExitOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (!Cast<ACMHero>(OtherActor)) return;
	const FName* Target = ExitBoxes.Find(Cast<UBoxComponent>(OverlappedComp));
	if (!Target) return;
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->TravelToArea(*Target);
	}
}
