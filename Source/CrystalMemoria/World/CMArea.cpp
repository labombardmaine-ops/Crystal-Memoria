#include "World/CMArea.h"
#include "Game/CMGameInstance.h"
#include "CrystalMemoria.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMEnemyTypes.h"
#include "Characters/CMHero.h"
#include "Characters/CMNPC.h"
#include "World/CMMemoryCrystal.h"
#include "Game/CMGameMode.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"
#include "Async/ParallelFor.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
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
		SecBlock = 2,   // (unused: blockers are part of the collision boxes)
	};

	bool IsWalkableGround(TCHAR T)
	{
		return T == 'G' || T == 'g' || T == 'T' || T == 'S' || T == 'D' || T == 'X' || T == 'E' || T == 'O' || T == 'P' || T == 'K';
	}

	/** Tiles drawn as water (bridges and docks are built over water). */
	bool IsWaterish(TCHAR T) { return T == 'W' || T == 'B' || T == 'K'; }

	/** Writes a voxel given in world voxel coordinates into a chunk grid (ignored outside it). */
	struct FWorldGrid
	{
		FCMVoxelGrid& G; int32 OX, OY;
		void Set(int32 WX, int32 WY, int32 Z, uint8 V) const { G.Set(WX - OX, WY - OY, Z, V); }
	};

	/** A plaster-and-timber house with a pitched roof, a recessed door and windows. */
	void BuildHouse(const FWorldGrid& W, const FHouse& Hs)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 Z0 = Hs.GroundZ;
		const int32 WallTop = Z0 + 20;
		const bool bAlongX = (X1 - X0) >= (Y1 - Y0); // ridge runs along the longer side
		static const uint8 Roofs[3][2] = { { CMPal::RoofRed0, CMPal::RoofRed1 }, { CMPal::RoofTeal0, CMPal::RoofTeal1 }, { CMPal::RoofSlate0, CMPal::RoofSlate1 } };
		const uint8* Roof = Roofs[Hs.Style % 3];

		// Walls, timber frame and roof, column by column (roof overhangs the walls by one voxel).
		for (int32 Y = Y0 - 1; Y <= Y1 + 1; ++Y)
		{
			for (int32 X = X0 - 1; X <= X1 + 1; ++X)
			{
				if (X - W.OX < -1 || Y - W.OY < -1 || X - W.OX > W.G.SX || Y - W.OY > W.G.SY) continue;
				const bool bInside = X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1;
				const int32 D = bAlongX ? FMath::Min(Y - (Y0 - 1), (Y1 + 1) - Y) : FMath::Min(X - (X0 - 1), (X1 + 1) - X);
				const int32 RoofZ = WallTop + D;
				if (bInside)
				{
					const bool bShell = X == X0 || X == X1 || Y == Y0 || Y == Y1;
					const bool bCorner = (X <= X0 + 1 || X >= X1 - 1) && (Y <= Y0 + 1 || Y >= Y1 - 1);
					W.Set(X, Y, Z0, CMHash01(X, Y, 0, 71) < 0.5f ? CMPal::Stone0 : CMPal::Stone1); // foundation
					for (int32 Z = Z0 + 1; Z <= RoofZ - 2; ++Z)
					{
						uint8 Col = CMHash01(X >> 1, Y >> 1, Z >> 1, 73) < 0.18f ? CMPal::Plaster1 : CMPal::Plaster0;
						if (bCorner && Z < WallTop) Col = CMPal::WoodDark;
						else if (bShell && Z == WallTop - 1) Col = CMPal::WoodDark;
						W.Set(X, Y, Z, Col);
					}
				}
				W.Set(X, Y, RoofZ - 1, Roof[1]);
				W.Set(X, Y, RoofZ, ((D / 2) & 1) ? Roof[0] : Roof[1]);
			}
		}

		// Face helpers: U runs along a side from its low end, Depth 0 is the outer wall layer.
		auto SideLen = [&](int32 Side) { return Side <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1; };
		auto FaceSet = [&](int32 Side, int32 U, int32 Z, int32 Depth, uint8 V)
		{
			switch (Side)
			{
			case 0: W.Set(X0 + U, Y1 - Depth, Z, V); break;
			case 1: W.Set(X0 + U, Y0 + Depth, Z, V); break;
			case 2: W.Set(X1 - Depth, Y0 + U, Z, V); break;
			default: W.Set(X0 + Depth, Y0 + U, Z, V); break;
			}
		};
		auto Window = [&](int32 Side, int32 C)
		{
			for (int32 Z = Z0 + 6; Z <= Z0 + 12; ++Z)
				for (int32 U = C - 3; U <= C + 3; ++U)
				{
					const bool bFrame = Z == Z0 + 6 || Z == Z0 + 12 || U == C - 3 || U == C + 3;
					if (bFrame) { FaceSet(Side, U, Z, 0, CMPal::WoodDark); continue; }
					FaceSet(Side, U, Z, 0, CMPal::Empty);
					FaceSet(Side, U, Z, 1, (U == C || Z == Z0 + 9) ? CMPal::WoodDark : CMPal::WindowGlass);
				}
		};

		// Door: recessed planks in a dark frame, with a stone step in front.
		const int32 Door = Hs.Door;
		const int32 L = SideLen(Door), C = L / 2;
		for (int32 Z = Z0 + 1; Z <= Z0 + 14; ++Z)
			for (int32 U = C - 4; U <= C + 3; ++U)
			{
				if (U == C - 4 || U == C + 3 || Z == Z0 + 14) { FaceSet(Door, U, Z, 0, CMPal::WoodDark); continue; }
				FaceSet(Door, U, Z, 0, CMPal::Empty);
				FaceSet(Door, U, Z, 1, (U & 1) ? CMPal::Wood0 : CMPal::Wood1);
			}
		FaceSet(Door, C + 1, Z0 + 7, 1, CMPal::Gold);
		for (int32 U = C - 4; U <= C + 3; ++U) { FaceSet(Door, U, Z0, -1, CMPal::Stone2); }
		Window(Door, L / 4);
		Window(Door, L - 1 - L / 4);
		// The camera looks north, so give every house a windowed south face.
		if (Door != 0)
		{
			const int32 LS = SideLen(0);
			Window(0, LS / 3);
			Window(0, LS - 1 - LS / 3);
		}
	}

	/** A small fishing boat with a furled sail, moored on the water. */
	void BuildBoat(const FWorldGrid& W, int32 CX, int32 CY, bool bAlongX)
	{
		auto Put = [&](int32 Lng, int32 Wd, int32 Z, uint8 V)
		{
			if (bAlongX) W.Set(CX - 12 + Lng, CY + Wd, Z, V); else W.Set(CX + Wd, CY - 12 + Lng, Z, V);
		};
		for (int32 Lng = 0; Lng < 24; ++Lng)
		{
			const int32 HW = Lng < 15 ? 5 : FMath::Max(1, 5 - (Lng - 14) / 2); // flat stern, pointed bow
			for (int32 Wd = -HW; Wd < HW; ++Wd)
				for (int32 Z = BaseZ - 3; Z <= BaseZ + 1; ++Z)
				{
					const bool bShell = Wd == -HW || Wd == HW - 1 || Lng == 0 || Lng == 23 || Z == BaseZ - 3;
					if (bShell) { Put(Lng, Wd, Z, Z == BaseZ + 1 ? CMPal::WoodDark : Z == BaseZ ? CMPal::HullRed : CMPal::Wood1); }
					else if (Z == BaseZ - 1) { Put(Lng, Wd, Z, (Lng & 1) ? CMPal::Wood0 : CMPal::Wood1); }
				}
		}
		// Mast with a furled sail and a coil of rope.
		for (int32 Z = BaseZ; Z <= BaseZ + 16; ++Z) { Put(11, 0, Z, CMPal::WoodDark); }
		for (int32 Z = BaseZ + 4; Z <= BaseZ + 13; ++Z)
			for (int32 Lng = 11 - (BaseZ + 13 - Z) / 2; Lng < 11; ++Lng) { Put(Lng, 0, Z, CMPal::Sail); }
		Put(4, -2, BaseZ, CMPal::Rope); Put(5, -2, BaseZ, CMPal::Rope); Put(4, -1, BaseZ, CMPal::Rope);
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
		TArray<TArray<FVector>> CollisionBoxes; // convex boxes covering Solid + Block
	};

	/**
	 * Covers every filled voxel of the grids with as few axis-aligned boxes as possible
	 * (greedy: grow along X, then Y, then Z) and returns each box as 8 corner points.
	 */
	void CollisionBoxesFor(const FCMVoxelGrid& A, const FCMVoxelGrid& B, float VS, const FVector& Origin, TArray<TArray<FVector>>& Out)
	{
		const int32 SX = A.SX, SY = A.SY, SZ = A.SZ;
		TBitArray<> Done(false, SX * SY * SZ);
		auto Filled = [&](int32 X, int32 Y, int32 Z) { return A.Get(X, Y, Z) != 0 || B.Get(X, Y, Z) != 0; };
		auto Idx = [&](int32 X, int32 Y, int32 Z) { return (Z * SY + Y) * SX + X; };
		auto Free = [&](int32 X, int32 Y, int32 Z) { return Filled(X, Y, Z) && !Done[Idx(X, Y, Z)]; };
		for (int32 Z = 0; Z < SZ; ++Z)
			for (int32 Y = 0; Y < SY; ++Y)
				for (int32 X = 0; X < SX; ++X)
				{
					if (!Free(X, Y, Z)) continue;
					int32 X1 = X;
					while (X1 + 1 < SX && Free(X1 + 1, Y, Z)) { ++X1; }
					int32 Y1 = Y;
					for (bool bOk = true; bOk && Y1 + 1 < SY;)
					{
						for (int32 I = X; I <= X1; ++I) { if (!Free(I, Y1 + 1, Z)) { bOk = false; break; } }
						if (bOk) { ++Y1; }
					}
					int32 Z1 = Z;
					for (bool bOk = true; bOk && Z1 + 1 < SZ;)
					{
						for (int32 J = Y; J <= Y1 && bOk; ++J)
							for (int32 I = X; I <= X1; ++I) { if (!Free(I, J, Z1 + 1)) { bOk = false; break; } }
						if (bOk) { ++Z1; }
					}
					for (int32 K = Z; K <= Z1; ++K)
						for (int32 J = Y; J <= Y1; ++J)
							for (int32 I = X; I <= X1; ++I) { Done[Idx(I, J, K)] = true; }
					const FVector P0 = Origin + FVector(X, Y, Z) * VS;
					const FVector P1 = Origin + FVector(X1 + 1, Y1 + 1, Z1 + 1) * VS;
					TArray<FVector>& C = Out.AddDefaulted_GetRef();
					C = { FVector(P0.X, P0.Y, P0.Z), FVector(P1.X, P0.Y, P0.Z), FVector(P1.X, P1.Y, P0.Z), FVector(P0.X, P1.Y, P0.Z),
					      FVector(P0.X, P0.Y, P1.Z), FVector(P1.X, P0.Y, P1.Z), FVector(P1.X, P1.Y, P1.Z), FVector(P0.X, P1.Y, P1.Z) };
				}
	}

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

	/** Voxel extent of a house with room for the roof overhang and the door step. */
	constexpr int32 HousePad = 2;

	/** A house split into its low walls (with collision) and the part above them (hidden when it blocks the view). */
	struct FHouseBuild
	{
		FCMMeshData Walls, Roof;
		TArray<TArray<FVector>> CollisionBoxes; // the whole house (walls, floor and roof)
	};

	/** Floorboards run across the house's long side. */
	bool bAlongXFloor(const FHouse& Hs) { return (Hs.Max.X - Hs.Min.X) < (Hs.Max.Y - Hs.Min.Y); }

	void MeshHouse(const FHouse& Hs, FHouseBuild& Out)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 OX = X0 - HousePad, OY = Y0 - HousePad;
		FCMVoxelGrid G(X1 - X0 + 1 + 2 * HousePad, Y1 - Y0 + 1 + 2 * HousePad, Hs.TopZ + 3);
		BuildHouse(FWorldGrid{ G, OX, OY }, Hs);

		// The cut-away part: the walls above knee height (1 m), the roof and its overhanging eaves.
		// What stays is a low wall ring around a plank floor, so the hero is visible behind the house.
		const int32 WallTop = Hs.GroundZ + 20;
		const int32 CutZ = Hs.GroundZ + 8;
		FCMVoxelGrid WallGrid(G.SX, G.SY, G.SZ), RoofGrid(G.SX, G.SY, G.SZ);
		for (int32 Z = 0; Z < G.SZ; ++Z)
			for (int32 Y = 0; Y < G.SY; ++Y)
				for (int32 X = 0; X < G.SX; ++X)
				{
					uint8 V = G.Get(X, Y, Z);
					if (!V) continue;
					const int32 WX = X + OX, WY = Y + OY;
					const bool bInside = WX >= X0 && WX <= X1 && WY >= Y0 && WY <= Y1;
					const bool bCut = (bInside && Z >= CutZ) || (!bInside && Z >= WallTop - 1);
					if (!bCut && bInside && Z == CutZ - 1)
					{
						const bool bWall = WX <= X0 + 1 || WX >= X1 - 1 || WY <= Y0 + 1 || WY >= Y1 - 1;
						if (!bWall && V != CMPal::Wood0 && V != CMPal::Wood1 && V != CMPal::WoodDark)
						{
							V = ((bAlongXFloor(Hs) ? WY : WX) / 3) & 1 ? CMPal::Wood0 : CMPal::Wood1;
						}
					}
					(bCut ? RoofGrid : WallGrid).Set(X, Y, Z, V);
				}
		const FVector Origin(0, 0, -BaseZ * VoxelSize);
		CMVoxelMesher::Build(WallGrid, VoxelSize, Origin, Out.Walls);
		CMVoxelMesher::Build(RoofGrid, VoxelSize, Origin, Out.Roof);
		CollisionBoxesFor(G, FCMVoxelGrid(), VoxelSize, Origin, Out.CollisionBoxes);
	}

	void BuildChunkGrids(const FCMTileMap& Map, const TArray<FHouse>& Houses, FChunkBuild& C)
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
		int32 SZ = MaxTop + (bHasTree ? 30 : 8);
		const FIntRect ChunkRect(C.ChunkTile - FIntPoint(2, 2), C.ChunkTile + FIntPoint(ChunkTiles + 2, ChunkTiles + 2));
		for (const FCMSpawnEntry& E : Map.Spawns)
		{
			if (E.Type.ToString().StartsWith(TEXT("Boat"))) { SZ = FMath::Max(SZ, BaseZ + 20); }
		}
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

				if (IsWaterish(T))
				{
					// River bed and water.
					const int32 Bed = BaseZ - 4;
					C.Solid.Box(VX, VY, 0, VX, VY, Bed - 1, CMPal::RiverBed);
					// Foam along banks.
					bool bEdge = false;
					if (LX == 0 && !IsWaterish(Map.TerrainAt(TX - 1, TY))) bEdge = true;
					if (LX == TileVoxels - 1 && !IsWaterish(Map.TerrainAt(TX + 1, TY))) bEdge = true;
					if (LY == 0 && !IsWaterish(Map.TerrainAt(TX, TY - 1))) bEdge = true;
					if (LY == TileVoxels - 1 && !IsWaterish(Map.TerrainAt(TX, TY + 1))) bEdge = true;
					const float WN = CMHash01(WX >> 1, WY >> 2, 0, 3);
					const uint8 Surface = bEdge && WN < 0.7f ? CMPal::Foam : (WN < 0.5f ? CMPal::Water0 : WN < 0.85f ? CMPal::Water1 : CMPal::WaterDeep);
					C.Decor.Box(VX, VY, Bed, VX, VY, BaseZ - 3, CMPal::WaterDeep);
					C.Decor.Set(VX, VY, BaseZ - 2, Surface);

					if (T == 'W')
					{
						C.Block.Box(VX, VY, BaseZ - 1, VX, VY, FMath::Min(BaseZ + 16, C.Block.SZ - 1), 1);
					}
					else if (T == 'K')
					{
						// Dock: planks at ground height (walkable, no water blocker), posts down to the bed.
						const bool bAlongX = Map.TerrainAt(TX - 1, TY) == 'K' || Map.TerrainAt(TX + 1, TY) == 'K';
						const int32 Across = bAlongX ? WX : WY;
						const uint8 Plank = (Across % 4 == 3) ? CMPal::WoodDark : ((Across / 4) % 2 ? CMPal::Wood0 : CMPal::Wood1);
						C.Solid.Set(VX, VY, BaseZ - 1, Plank);
						if ((WX % 8 == 0 || WX % 8 == 7) && (WY % 8 == 0 || WY % 8 == 7) && (WX / 8 + WY / 8) % 2 == 0)
						{
							C.Solid.Box(VX, VY, Bed, VX, VY, BaseZ - 2, CMPal::WoodDark);
						}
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
						case 'P': case 'Y':
							// Square stone slabs in a two-grey checker with grout lines.
							Col = (LX == 0 || LY == 0) ? CMPal::Grout : (((TX + TY) & 1) ? CMPal::PlazaA : CMPal::PlazaB);
							break;
						case 'H':
							Col = CMPal::Stone1;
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

				// Fence: a post in the middle of the tile, two rails toward each neighboring fence tile.
				if (T == 'F')
				{
					auto IsFence = [&Map](int32 X, int32 Y) { return Map.TerrainAt(X, Y) == 'F'; };
					const bool bPost = (LX == 3 || LX == 4) && (LY == 3 || LY == 4);
					bool bRail = false;
					if (LY == 3 || LY == 4)
					{
						bRail |= LX >= 4 && IsFence(TX + 1, TY);
						bRail |= LX <= 3 && IsFence(TX - 1, TY);
					}
					if (LX == 3 || LX == 4)
					{
						bRail |= LY >= 4 && IsFence(TX, TY + 1);
						bRail |= LY <= 3 && IsFence(TX, TY - 1);
					}
					if (bPost)
					{
						C.Solid.Box(VX, VY, Top, VX, VY, Top + 4, CMPal::WoodDark);
						C.Solid.Set(VX, VY, Top + 5, CMPal::Wood0);
					}
					else if (bRail)
					{
						C.Solid.Set(VX, VY, Top + 2, CMPal::Wood1);
						C.Solid.Set(VX, VY, Top + 4, CMPal::Wood0);
					}
					if (bPost || bRail) { C.Block.Box(VX, VY, Top, VX, VY, Top + 5, 1); } // low enough to jump over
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

		// Pass 3: boats (they may spill over chunk borders; voxels outside are dropped).
		// Houses are separate meshes (see BuildHouseMeshes) so their roofs can be cut away.
		const FWorldGrid WG{ C.Solid, OX, OY };
		for (const FCMSpawnEntry& E : Map.Spawns)
		{
			const FString Type = E.Type.ToString();
			if (!Type.StartsWith(TEXT("Boat"))) continue;
			if (!ChunkRect.Contains(E.Tile)) continue;
			BuildBoat(WG, E.Tile.X * TileVoxels + TileVoxels / 2, E.Tile.Y * TileVoxels + TileVoxels / 2, Type == TEXT("BoatEW"));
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
	EnemyClasses.Add(TEXT("Tuskboar"), ACMTuskboar::StaticClass());
	EnemyClasses.Add(TEXT("Thornhorn"), ACMTuskboar::StaticClass()); // older map files
	EnemyClasses.Add(TEXT("CrystalSnapper"), ACMCrystalSnapper::StaticClass());
	EnemyClasses.Add(TEXT("Mossback"), ACMCrystalSnapper::StaticClass()); // older map files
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
	FindHouses();
	return true;
}

void ACMArea::FindHouses()
{
	Houses.Reset();
	TArray<bool> Seen;
	Seen.Init(false, Map.Width * Map.Height);
	auto IsRoad = [this](int32 X, int32 Y) { const TCHAR T = Map.TerrainAt(X, Y); return Map.InBounds(X, Y) && (T == 'S' || T == 'D' || T == 'P'); };
	for (int32 Y = 0; Y < Map.Height; ++Y)
		for (int32 X = 0; X < Map.Width; ++X)
		{
			if (Map.TerrainAt(X, Y) != 'H' || Seen[Y * Map.Width + X]) continue;
			// Flood fill one cluster and take its bounding rectangle.
			FHouse Hs;
			Hs.Min = Hs.Max = FIntPoint(X, Y);
			TArray<FIntPoint> Stack = { FIntPoint(X, Y) };
			Seen[Y * Map.Width + X] = true;
			while (Stack.Num())
			{
				const FIntPoint P = Stack.Pop();
				Hs.Min = FIntPoint(FMath::Min(Hs.Min.X, P.X), FMath::Min(Hs.Min.Y, P.Y));
				Hs.Max = FIntPoint(FMath::Max(Hs.Max.X, P.X), FMath::Max(Hs.Max.Y, P.Y));
				for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
				{
					const FIntPoint N = P + D;
					if (Map.InBounds(N.X, N.Y) && !Seen[N.Y * Map.Width + N.X] && Map.TerrainAt(N.X, N.Y) == 'H')
					{
						Seen[N.Y * Map.Width + N.X] = true;
						Stack.Push(N);
					}
				}
			}

			// Door on the side whose middle third is nearest a road (ties: south, east, west).
			// Never north: the camera looks north, so a north door would always face away from it.
			const int32 W = Hs.Max.X - Hs.Min.X + 1, H = Hs.Max.Y - Hs.Min.Y + 1;
			const int32 MX0 = Hs.Min.X + W / 3, MX1 = Hs.Max.X - W / 3, MY0 = Hs.Min.Y + H / 3, MY1 = Hs.Max.Y - H / 3;
			int32 BestDist = 99;
			Hs.Door = 0;
			for (int32 Side = 0; Side < 4; ++Side)
			{
				if (Side == 1) continue;
				const FIntPoint Dir = Side == 0 ? FIntPoint(0, 1) : Side == 1 ? FIntPoint(0, -1) : Side == 2 ? FIntPoint(1, 0) : FIntPoint(-1, 0);
				const bool bHoriz = Side <= 1;
				const int32 A0 = bHoriz ? MX0 : MY0, A1 = bHoriz ? MX1 : MY1;
				for (int32 A = A0; A <= A1; ++A)
				{
					FIntPoint Start = bHoriz ? FIntPoint(A, Side == 0 ? Hs.Max.Y + 1 : Hs.Min.Y - 1)
					                         : FIntPoint(Side == 2 ? Hs.Max.X + 1 : Hs.Min.X - 1, A);
					for (int32 Step = 0; Step < 4; ++Step)
					{
						const FIntPoint P = Start + Dir * Step;
						if (IsRoad(P.X, P.Y))
						{
							if (Step + 1 < BestDist) { BestDist = Step + 1; Hs.Door = Side; }
							break;
						}
					}
				}
			}
			Hs.Style = Houses.Num();
			Hs.GroundZ = BaseZ + Map.HeightAt(Hs.Min.X, Hs.Min.Y) * LevelVoxels;
			const int32 Span = (FMath::Min(W, H) * TileVoxels + 2) / 2;
			Hs.TopZ = Hs.GroundZ + 20 + Span + 1;
			Houses.Add(Hs);
		}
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
	const TArray<FHouse>& HousesRef = Houses;
	ParallelFor(Builds.Num(), [&Builds, &MapRef, &HousesRef](int32 I)
	{
		FChunkBuild& B = Builds[I];
		BuildChunkGrids(MapRef, HousesRef, B);
		const FVector Origin(0, 0, -BaseZ * VoxelSize);
		CMVoxelMesher::Build(B.Solid, VoxelSize, Origin, B.SolidMesh);
		CMVoxelMesher::Build(B.Decor, VoxelSize, Origin, B.DecorMesh);
		CMVoxelMesher::Build(B.Block, VoxelSize, Origin, B.BlockMesh);
		CollisionBoxesFor(B.Solid, B.Block, VoxelSize, Origin, B.CollisionBoxes);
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
		// Collision is a set of boxes built from the voxel grids (Solid + Block). The render
		// triangles are not used: as a trimesh their faces pointed inward for physics, so
		// characters sank through the surface and stood about a meter inside the ground.
		Mesh->bUseComplexAsSimpleCollision = false;
		Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

		if (!B.SolidMesh.IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(SecSolid, B.SolidMesh.Vertices, B.SolidMesh.Triangles, B.SolidMesh.Normals,
				B.SolidMesh.UVs, B.SolidMesh.Colors, NoTangents, false);
		}
		if (!B.DecorMesh.IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(SecDecor, B.DecorMesh.Vertices, B.DecorMesh.Triangles, B.DecorMesh.Normals,
				B.DecorMesh.UVs, B.DecorMesh.Colors, NoTangents, false);
		}
		if (VoxelMaterial)
		{
			for (int32 S = 0; S < Mesh->GetNumSections(); ++S) { Mesh->SetMaterial(S, VoxelMaterial); }
		}
		Mesh->SetCollisionConvexMeshes(B.CollisionBoxes);
		Mesh->SetCastShadow(true);
		ChunkMeshes.Add(Mesh);
	}
	BuildHouseMeshes();
	UE_LOG(LogCrystal, Log, TEXT("ACMArea: built %d chunks and %d houses for '%s' in %.2fs"), Builds.Num(), Houses.Num(), *MapName, FPlatformTime::Seconds() - T0);
}

void ACMArea::BuildHouseMeshes()
{
	for (UProceduralMeshComponent* C : HouseWalls) { if (C) C->DestroyComponent(); }
	for (UProceduralMeshComponent* C : HouseRoofs) { if (C) C->DestroyComponent(); }
	HouseWalls.Reset();
	HouseRoofs.Reset();

	TArray<FHouseBuild> Builds;
	Builds.SetNum(Houses.Num());
	const TArray<FHouse>& HousesRef = Houses;
	ParallelFor(Builds.Num(), [&Builds, &HousesRef](int32 I) { MeshHouse(HousesRef[I], Builds[I]); });

	TArray<FProcMeshTangent> NoTangents;
	auto MakeMesh = [&](const FHouse& Hs, const FCMMeshData& Data, const TArray<TArray<FVector>>* Boxes)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		Mesh->bUseAsyncCooking = false;
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(FVector((Hs.Min.X * TileVoxels - HousePad) * VoxelSize, (Hs.Min.Y * TileVoxels - HousePad) * VoxelSize, 0));
		Mesh->RegisterComponent();
		Mesh->bUseComplexAsSimpleCollision = false;
		Mesh->SetCollisionProfileName(Boxes ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		if (!Data.IsEmpty())
		{
			Mesh->CreateMeshSection_LinearColor(0, Data.Vertices, Data.Triangles, Data.Normals, Data.UVs, Data.Colors, NoTangents, false);
			if (VoxelMaterial) { Mesh->SetMaterial(0, VoxelMaterial); }
			if (Boxes) { Mesh->SetCollisionConvexMeshes(*Boxes); }
		}
		Mesh->SetCastShadow(true);
		return Mesh;
	};
	for (int32 I = 0; I < Builds.Num(); ++I)
	{
		HouseWalls.Add(MakeMesh(Houses[I], Builds[I].Walls, &Builds[I].CollisionBoxes));
		HouseRoofs.Add(MakeMesh(Houses[I], Builds[I].Roof, nullptr));
	}
}

void ACMArea::UpdateRoofCutaway()
{
	const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	const APawn* Hero = PC ? PC->GetPawn() : nullptr;
	if (!Hero || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector HeroLoc = Hero->GetActorLocation();
	const FVector ToCam2D = FVector(Cam.X - HeroLoc.X, Cam.Y - HeroLoc.Y, 0.f).GetSafeNormal();
	const FVector A = GetActorLocation();
	for (int32 I = 0; I < Houses.Num() && I < HouseRoofs.Num(); ++I)
	{
		const FHouse& Hs = Houses[I];
		// The hero stands just behind the house as seen from the camera (any camera yaw),
		// or the camera's line of sight passes through it.
		bool bCut = false;
		for (int32 K = 1; K <= 3 && !bCut; ++K)
		{
			const FIntPoint T = WorldToTile(HeroLoc + ToCam2D * (K * TileSize));
			bCut = T.X >= Hs.Min.X && T.X <= Hs.Max.X && T.Y >= Hs.Min.Y && T.Y <= Hs.Max.Y;
		}
		if (!bCut)
		{
			const FBox Box(A + FVector(Hs.Min.X * TileSize - VoxelSize, Hs.Min.Y * TileSize - VoxelSize, (Hs.GroundZ - BaseZ) * VoxelSize),
			               A + FVector((Hs.Max.X + 1) * TileSize + VoxelSize, (Hs.Max.Y + 1) * TileSize + VoxelSize, (Hs.TopZ + 1 - BaseZ) * VoxelSize));
			for (const float Up : { 0.f, 60.f })
			{
				const FVector P = HeroLoc + FVector(0, 0, Up);
				if (FMath::LineBoxIntersection(Box, Cam, P, P - Cam)) { bCut = true; break; }
			}
		}
		if (UProceduralMeshComponent* Roof = HouseRoofs[I])
		{
			if (Roof->IsVisible() == bCut) { Roof->SetVisibility(!bCut); }
		}
	}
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

FVector ACMArea::GetPlayerStart(FName FromArea) const
{
	if (!FromArea.IsNone())
	{
		if (const FCMSpawnEntry* E = Map.FindSpawn(FName(*(TEXT("Entry_") + FromArea.ToString()))))
		{
			return TileToWorld(E->Tile) + FVector(0, 0, 100);
		}
	}
	return TileToWorld(StartTile) + FVector(0, 0, 100);
}

void ACMArea::BeginPlay()
{
	Super::BeginPlay();
	EnsureBuilt();
	SpawnAll();
	if (Houses.Num() > 0)
	{
		GetWorldTimerManager().SetTimer(RoofTimer, this, &ACMArea::UpdateRoofCutaway, 0.1f, true);
	}
}

void ACMArea::SpawnTownFolk()
{
	UWorld* World = GetWorld();
	if (!World) return;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	int32 VillagerIndex = 0;
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		const FString Type = E.Type.ToString();
		if (!Type.StartsWith(TEXT("NPC_"))) continue;
		const FName RoleName(*Type.RightChop(4));
		const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile) + FVector(0, 0, 92));
		if (ACMNPC* NPC = World->SpawnActorDeferred<ACMNPC>(ACMNPC::StaticClass(), T, this, nullptr, Params.SpawnCollisionHandlingOverride))
		{
			NPC->NPCRole = RoleName;
			NPC->Variant = RoleName == TEXT("Villager") ? VillagerIndex++ : 0;
			NPC->FinishSpawning(T);
		}
	}
	for (int32 Y = 0; Y < Map.Height; ++Y)
		for (int32 X = 0; X < Map.Width; ++X)
		{
			if (Map.TerrainAt(X, Y) == 'Y')
			{
				World->SpawnActor<ACMMemoryCrystal>(ACMMemoryCrystal::StaticClass(), TileToWorld(FIntPoint(X, Y)), FRotator::ZeroRotator, Params);
			}
		}
}

void ACMArea::SpawnAll()
{
	SpawnTownFolk();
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
	// Mini-bosses stay beaten, also after loading a file.
	if (const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		const FName Flag = Entry.Type == TEXT("Mossback") ? FName(TEXT("CrystalSnapper")) : Entry.Type;
		if (GI->DefeatedBosses.Contains(Flag)) return nullptr;
	}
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
		if (Slot.Entry.Type == TEXT("CrystalSnapper") || Slot.Entry.Type == TEXT("Mossback")) continue; // mini-boss stays defeated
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
