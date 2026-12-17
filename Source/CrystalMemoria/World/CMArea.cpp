#include "World/CMArea.h"
#include "World/CMLayout.h"

static TAutoConsoleVariable<int32> CVarUnderlay(TEXT("cm.World.Underlay"), 1, TEXT("A ground-coloured skin under land tiles so surface cracks show earth, not sky (read when an area builds)."));
static TAutoConsoleVariable<int32> CVarTreeCrowns(TEXT("cm.Tree.Crowns"), 1, TEXT("v0.7.8: broadleaf crowns as their own rustling meshes (0 = built into the terrain as before, for comparisons). Read when an area loads."));
static TAutoConsoleVariable<int32> CVarGrassTufts(TEXT("cm.Grass.Tufts"), 1, TEXT("v0.7.8: little patches of single grass blades on the grass (0 = off, for before/after pictures)."));
#include "Game/CMSfx.h"
#include "Game/CMMusic.h"
#include "Game/CMGameInstance.h"
#include "Game/CMGameInstance.h"
#include "CrystalMemoria.h"
#include "Voxel/CMVoxelMesher.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMEnemyTypes.h"
#include "Characters/CMSlime.h"
#include "Characters/CMHero.h"
#include "Characters/CMNPC.h"
#include "World/CMDayNight.h"
#include "World/CMMemoryCrystal.h"
#include "World/CMChest.h"
#include "World/CMProps.h"
#include "World/CMShardCluster.h"
#include "World/CMLife.h"
#include "World/CMArena.h"
#include "World/CMTunnel.h"
#include "World/CMForge.h"
#include "World/CMChimneySmoke.h"
#include "World/CMTownProps.h"
#include "World/CMThicket.h"
#include "World/CMSea.h"
#include "World/CMWorldMap.h"
#include "Async/Async.h"
#include "PhysicsEngine/BodySetup.h"
#include "HAL/IConsoleManager.h"
#include "World/CMWaterfall.h"
#include "Combat/CMPickup.h"
#include "Effects/CMVoxelFX.h"
#include "EngineUtils.h"
#include "Game/CMGameMode.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Async/ParallelFor.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "Engine/CollisionProfile.h"
#include "UObject/ConstructorHelpers.h"

using namespace CMWorld;

static TAutoConsoleVariable<int32> CVarCullHidden(TEXT("cm.Mesh.CullHidden"), 1, TEXT("v0.8.0: leave out terrain faces nobody can see (the walls at the seams between chunks and the chunks' undersides). 0 builds them as before; takes effect on chunks built afterwards."));
static TAutoConsoleVariable<int32> CVarStreamRadius(TEXT("cm.Stream.Radius"), 4, TEXT("v0.7.9: terrain chunks (16 m each) kept built around the hero, in every direction."));
static TAutoConsoleVariable<float> CVarStreamBudget(TEXT("cm.Stream.BudgetMs"), 2.f, TEXT("v0.7.9: game-thread milliseconds a frame spent putting newly built chunks into the world."));
static TAutoConsoleVariable<int32> CVarStreamLog(TEXT("cm.Stream.Log"), 0, TEXT("v0.7.9: 1 logs the chunk streaming totals every few seconds."));

namespace
{

	enum EChunkSection : int32
	{
		SecSolid = 0,   // terrain, trees, rocks, bridges (collision)
		SecDecor = 1,   // water, tall grass, flowers (no collision)
		SecBlock = 2,   // (unused: blockers are part of the collision boxes)
		SecWater = 3,   // translucent water surface and waterfalls (M_VoxelWater)
		SecSway = 4,    // v0.8.0: blade tufts, ferns, reeds, cattails and tiny flowers that lean as you brush by (M_VoxelSway)
	};



	bool IsWalkableGround(TCHAR T)
	{
		return T == 'G' || T == 'g' || T == 'T' || T == 'S' || T == 'N' || T == 'D' || T == 'X' || T == 'E' || T == 'O' || T == 'P' || T == 'K' || T == 'w' || T == 'U' || T == 'Z' || T == 'V';
	}

	/**
	 * A run of ramp tiles: 'U' is a smooth dirt slope, 'Z' a flight of wooden stairs. The run goes
	 * along one axis, from the walkable tile before it (height HA) to the one after it (HB).
	 */
	struct FRamp
	{
		bool bNS = true;
		int32 R0 = 0, R1 = 0;   // first and last tile of the run along the axis
		float A = 0.f, B = 0.f; // surface height in voxels at the start edge and the end edge
		/** Surface height (voxels) at a position along the axis, in world voxels. */
		float At(float AlongVoxel) const
		{
			const float P = FMath::Clamp((AlongVoxel - R0 * TileVoxels) / ((R1 - R0 + 1) * TileVoxels), 0.f, 1.f);
			return FMath::Lerp(A, B, P);
		}
		/** v0.8.0: the same with eased ends, so a dirt slope rolls out of the ground and into it. */
		float AtSmooth(float AlongVoxel) const
		{
			const float P = FMath::Clamp((AlongVoxel - R0 * TileVoxels) / ((R1 - R0 + 1) * TileVoxels), 0.f, 1.f);
			// Half eased, half straight: smoother ends, and never far from the walking line.
			return FMath::Lerp(A, B, FMath::Lerp(P, P * P * (3.f - 2.f * P), 0.6f));
		}
	};

	bool RampAt(const FCMTileMap& Map, int32 TX, int32 TY, FRamp& Out)
	{
		const TCHAR T = Map.TerrainAt(TX, TY);
		if (T != 'U' && T != 'Z') return false;
		const bool bNSRun = Map.TerrainAt(TX, TY - 1) == T || Map.TerrainAt(TX, TY + 1) == T;
		const bool bEWRun = Map.TerrainAt(TX - 1, TY) == T || Map.TerrainAt(TX + 1, TY) == T;
		const int32 DNS = FMath::Abs(Map.HeightAt(TX, TY - 1) - Map.HeightAt(TX, TY + 1));
		const int32 DEW = FMath::Abs(Map.HeightAt(TX - 1, TY) - Map.HeightAt(TX + 1, TY));
		// A wide flight is a run in one direction and neighbours in the other: go by the heights.
		bool bNS;
		if (bNSRun != bEWRun) { bNS = bNSRun; }
		else { bNS = DNS >= DEW; }
		if (bNSRun && bEWRun)
		{
			// Inside a block of ramp tiles: follow the axis whose far ends differ in height.
			int32 Y0 = TY, Y1 = TY, X0 = TX, X1 = TX;
			while (TY - Y0 < 16 && Map.TerrainAt(TX, Y0 - 1) == T) { --Y0; }
			while (Y1 - TY < 16 && Map.TerrainAt(TX, Y1 + 1) == T) { ++Y1; }
			while (TX - X0 < 16 && Map.TerrainAt(X0 - 1, TY) == T) { --X0; }
			while (X1 - TX < 16 && Map.TerrainAt(X1 + 1, TY) == T) { ++X1; }
			// Only ends you can walk onto count: a ramp beside a cliff runs toward the cliff top, not into the rock.
			auto EndDiff = [&](int32 AX, int32 AY, int32 BX, int32 BY)
			{
				if (!IsWalkableGround(Map.TerrainAt(AX, AY)) || !IsWalkableGround(Map.TerrainAt(BX, BY))) return -1;
				return FMath::Abs(Map.HeightAt(AX, AY) - Map.HeightAt(BX, BY));
			};
			bNS = EndDiff(TX, Y0 - 1, TX, Y1 + 1) >= EndDiff(X0 - 1, TY, X1 + 1, TY);
		}
		Out.bNS = bNS;
		const int32 C = bNS ? TY : TX;
		auto TAt = [&](int32 I) { return bNS ? Map.TerrainAt(TX, I) : Map.TerrainAt(I, TY); };
		auto HAt = [&](int32 I) { return bNS ? Map.HeightAt(TX, I) : Map.HeightAt(I, TY); };
		Out.R0 = C; Out.R1 = C;
		while (C - Out.R0 < 16 && TAt(Out.R0 - 1) == T) { --Out.R0; }
		while (Out.R1 - C < 16 && TAt(Out.R1 + 1) == T) { ++Out.R1; }
		Out.A = BaseZ + HAt(Out.R0 - 1) * LevelVoxels;
		Out.B = BaseZ + HAt(Out.R1 + 1) * LevelVoxels;
		return true;
	}

	/** Tiles drawn as water (bridges and docks are built over water). */
	bool IsWaterish(TCHAR T) { return T == 'W' || T == 'w' || T == 'B' || T == 'K'; }

	/** Distance in voxels from a voxel of a water tile to the nearest bank (capped at 24). */
	float WaterDistance(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY)
	{
		const float PX = TX * TileVoxels + LX + 0.5f, PY = TY * TileVoxels + LY + 0.5f;
		float Best = 24.f;
		for (int32 DY = -3; DY <= 3; ++DY)
			for (int32 DX = -3; DX <= 3; ++DX)
			{
				if (IsWaterish(Map.TerrainAt(TX + DX, TY + DY))) continue;
				const float X0 = (TX + DX) * TileVoxels, Y0 = (TY + DY) * TileVoxels;
				const float QX = FMath::Max3(X0 - PX, 0.f, PX - (X0 + TileVoxels));
				const float QY = FMath::Max3(Y0 - PY, 0.f, PY - (Y0 + TileVoxels));
				Best = FMath::Min(Best, FMath::Sqrt(QX * QX + QY * QY));
			}
		return Best;
	}

	/** Distance in voxels from a land voxel to the nearest water tile (only checks one tile around; 99 if none). */
	float BankDistance(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY)
	{
		const float PX = TX * TileVoxels + LX + 0.5f, PY = TY * TileVoxels + LY + 0.5f;
		float Best = 99.f;
		for (int32 DY = -1; DY <= 1; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				const TCHAR N = Map.TerrainAt(TX + DX, TY + DY);
				if (N != 'W' && N != 'w') continue;
				const float X0 = (TX + DX) * TileVoxels, Y0 = (TY + DY) * TileVoxels;
				const float QX = FMath::Max3(X0 - PX, 0.f, PX - (X0 + TileVoxels));
				const float QY = FMath::Max3(Y0 - PY, 0.f, PY - (Y0 + TileVoxels));
				Best = FMath::Min(Best, FMath::Sqrt(QX * QX + QY * QY));
			}
		return Best;
	}

	/** Distance in voxels from a voxel to the nearest tile (one tile around) whose terrain is in Chars; 99 if none. */
	float DistToTerrain(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY, const TCHAR* Chars)
	{
		const float PX = TX * TileVoxels + LX + 0.5f, PY = TY * TileVoxels + LY + 0.5f;
		float Best = 99.f;
		for (int32 DY = -1; DY <= 1; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				if (!FCString::Strchr(Chars, Map.TerrainAt(TX + DX, TY + DY))) continue;
				if (Map.HeightAt(TX + DX, TY + DY) != Map.HeightAt(TX, TY)) continue;
				const float X0 = (TX + DX) * TileVoxels, Y0 = (TY + DY) * TileVoxels;
				const float QX = FMath::Max3(X0 - PX, 0.f, PX - (X0 + TileVoxels));
				const float QY = FMath::Max3(Y0 - PY, 0.f, PY - (Y0 + TileVoxels));
				Best = FMath::Min(Best, FMath::Sqrt(QX * QX + QY * QY));
			}
		return Best;
	}

	/** v0.8.0: smooth value noise over world voxels (0..1), cells of NoiseCell voxels. */
	float SmoothNoise(int32 WX, int32 WY, int32 NoiseCell, uint32 Seed)
	{
		const int32 CX = FMath::FloorToInt((float)WX / NoiseCell), CY = FMath::FloorToInt((float)WY / NoiseCell);
		const float FX = (WX - CX * NoiseCell + 0.5f) / NoiseCell, FY = (WY - CY * NoiseCell + 0.5f) / NoiseCell;
		const float SX = FX * FX * (3.f - 2.f * FX), SY = FY * FY * (3.f - 2.f * FY);
		const float A = CMHash01(CX, CY, 0, Seed), B = CMHash01(CX + 1, CY, 0, Seed), C = CMHash01(CX, CY + 1, 0, Seed), D = CMHash01(CX + 1, CY + 1, 0, Seed);
		return FMath::Lerp(FMath::Lerp(A, B, SX), FMath::Lerp(C, D, SX), SY);
	}

	/**
	 * v0.8.0 (Matt: dirt paths should feel more natural): where a path's edge runs. A slow wobble
	 * so the edge meanders instead of following the tiles: the path is a little narrower in places
	 * and spills a little onto the grass in others. Returns an offset in voxels (-1 .. 3).
	 */
	float PathWobble(int32 WX, int32 WY)
	{
		return SmoothNoise(WX, WY, 7, 401) * 2.8f + SmoothNoise(WX, WY, 3, 403) * 1.2f - 1.f;
	}

	/**
	 * True for a rock tile at the head of a river: water flows out of its south face.
	 * v0.8: a map that lists "Waterfall <x> <y>" spawns gets falls on exactly those rock tiles (so
	 * a cliff that simply meets the sea stays rock); other maps find them as before.
	 */
	bool IsWaterfallSource(const FCMTileMap& Map, int32 TX, int32 TY)
	{
		if (!Map.InBounds(TX, TY)) return false;
		if (Map.TerrainAt(TX, TY) != 'R' || (Map.TerrainAt(TX, TY + 1) != 'W' && Map.TerrainAt(TX, TY + 1) != 'w')) return false;
		static const FName FallSpawn(TEXT("Waterfall"));
		bool bListed = false;
		for (const FCMSpawnEntry& E : Map.Spawns)
		{
			if (E.Type != FallSpawn) continue;
			if (E.Tile == FIntPoint(TX, TY)) return true;
			bListed = true;
		}
		if (bListed) return false;
		// A bank beside a river that widens is not where it starts.
		if (IsWaterish(Map.TerrainAt(TX - 1, TY)) || IsWaterish(Map.TerrainAt(TX + 1, TY))) return false;
		for (int32 Y = TY; Y >= FMath::Min(TY, 0) - 1 && Y >= TY - 12; --Y)
		{
			if (IsWaterish(Map.TerrainAt(TX, Y))) return false;
		}
		return TY + 1 <= 8; // only rivers entering from the map's north cliffs
	}

	/**
	 * v0.7.8: where each waterfall's water comes from, chosen to suit the spot:
	 *  - Spring: the water wells out of rounded mouths in the rock face below the top (wide falls
	 *    get several mouths side by side), with wet dark stone, a stone lip and moss around them.
	 *  - Pond: a small spring-fed pond on the cliff top runs in a channel to the lip (narrow falls
	 *    with rock of the same height behind them).
	 *  - Cascade: a tall fall split in two: water wells out of a mouth in a set-back upper face,
	 *    drops into a plunge pool on a ledge, and spills over the ledge into the pool below.
	 * Heights are in voxels above the area's base (BaseZ).
	 */
	enum class EFallStyle : uint8 { Spring, Pond, Cascade };
	struct FFallPlan
	{
		int32 X0 = 0, X1 = 0, TY = 0;
		int32 TopR = 0, PoolR = 0;     // the cliff top, the water it lands in
		EFallStyle Style = EFallStyle::Spring;
		int32 LedgeR = 0;              // cascade: the ledge pool's surface (first empty voxel above the ledge)
		int32 FaceLY = TileVoxels;     // the face the mouth is in: the tile edge, or the set-back upper face
		int32 MouthR = 0;              // the mouth's floor (the water flows out on top of it)
		int32 MouthH = 0;              // the tallest mouth opening
		int32 Width() const { return (X1 - X0 + 1) * TileVoxels; }
	};

	bool FallPlanAt(const FCMTileMap& Map, int32 TX, int32 TY, FFallPlan& Out)
	{
		if (!IsWaterfallSource(Map, TX, TY)) return false;
		const int32 H = Map.HeightAt(TX, TY);
		int32 X0 = TX, X1 = TX;
		while (IsWaterfallSource(Map, X0 - 1, TY) && Map.HeightAt(X0 - 1, TY) == H) { --X0; }
		while (IsWaterfallSource(Map, X1 + 1, TY) && Map.HeightAt(X1 + 1, TY) == H) { ++X1; }
		FFallPlan P;
		P.X0 = X0; P.X1 = X1; P.TY = TY;
		P.TopR = H * LevelVoxels;
		P.PoolR = Map.HeightAt(X0, TY + 1) * LevelVoxels;
		const int32 W = X1 - X0 + 1, Drop = H - Map.HeightAt(X0, TY + 1);
		bool bRockBehind = true;
		for (int32 X = X0; X <= X1; ++X) { bRockBehind &= Map.TerrainAt(X, TY - 1) == 'R' && Map.HeightAt(X, TY - 1) == H; }
		if (W >= 2 && W <= 3 && Drop >= 7) { P.Style = EFallStyle::Cascade; }
		else if (W == 1 && Drop >= 5 && bRockBehind && TY >= 1) { P.Style = EFallStyle::Pond; }
		else { P.Style = EFallStyle::Spring; }
		const int32 D = P.TopR - P.PoolR;
		if (P.Style == EFallStyle::Cascade)
		{
			P.LedgeR = P.PoolR + D / 2;
			P.FaceLY = TileVoxels / 2;
			P.MouthH = FMath::Clamp((P.TopR - P.LedgeR) / 3, 3, 5);
			P.MouthR = P.TopR - 2 - P.MouthH;
		}
		else if (P.Style == EFallStyle::Spring)
		{
			P.MouthH = FMath::Clamp(D / 3, 3, 6);
			P.MouthR = P.TopR - 2 - P.MouthH;
		}
		Out = P;
		return true;
	}

	/** How tall the mouth opening is at voxel RX across the fall (0 where there is rock). */
	int32 FallMouthHeight(const FFallPlan& P, int32 RX)
	{
		const int32 Inner = P.Width() - 4;
		if (Inner <= 0 || RX < 2 || RX >= P.Width() - 2) return 0;
		// Wide falls get several mouths, about 12 voxels each, with 2-voxel pillars between.
		const int32 N = FMath::Max(1, FMath::RoundToInt(Inner / 14.f));
		const float Seg = (Inner + 2.f) / N;
		const float U = (RX - 2 + 1.f) / Seg;
		const int32 K = FMath::Min(N - 1, FMath::FloorToInt(U));
		const float Local = (RX - 2 + 1.f) - K * Seg; // 0 .. Seg
		const float Open = Seg - (N > 1 ? 2.f : 0.f);
		if (Local < 0.5f || Local > Open + 0.5f) return 0;
		const float V = (Local - 0.5f) / FMath::Max(1.f, Open) * 2.f - 1.f; // -1 .. 1 across this mouth
		const float Arch = FMath::Sqrt(FMath::Max(0.f, 1.f - V * V));
		return FMath::Max(1, FMath::RoundToInt(P.MouthH * (0.35f + 0.65f * Arch)));
	}

	/** Writes a voxel given in world voxel coordinates into a chunk grid (ignored outside it). */
	struct FWorldGrid
	{
		FCMVoxelGrid& G; int32 OX, OY;
		void Set(int32 WX, int32 WY, int32 Z, uint8 V) const { G.Set(WX - OX, WY - OY, Z, V); }
		uint8 Get(int32 WX, int32 WY, int32 Z) const { return G.Get(WX - OX, WY - OY, Z); }
	};

	void DecorateInteriorPieces(const FWorldGrid& W, const FHouse& Hs);

	/**
	 * v0.8: shop rooms keep two clear tiles (16 voxels) between the back wall's fittings (shelves,
	 * or the forge) and the counter; the keeper stands in the middle of that aisle.
	 */
	int32 ShopBackDepth(const FHouse& Hs) { return Hs.Shop == 2 ? 5 : 2; }
	int32 ShopCounterY(const FHouse& Hs)
	{
		const int32 IY0 = Hs.Min.Y * TileVoxels + 2, IY1 = (Hs.Max.Y + 1) * TileVoxels - 3;
		return FMath::Min(IY0 + ShopBackDepth(Hs) + 16, IY1 - 19); // at least ~2.4 tiles stay on the customers' side
	}

	/** v0.8: coursed stone for the stone stairs' parapets. */
	uint8 StoneParapet(int32 WX, int32 WY, int32 Z)
	{
		return Z % 3 == 2 ? CMPal::Grout : (CMHash01((WX + WY) / 4, Z / 3, 0, 27) < 0.5f ? CMPal::Stone0 : CMPal::Stone1);
	}

	/**
	 * Furnishes a house, then checks that the hero can walk from the door to the middle of the
	 * room (homes) or to the front of the counter (shops), logging any house where it can't.
	 */
	void DecorateInterior(const FWorldGrid& W, const FHouse& Hs)
	{
		DecorateInteriorPieces(W, Hs);
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 IX0 = X0 + 2, IX1 = X1 - 2, IY0 = Y0 + 2, IY1 = Y1 - 2;
		const int32 F = Hs.GroundZ + 1, IW = IX1 - IX0 + 1, ID = IY1 - IY0 + 1;
		// A floor cell is open when nothing stands on it up to hero height; the hero is about
		// 5 voxels wide, so a cell counts as walkable with a clear 5 x 5 around it.
		TArray<uint8> Open; Open.SetNumZeroed(IW * ID);
		for (int32 Y = IY0; Y <= IY1; ++Y)
			for (int32 X = IX0; X <= IX1; ++X)
			{
				bool bFree = true;
				for (int32 Z = F; Z <= F + 9 && bFree; ++Z) { bFree = W.Get(X, Y, Z) == 0; }
				Open[(Y - IY0) * IW + (X - IX0)] = bFree;
			}
		auto Walk = [&](int32 X, int32 Y)
		{
			for (int32 J = -2; J <= 2; ++J) for (int32 I = -2; I <= 2; ++I)
			{
				const int32 AX = FMath::Clamp(X + I, IX0, IX1), AY = FMath::Clamp(Y + J, IY0, IY1);
				if (!Open[(AY - IY0) * IW + (AX - IX0)]) return false;
			}
			return true;
		};
		const int32 L = Hs.Door <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1, C = L / 2;
		const FIntPoint Start = Hs.Door == 0 ? FIntPoint(X0 + C, IY1 - 2) : Hs.Door == 1 ? FIntPoint(X0 + C, IY0 + 2) : Hs.Door == 2 ? FIntPoint(IX1 - 2, Y0 + C) : FIntPoint(IX0 + 2, Y0 + C);
		const FIntPoint Goal = Hs.Shop != 0 ? FIntPoint((IX0 + IX1) / 2, ShopCounterY(Hs) + 7) : FIntPoint((IX0 + IX1) / 2, (IY0 + IY1) / 2);
		TBitArray<> Seen(false, IW * ID);
		TArray<FIntPoint> Q;
		if (Walk(Start.X, Start.Y)) { Q.Add(Start); Seen[(Start.Y - IY0) * IW + (Start.X - IX0)] = true; }
		bool bReached = false;
		for (int32 H = 0; H < Q.Num() && !bReached; ++H)
		{
			const FIntPoint P = Q[H];
			const int32 Tol = Hs.Shop != 0 ? 4 : 9; // homes: up to the table in the middle
			if (FMath::Abs(P.X - Goal.X) <= Tol && FMath::Abs(P.Y - Goal.Y) <= Tol) { bReached = true; break; }
			for (const FIntPoint D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1) })
			{
				const FIntPoint N = P + D;
				if (N.X < IX0 || N.X > IX1 || N.Y < IY0 || N.Y > IY1) continue;
				const int32 Idx = (N.Y - IY0) * IW + (N.X - IX0);
				if (Seen[Idx] || !Walk(N.X, N.Y)) continue;
				Seen[Idx] = true; Q.Add(N);
			}
		}
		if (bReached) { UE_LOG(LogCrystal, Log, TEXT("House at (%d, %d): clear path from the door inside"), Hs.Min.X, Hs.Min.Y); }
		else { UE_LOG(LogCrystal, Warning, TEXT("House at (%d, %d) door %d: NO clear path from the door to the %s"), Hs.Min.X, Hs.Min.Y, Hs.Door, Hs.Shop != 0 ? TEXT("counter") : TEXT("middle of the room")); }
	}

	/**
	 * v0.8 pass 2: how high the roof stands over a column of a house (voxels above the wall top),
	 * for every roof shape. Out: which way the shingle courses run there (bRidgeX: the ridge runs
	 * along X), whether the column is on a gable end, and the half-span of the roof face.
	 */
	int32 RoofRise(const FHouse& Hs, int32 X, int32 Y, bool& bRidgeX, bool& bGableEnd, int32& MaxD)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const bool bAlongX = (X1 - X0) >= (Y1 - Y0);
		const int32 DY = FMath::Min(Y - (Y0 - 1), (Y1 + 1) - Y), DX = FMath::Min(X - (X0 - 1), (X1 + 1) - X);
		const int32 MaxY = ((Y1 + 1) - (Y0 - 1)) / 2, MaxX = ((X1 + 1) - (X0 - 1)) / 2;
		bRidgeX = bAlongX;
		int32 D = bAlongX ? DY : DX;
		MaxD = bAlongX ? MaxY : MaxX;
		bGableEnd = bAlongX ? (X == X0 - 1 || X == X1 + 1) : (Y == Y0 - 1 || Y == Y1 + 1);
		if (Hs.RoofShape == 1)
		{
			// Hip: every side slopes in.
			const int32 DE = bAlongX ? DX : DY;
			if (DE < D) { D = DE; bRidgeX = !bAlongX; }
			bGableEnd = false;
		}
		else if (Hs.RoofShape == 2 && bAlongX && (Hs.Door == 0 || Hs.Door == 1))
		{
			// A front gable over the door: a cross roof with its ridge running out to the door side.
			const int32 Mid = (X0 + X1) / 2;
			const int32 HW = FMath::Clamp((X1 - X0) / 5, 6, MaxY - 4);
			const bool bFront = Hs.Door == 0 ? Y >= (Y0 + Y1) / 2 : Y <= (Y0 + Y1) / 2;
			if (bFront && X >= Mid - HW - 1 && X <= Mid + HW + 1)
			{
				const int32 DC = FMath::Min(X - (Mid - HW - 1), (Mid + HW + 1) - X);
				if (DC > D) { D = DC; bRidgeX = false; MaxD = HW + 1; bGableEnd = Hs.Door == 0 ? Y == Y1 + 1 : Y == Y0 - 1; }
			}
		}
		else if (Hs.RoofShape == 3 && bAlongX)
		{
			// Wings: lower cross-gabled wings at both ends of a tall hall.
			const int32 WW = FMath::Max(16, (X1 - X0 + 3) / 4);
			const int32 WA = X <= X0 - 1 + WW ? X0 - 1 : (X >= X1 + 1 - WW ? X1 + 1 - WW : INT32_MIN);
			if (WA != INT32_MIN)
			{
				D = FMath::Min(X - WA, WA + WW - X);
				bRidgeX = false; MaxD = WW / 2;
				bGableEnd = Y == Y0 - 1 || Y == Y1 + 1;
			}
		}
		return D;
	}

	/** v0.8 pass 2: the chimney's footprint corner (world voxels) and its top, for a house with smoke. */
	FIntVector ChimneyAt(const FHouse& Hs)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const bool bAlongX = (X1 - X0) >= (Y1 - Y0);
		// Part way down the back slope, toward one end, so it stands clear of the ridge line.
		const int32 CX = bAlongX ? X0 + (X1 - X0) * 3 / 4 - 2 : (X0 + X1) / 2 - 6;
		const int32 CY = bAlongX ? (Y0 + Y1) / 2 - 7 : Y0 + (Y1 - Y0) / 4;
		int32 Top = 0;
		for (int32 Y = CY; Y < CY + 4; ++Y)
			for (int32 X = CX; X < CX + 4; ++X)
			{
				bool bR, bG; int32 M;
				Top = FMath::Max(Top, Hs.GroundZ + HouseWallH + RoofRise(Hs, X, Y, bR, bG, M));
			}
		return FIntVector(CX, CY, FMath::Min(Top + 5, Hs.TopZ + 2));
	}

	/** A plaster-and-timber house with a pitched roof, a recessed door and windows. */
	void BuildHouse(const FWorldGrid& W, const FHouse& Hs)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 Z0 = Hs.GroundZ;
		const int32 WallTop = Z0 + HouseWallH;
		const bool bAlongX = (X1 - X0) >= (Y1 - Y0); // ridge runs along the longer side
		static const uint8 Roofs[3][2] = { { CMPal::RoofRed0, CMPal::RoofRed1 }, { CMPal::RoofTeal0, CMPal::RoofTeal1 }, { CMPal::RoofSlate0, CMPal::RoofSlate1 } };
		const uint8 MapRoof[2] = { Hs.Roof0, Hs.Roof1 };
		const uint8* Roof = Hs.Roof0 ? MapRoof : Roofs[Hs.Style % 3]; // v0.8: the map names the color

		// Walls, timber frame and roof, column by column (roof overhangs the walls by one voxel).
		for (int32 Y = Y0 - 1; Y <= Y1 + 1; ++Y)
		{
			for (int32 X = X0 - 1; X <= X1 + 1; ++X)
			{
				if (X - W.OX < -1 || Y - W.OY < -1 || X - W.OX > W.G.SX || Y - W.OY > W.G.SY) continue;
				const bool bInside = X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1;
				bool bRidgeX = bAlongX, bGable = false; int32 MaxD = 0;
				const int32 D = RoofRise(Hs, X, Y, bRidgeX, bGable, MaxD);
				const int32 RoofZ = WallTop + D;
				// Half-timbering: posts every 12 voxels, rails at sill and mid height, braces in the upper panels.
				auto TimberAt = [&](int32 U, int32 Z) -> bool
				{
					if (!Hs.bTimber) return false;
					const int32 Hh = Z - Z0, Uu = ((U % 12) + 12) % 12;
					if (Uu == 0 || Hh == 1 || Hh == 11) return true;
					if (Hh > 11 && Hh < HouseWallH - 1) { return Uu == Hh - 11 || Uu == 23 - Hh; }
					return Z >= WallTop && (Uu == 6 || Z == WallTop);
				};
				if (bInside)
				{
					// Hollow: walls two voxels thick around a plank floor.
					const bool bOuter = X == X0 || X == X1 || Y == Y0 || Y == Y1;
					const bool bShell = X <= X0 + 1 || X >= X1 - 1 || Y <= Y0 + 1 || Y >= Y1 - 1;
					const bool bCorner = (X <= X0 + 1 || X >= X1 - 1) && (Y <= Y0 + 1 || Y >= Y1 - 1);
					if (bShell)
					{
						W.Set(X, Y, Z0, CMHash01(X, Y, 0, 71) < 0.5f ? CMPal::Stone0 : CMPal::Stone1); // foundation
						for (int32 Z = Z0 + 1; Z <= RoofZ - 2; ++Z)
						{
							uint8 Col = CMHash01(X >> 1, Y >> 1, Z >> 1, 73) < 0.18f ? CMPal::Plaster1 : CMPal::Plaster0;
							if (bCorner && bOuter && Z < WallTop) Col = CMPal::WoodDark;
							else if (Z == WallTop - 1) Col = CMPal::WoodDark;
							else if (bOuter && TimberAt((X == X0 || X == X1) ? Y : X, Z)) Col = CMPal::WoodDark;
							W.Set(X, Y, Z, Col);
						}
					}
					else
					{
						W.Set(X, Y, Z0, ((bAlongX ? X : Y) / 3) & 1 ? CMPal::Wood0 : CMPal::Wood1); // floorboards
						// Wings: close the hall's gable ends over the wing roofs (above the ceiling only).
						if (Hs.RoofShape == 3 && bAlongX)
						{
							const int32 WW = FMath::Max(16, (X1 - X0 + 3) / 4);
							if (X == X0 + WW || X == X1 - WW)
							{
								const int32 HallZ = WallTop + FMath::Min(Y - (Y0 - 1), (Y1 + 1) - Y);
								for (int32 Z = WallTop; Z <= HallZ - 2; ++Z) { W.Set(X, Y, Z, TimberAt(Y, Z) ? CMPal::WoodDark : CMPal::Plaster0); }
							}
						}
					}
				}
				W.Set(X, Y, RoofZ - 1, Roof[1]);
				// Shingles: courses two voxels deep up the slope, each course split into tiles four
				// voxels wide, staggered half a tile course to course. The seams between tiles are
				// left open down to the darker underlayer, so they read as real gaps.
				{
					const int32 A = bRidgeX ? X : Y;
					const int32 Course = D / 2;
					const int32 Shift = (Course & 1) * 2;
					const int32 Tile = (A + Shift + 64) / 4, Pos = (A + Shift + 64) % 4;
					const bool bSeam = Pos == 0 && !bGable && D < MaxD - 1 && D > 0;
					if (!bSeam)
					{
						const float Hh = CMHash01(Tile, Course, Hs.Min.X + Hs.Min.Y * 31, 57);
						W.Set(X, Y, RoofZ, Hh < 0.62f ? Roof[0] : Roof[1]);
					}
				}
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
			for (int32 Z = Z0 + 7; Z <= Z0 + 14; ++Z)
				for (int32 U = C - 3; U <= C + 3; ++U)
				{
					const bool bFrame = Z == Z0 + 7 || Z == Z0 + 14 || U == C - 3 || U == C + 3;
					if (bFrame) { FaceSet(Side, U, Z, 0, CMPal::WoodDark); continue; }
					FaceSet(Side, U, Z, 0, CMPal::Empty);
					FaceSet(Side, U, Z, 1, (U == C || Z == Z0 + 10) ? CMPal::WoodDark : CMPal::WindowGlass);
				}
		};

		// Doorway: an open frame (1 m wide, 2.4 m tall) with the plank door swung in against the
		// wall, and a stone step in front.
		const int32 Door = Hs.Door;
		const int32 L = SideLen(Door), C = L / 2;
		for (int32 Z = Z0 + 1; Z <= Z0 + 20; ++Z)
			for (int32 U = C - 5; U <= C + 4; ++U)
			{
				const bool bFrame = U == C - 5 || U == C + 4 || Z == Z0 + 20;
				FaceSet(Door, U, Z, 0, bFrame ? CMPal::WoodDark : CMPal::Empty);
				FaceSet(Door, U, Z, 1, bFrame ? CMPal::WoodDark : CMPal::Empty);
			}
		for (int32 U = C - 4; U <= C + 3; ++U) { FaceSet(Door, U, Z0, 0, CMPal::Stone2); FaceSet(Door, U, Z0, 1, CMPal::Stone2); }
		for (int32 Z = Z0 + 1; Z <= Z0 + 19; ++Z)
			for (int32 Dp = 2; Dp <= 9; ++Dp)
			{
				const bool bEdge = Z == Z0 + 1 || Z == Z0 + 19 || Dp == 9;
				FaceSet(Door, C + 4, Z, Dp, bEdge ? CMPal::WoodDark : ((Dp & 1) ? CMPal::Wood0 : CMPal::Wood1));
			}
		FaceSet(Door, C + 3, Z0 + 10, 8, CMPal::Gold);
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
		// v0.8 pass 2: a stone stoop with a step and two short newel posts at the door.
		if (Hs.bSteps)
		{
			for (int32 Dp = -1; Dp >= -4; --Dp)
				for (int32 U = C - 8; U <= C + 7; ++U) { FaceSet(Door, U, Z0, Dp, (U + Dp) & 1 ? CMPal::Stone2 : CMPal::Stone1); }
			for (const int32 U : { C - 8, C + 7 })
				for (int32 Z = Z0 + 1; Z <= Z0 + 4; ++Z) { FaceSet(Door, U, Z, -4, Z == Z0 + 4 ? CMPal::Stone2 : CMPal::Stone0); }
		}
		// v0.8 pass 2: a stone chimney stack where the map shows smoke.
		if (Hs.bSmoke)
		{
			const FIntVector Ch = ChimneyAt(Hs);
			for (int32 Z = WallTop - 2; Z <= Ch.Z; ++Z)
				for (int32 Y = Ch.Y; Y < Ch.Y + 4; ++Y)
					for (int32 X = Ch.X; X < Ch.X + 4; ++X)
					{
						const bool bRim = X == Ch.X || X == Ch.X + 3 || Y == Ch.Y || Y == Ch.Y + 3;
						if (Z == Ch.Z && !bRim) { W.Set(X, Y, Z, CMPal::Black); continue; }
						W.Set(X, Y, Z, Z >= Ch.Z - 1 ? CMPal::Stone2 : (CMHash01(X, Y, Z / 2, 79) < 0.5f ? CMPal::Stone0 : CMPal::Stone1));
					}
		}
	}

	/** Whether a home's layout is mirrored (bed on the east wall). Shared with the hidden chest. */
	bool HouseMirror(const FHouse& Hs)
	{
		const uint32 Seed = (uint32)(Hs.Min.X * 73856093 ^ Hs.Min.Y * 19349663);
		bool bMirror = CMHash01((int32)(Seed & 0xffff), (int32)(Seed >> 16), 1, 211) < 0.5f;
		if (Hs.Door == 2) { bMirror = false; }
		else if (Hs.Door == 3) { bMirror = true; }
		return bMirror;
	}

	/** The hidden chest's corner in a home: the south corner on the side away from the bed, x0..x0+5, y0..y0+8. */
	FIntPoint HiddenChestCorner(const FHouse& Hs)
	{
		const int32 IX0 = Hs.Min.X * TileVoxels + 2, IX1 = (Hs.Max.X + 1) * TileVoxels - 3, IY1 = (Hs.Max.Y + 1) * TileVoxels - 3;
		return FIntPoint(HouseMirror(Hs) ? IX0 : IX1 - 5, IY1 - 8);
	}

	/**
	 * Furniture for a house, written into its own grid (it never fades). Homes get a bed, a
	 * kitchen corner with a stove, a table with food, shelves, pictures, rugs, plants and
	 * barrels, varied by the house; shops get a counter, wares and a place for the keeper.
	 */
	void DecorateInteriorPieces(const FWorldGrid& W, const FHouse& Hs)
	{
		using namespace CMPal;
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 IX0 = X0 + 2, IX1 = X1 - 2, IY0 = Y0 + 2, IY1 = Y1 - 2; // inside the walls
		const int32 F = Hs.GroundZ + 1;                                     // first voxel above the floor
		const int32 IW = IX1 - IX0 + 1, ID = IY1 - IY0 + 1;
		const uint32 Seed = (uint32)(Hs.Min.X * 73856093 ^ Hs.Min.Y * 19349663);
		auto Rnd = [Seed](int32 K) { return CMHash01((int32)(Seed & 0xffff), (int32)(Seed >> 16), K, 211); };
		// Mirror the layout so neighbouring houses differ, but keep the bed on the wall away from a
		// side door so it never blocks the way in.
		bool bMirror = Rnd(1) < 0.5f;
		if (Hs.Door == 2) { bMirror = false; }
		else if (Hs.Door == 3) { bMirror = true; }

		TBitArray<> Used(false, IW * ID);
		auto IsFree = [&](int32 AX0, int32 AY0, int32 AX1, int32 AY1)
		{
			if (AX0 < IX0 || AY0 < IY0 || AX1 > IX1 || AY1 > IY1) return false;
			for (int32 Y = AY0; Y <= AY1; ++Y) for (int32 X = AX0; X <= AX1; ++X) { if (Used[(Y - IY0) * IW + (X - IX0)]) return false; }
			return true;
		};
		auto Reserve = [&](int32 AX0, int32 AY0, int32 AX1, int32 AY1)
		{
			for (int32 Y = FMath::Max(AY0, IY0); Y <= FMath::Min(AY1, IY1); ++Y)
				for (int32 X = FMath::Max(AX0, IX0); X <= FMath::Min(AX1, IX1); ++X) { Used[(Y - IY0) * IW + (X - IX0)] = true; }
		};
		auto Box = [&](int32 AX0, int32 AY0, int32 AZ0, int32 AX1, int32 AY1, int32 AZ1, uint8 V)
		{
			for (int32 Z = FMath::Min(AZ0, AZ1); Z <= FMath::Max(AZ0, AZ1); ++Z)
				for (int32 Y = FMath::Min(AY0, AY1); Y <= FMath::Max(AY0, AY1); ++Y)
					for (int32 X = FMath::Min(AX0, AX1); X <= FMath::Max(AX0, AX1); ++X) { W.Set(X, Y, Z, V); }
		};
		// Mirrors X across the room so neighbouring houses differ.
		auto MX = [&](int32 X) { return bMirror ? IX0 + IX1 - X : X; };

		// Keep the doorway and a path into the room clear.
		{
			const int32 L = Hs.Door <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1, C = L / 2;
			switch (Hs.Door)
			{
			case 0: Reserve(X0 + C - 7, IY1 - 13, X0 + C + 6, IY1); break;
			case 1: Reserve(X0 + C - 7, IY0, X0 + C + 6, IY0 + 13); break;
			case 2: Reserve(IX1 - 13, Y0 + C - 7, IX1, Y0 + C + 6); break;
			default: Reserve(IX0, Y0 + C - 7, IX0 + 13, Y0 + C + 6); break;
			}
		}

		// --- Pieces ---
		auto Barrel = [&](int32 X, int32 Y)
		{
			for (int32 Z = F; Z <= F + 6; ++Z)
				for (int32 J = 0; J < 4; ++J) for (int32 I = 0; I < 4; ++I)
				{
					if ((I == 0 || I == 3) && (J == 0 || J == 3)) continue;
					const bool bBand = Z == F + 1 || Z == F + 5;
					W.Set(X + I, Y + J, Z, bBand ? Iron : (Z == F + 6 ? WoodDark : (((I + J) & 1) ? Wood0 : Wood1)));
				}
			Reserve(X, Y, X + 3, Y + 3);
		};
		auto Crate = [&](int32 X, int32 Y, int32 Z)
		{
			for (int32 K = 0; K < 4; ++K) for (int32 J = 0; J < 4; ++J) for (int32 I = 0; I < 4; ++I)
			{
				const int32 Edges = (I == 0 || I == 3) + (J == 0 || J == 3) + (K == 0 || K == 3);
				W.Set(X + I, Y + J, Z + K, Edges >= 2 ? ChestWoodDark : ChestWood);
			}
			Reserve(X, Y, X + 3, Y + 3);
		};
		auto Plant = [&](int32 X, int32 Y)
		{
			Box(X, Y, F, X + 2, Y + 2, F + 2, Clay);
			Box(X, Y, F + 2, X + 2, Y + 2, F + 2, ClayDark);
			W.Set(X + 1, Y + 1, F + 2, Dirt1);
			for (int32 Z = F + 3; Z <= F + 7; ++Z)
				for (int32 J = -1; J <= 3; ++J) for (int32 I = -1; I <= 3; ++I)
				{
					const float D = FVector2D(I - 1.f, J - 1.f).Size() + FMath::Abs(Z - (F + 5)) * 0.7f;
					if (D < 2.3f && CMHash01(X + I, Y + J, Z, 223) < 0.85f) { W.Set(X + I, Y + J, Z, CMHash01(X + I, Y + J, Z, 227) < 0.5f ? Leaf0 : Leaf1); }
				}
			Reserve(X - 1, Y - 1, X + 3, Y + 3);
		};
		auto Food = [&](int32 X, int32 Y, int32 Z, int32 K)
		{
			switch (K % 4)
			{
			case 0: Box(X, Y, Z, X + 1, Y, Z, Bread); break;
			case 1: W.Set(X, Y, Z, Apple); W.Set(X + 1, Y, Z, Apple); W.Set(X, Y + 1, Z, PotionGreen); break;
			case 2: Box(X, Y, Z, X + 1, Y + 1, Z, Cheese); break;
			default: W.Set(X, Y, Z, Clay); W.Set(X, Y, Z + 1, Clay); break; // a mug
			}
		};
		auto Table = [&](int32 X, int32 Y, int32 TW, int32 TD)
		{
			for (int32 Z = F; Z <= F + 4; ++Z)
			{
				W.Set(X, Y, Z, WoodDark); W.Set(X + TW - 1, Y, Z, WoodDark);
				W.Set(X, Y + TD - 1, Z, WoodDark); W.Set(X + TW - 1, Y + TD - 1, Z, WoodDark);
			}
			Box(X, Y, F + 5, X + TW - 1, Y + TD - 1, F + 5, Wood1);
			Box(X + 1, Y + 1, F + 6, X + 2, Y + 2, F + 6, Linen); // a plate
			Food(X + 1, Y + 1, F + 7, (int32)(Rnd(7) * 4.f));
			Food(X + TW - 3, Y + TD - 3, F + 6, (int32)(Rnd(8) * 4.f) + 1);
			Reserve(X, Y, X + TW - 1, Y + TD - 1);
		};
		auto Chair = [&](int32 X, int32 Y, int32 BackDY)
		{
			for (int32 Z = F; Z <= F + 1; ++Z) { W.Set(X, Y, Z, WoodDark); W.Set(X + 2, Y, Z, WoodDark); W.Set(X, Y + 2, Z, WoodDark); W.Set(X + 2, Y + 2, Z, WoodDark); }
			Box(X, Y, F + 2, X + 2, Y + 2, F + 2, Wood0);
			const int32 BY = BackDY < 0 ? Y : Y + 2;
			Box(X, BY, F + 3, X + 2, BY, F + 5, Wood0);
			Reserve(X, Y, X + 2, Y + 2);
		};
		// Along the door's wall: the doorway's span, widened by a tile each side. Wall decor never
		// goes there, so nothing hangs over or beside the way in.
		auto NearDoor = [&](int32 X, int32 Y, int32 DX, int32 DY, int32 Len)
		{
			const int32 L = Hs.Door <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1, C = L / 2;
			const int32 DoorLo = (Hs.Door <= 1 ? X0 : Y0) + C - 6 - TileVoxels, DoorHi = (Hs.Door <= 1 ? X0 : Y0) + C + 5 + TileVoxels;
			bool bOnDoorWall = false;
			if (DY == 0) { bOnDoorWall = (Hs.Door == 0 && Y >= IY1) || (Hs.Door == 1 && Y <= IY0); }
			else { bOnDoorWall = (Hs.Door == 2 && X >= IX1) || (Hs.Door == 3 && X <= IX0); }
			if (!bOnDoorWall) return false;
			const int32 A0 = DY == 0 ? X : Y, A1 = A0 + Len - 1;
			return A1 >= DoorLo && A0 <= DoorHi;
		};
		auto Picture = [&](int32 X, int32 Y, int32 DX, int32 DY, int32 Z, int32 K)
		{
			// On a wall: X/Y is the left end, (DX, DY) runs along the wall. 6 wide, 5 tall.
			// Next to the door it slides along the wall to the far side, or is left out.
			if (NearDoor(X, Y, DX, DY, 6))
			{
				const int32 Far = DY == 0 ? (X < (IX0 + IX1) / 2 ? IX1 - 8 : IX0 + 3) : (Y < (IY0 + IY1) / 2 ? IY1 - 8 : IY0 + 3);
				if (DY == 0) { X = Far; } else { Y = Far; }
				if (NearDoor(X, Y, DX, DY, 6)) return;
			}
			for (int32 V = 0; V < 5; ++V)
				for (int32 U = 0; U < 6; ++U)
				{
					const bool bFrame = U == 0 || U == 5 || V == 0 || V == 4;
					uint8 C = bFrame ? (K & 1 ? Gold : WoodDark) : (V >= 3 ? Painting0 : (V == 2 ? (K & 2 ? Painting1 : Pine1) : Grass1));
					if (!bFrame && U == 3 + (K & 1) && V == 3) C = FlowerYellow; // the sun
					W.Set(X + U * DX, Y + U * DY, Z + V, C);
				}
		};
		auto Rug = [&](int32 AX0, int32 AY0, int32 AX1, int32 AY1, uint8 Edge, uint8 Field)
		{
			const int32 CX = (AX0 + AX1) / 2, CY = (AY0 + AY1) / 2;
			for (int32 Y = AY0; Y <= AY1; ++Y)
				for (int32 X = AX0; X <= AX1; ++X)
				{
					const bool bEdge = X == AX0 || X == AX1 || Y == AY0 || Y == AY1;
					const bool bDiamond = FMath::Abs(X - CX) + FMath::Abs(Y - CY) == 3;
					W.Set(X, Y, F - 1, bEdge ? Edge : (bDiamond ? RugGold : Field));
				}
		};
		auto Shelf = [&](int32 AX0, int32 AX1, int32 Y, int32 DY, bool bPotions)
		{
			// Against a north or south wall; DY points into the room. Boards at three heights.
			for (int32 Z = F; Z <= F + 15; ++Z) { W.Set(AX0, Y, Z, WoodDark); W.Set(AX1, Y, Z, WoodDark); W.Set(AX0, Y + DY, Z, WoodDark); W.Set(AX1, Y + DY, Z, WoodDark); }
			for (const int32 BZ : { F + 4, F + 9, F + 14 })
			{
				Box(AX0, Y, BZ, AX1, Y + DY, BZ, Wood1);
				for (int32 X = AX0 + 1; X < AX1; ++X)
				{
					const float R = CMHash01(X, Y, BZ, 229);
					if (bPotions)
					{
						if ((X & 1) == 0) { const uint8 C = R < 0.4f ? PotionRed : R < 0.7f ? PotionBlue : PotionGreen; W.Set(X, Y, BZ + 1, C); W.Set(X, Y, BZ + 2, C); W.Set(X, Y, BZ + 3, Cork); }
					}
					else if (R < 0.6f)
					{
						const uint8 C = R < 0.2f ? BookRed : R < 0.4f ? BookBlue : BookGreen;
						Box(X, Y, BZ + 1, X, Y, BZ + 3, C);
					}
					else if (R < 0.75f) { W.Set(X, Y, BZ + 1, Clay); W.Set(X, Y, BZ + 2, Clay); }
				}
			}
			Reserve(AX0, FMath::Min(Y, Y + DY), AX1, FMath::Max(Y, Y + DY));
		};
		auto Bed = [&](int32 X, int32 Y, uint8 Blanket)
		{
			// Head against the north wall at Y; 7 wide, 13 long.
			Box(X, Y, F, X + 6, Y + 12, F + 1, Wood0);
			Box(X, Y, F, X + 6, Y, F + 6, WoodDark);          // headboard
			Box(X, Y + 12, F, X + 6, Y + 12, F + 3, WoodDark); // footboard
			Box(X + 1, Y + 1, F + 2, X + 5, Y + 11, F + 2, Linen);
			Box(X + 1, Y + 1, F + 3, X + 5, Y + 2, F + 3, Linen); // pillow
			Box(X, Y + 4, F + 3, X + 6, Y + 11, F + 3, Blanket);
			Box(X, Y + 4, F + 2, X, Y + 11, F + 2, Blanket); Box(X + 6, Y + 4, F + 2, X + 6, Y + 11, F + 2, Blanket);
			Reserve(X, Y, X + 6, Y + 12);
		};
		auto Stove = [&](int32 X, int32 Y)
		{
			// Against the north wall: a stone range with a fire, a pot of soup and a pipe to the roof.
			Box(X, Y, F, X + 5, Y + 4, F + 6, Stone1);
			Box(X, Y, F + 6, X + 5, Y + 4, F + 6, RockDark);
			Box(X + 1, Y + 4, F + 1, X + 4, Y + 4, F + 3, Black);
			W.Set(X + 2, Y + 4, F + 1, FireOrange); W.Set(X + 3, Y + 4, F + 1, FireYellow); W.Set(X + 2, Y + 3, F + 2, FireRed);
			Box(X + 1, Y + 1, F + 7, X + 3, Y + 3, F + 8, SteelShade);
			W.Set(X + 2, Y + 2, F + 8, Soup);
			Box(X + 4, Y, F + 7, X + 5, Y + 1, Hs.GroundZ + HouseWallH + 1, Iron);
			Reserve(X, Y, X + 5, Y + 4);
		};
		auto Counter = [&](int32 AX0, int32 AX1, int32 Y)
		{
			// Three deep, a meter tall, with a front of dark panels.
			Box(AX0, Y, F, AX1, Y + 2, F + 6, Wood0);
			for (int32 X = AX0; X <= AX1; X += 4) { Box(X, Y + 2, F, X, Y + 2, F + 6, WoodDark); }
			Box(AX0, Y, F + 7, AX1, Y + 2, F + 7, Wood1);
			Reserve(AX0, Y, AX1, Y + 2);
		};

		const uint8 Blankets[4] = { ClothBlue, ClothRed, ClothGreen, ClothPurple };
		if (Hs.Shop != 0)
		{
			// --- Shop: a counter across the room, the keeper behind it, wares on the back wall. ---
			// v0.8: two clear tiles between the back wall's fittings and the counter.
			const int32 CY = ShopCounterY(Hs);
			Counter(IX0 + 5, IX1 - 5, CY);
			Reserve(IX0, IY0, IX1, CY - 1); // the keeper's side stays clear except for the back wall
			const int32 KX = (IX0 + IX1) / 2; // the keeper stands at Hs.KeeperVoxel (set in FindHouses)
			if (Hs.Shop == 1)
			{
				Shelf(IX0, IX0 + 12, IY0, 1, true);
				Shelf(IX1 - 12, IX1, IY0, 1, true);
				// On the counter: potions, a brass scale and a ledger.
				for (int32 I = 0; I < 3; ++I) { const uint8 C = I == 0 ? PotionRed : I == 1 ? PotionBlue : PotionGreen; W.Set(IX0 + 8 + I * 2, CY + 1, F + 8, C); W.Set(IX0 + 8 + I * 2, CY + 1, F + 9, Cork); }
				Box(IX1 - 10, CY + 1, F + 8, IX1 - 8, CY + 1, F + 8, Gold); W.Set(IX1 - 9, CY + 1, F + 9, GoldDark);
				Box(KX + 2, CY, F + 8, KX + 4, CY + 1, F + 8, BookRed);
				Barrel(IX0, IY1 - 3); Crate(IX0 + 5, IY1 - 3, F); Crate(IX0 + 5, IY1 - 3, F + 4);
				Plant(IX1 - 3, IY1 - 3);
			}
			else
			{
				// Weapon rack: swords and shields hung on the back wall, an anvil and a mannequin in leather.
				for (int32 I = 0; I < 4; ++I)
				{
					const int32 X = IX0 + 3 + I * 3;
					Box(X, IY0, F + 6, X, IY0, F + 14, Steel); W.Set(X, IY0, F + 15, Steel);
					Box(X - 1, IY0, F + 5, X + 1, IY0, F + 5, I == 3 ? Gold : SteelShade);
					Box(X, IY0, F + 2, X, IY0, F + 4, Leather);
				}
				for (int32 I = 0; I < 2; ++I)
				{
					const int32 CXs = IX1 - 5 - I * 9, CZ = F + 11;
					for (int32 V = -3; V <= 3; ++V) for (int32 U = -3; U <= 3; ++U)
					{
						const float D = FVector2D(U, V).Size();
						if (D > 3.4f) continue;
						W.Set(CXs + U, IY0, CZ + V, I == 0 ? (D > 2.5f ? Wood0 : (D > 1.6f ? Gold : HeroShieldFace)) : (D > 2.5f ? SteelShade : (U == 0 || V == 0 ? Steel : Wood1)));
					}
				}
				// Rack rails either side of the forge's hearth (v0.7.1; the forge is its own actor).
				Box(IX0, IY0 + 1, F + 4, KX - 10, IY0 + 1, F + 4, WoodDark);
				Box(KX + 10, IY0 + 1, F + 4, IX1, IY0 + 1, F + 4, WoodDark);
				Reserve(KX - 9, IY0, KX + 9, IY0 + 4);
				// Anvil beside the hearth, against the back wall (v0.8: out of the keeper's aisle).
				Box(KX + 12, IY0 + 2, F, KX + 14, IY0 + 3, F + 2, Iron);
				Box(KX + 11, IY0 + 2, F + 3, KX + 15, IY0 + 3, F + 4, SteelShade);
				// Mannequin wearing leather armor, near the door side.
				const int32 MXp = IX0 + 2, MYp = IY1 - 6;
				Box(MXp + 1, MYp + 1, F, MXp + 1, MYp + 1, F + 6, WoodDark);
				Box(MXp, MYp, F + 7, MXp + 3, MYp + 2, F + 12, Leather);
				Box(MXp, MYp, F + 9, MXp + 3, MYp + 2, F + 9, LeatherDark);
				Box(MXp + 1, MYp, F + 13, MXp + 2, MYp + 2, F + 14, Wood1);
				Reserve(MXp, MYp, MXp + 3, MYp + 2);
				Barrel(IX1 - 3, IY1 - 3);
				// Spears standing in the barrel.
				for (int32 I = 0; I < 3; ++I) { Box(IX1 - 2 + (I & 1), IY1 - 2 + I / 2, F + 7, IX1 - 2 + (I & 1), IY1 - 2 + I / 2, F + 15, WoodDark); W.Set(IX1 - 2 + (I & 1), IY1 - 2 + I / 2, F + 16, Steel); }
				Crate(IX1 - 8, IY1 - 3, F);
			}
			// A picture on a side wall.
			Picture(IX0, IY0 + 14, 0, 1, F + 10, (int32)(Rnd(3) * 4.f));
			return;
		}

		// --- v0.8: the inn and the tavern & trading company: big public rooms. ---
		if (Hs.Interior == InteriorInn || Hs.Interior == InteriorTavern)
		{
			const bool bInn = Hs.Interior == InteriorInn;
			const int32 MidX = (IX0 + IX1) / 2;
			auto Stool = [&](int32 X, int32 Y)
			{
				W.Set(X, Y, F, WoodDark); W.Set(X + 1, Y + 1, F, WoodDark);
				Box(X, Y, F + 1, X + 1, Y + 1, F + 2, Wood0);
				Reserve(X, Y, X + 1, Y + 1);
			};
			if (bInn)
			{
				// Guest beds along the west part of the north wall, with linen screens between them.
				int32 Bi = 0;
				for (int32 X = IX0 + 1; X + 6 <= MidX - 4; X += 11, ++Bi)
				{
					Bed(X, IY0, Blankets[Bi & 3]);
					if (X + 8 <= MidX - 4) { for (int32 Y = IY0; Y <= IY0 + 12; ++Y) for (int32 Z = F; Z <= F + 9; ++Z) { W.Set(X + 8, Y, Z, (Z == F + 9 || Y == IY0 + 12) ? WoodDark : Linen); } Reserve(X + 8, IY0, X + 8, IY0 + 12); }
				}
				// The hearth and the kitchen in the east; the innkeeper's bar in front of them.
				Stove(IX1 - 5, IY0);
				Shelf(IX1 - 22, IX1 - 8, IY0, 1, false);
				Counter(MidX + 4, IX1 - 6, IY0 + 16);
				for (int32 X = MidX + 6; X + 3 <= IX1 - 8; X += 6) { Barrel(X, IY0 + 6); }
				for (int32 X = MidX + 5; X + 1 <= IX1 - 6; X += 5) { Stool(X, IY0 + 21); }
			}
			else
			{
				// The tavern: a long bar across the north with barrels and bottles behind it.
				Counter(IX0 + 6, MidX + 8, IY0 + 14);
				for (int32 X = IX0 + 2; X + 3 <= MidX + 8; X += 6) { Barrel(X, IY0 + 1); }
				for (int32 X = IX0 + 7; X + 1 <= MidX + 8; X += 5) { Stool(X, IY0 + 19); }
				Box(IX0, IY0, F + 10, MidX + 8, IY0, F + 10, Wood1);
				for (int32 X = IX0 + 1; X <= MidX + 7; X += 2) { const uint8 C = (X / 2) % 3 == 0 ? PotionGreen : (X / 2) % 3 == 1 ? PotionGlass : PotionRed; W.Set(X, IY0, F + 11, C); W.Set(X, IY0, F + 12, C); W.Set(X, IY0, F + 13, Cork); }
				// The trading company's corner in the east: a desk with a ledger, ledgers on shelves, stacked goods.
				Shelf(IX1 - 16, IX1, IY0, 1, false);
				Box(MidX + 16, IY0 + 8, F, MidX + 25, IY0 + 11, F + 5, WoodDark);
				Box(MidX + 16, IY0 + 8, F + 6, MidX + 25, IY0 + 11, F + 6, Wood1);
				Box(MidX + 19, IY0 + 9, F + 7, MidX + 21, IY0 + 10, F + 7, BookRed);
				W.Set(MidX + 23, IY0 + 9, F + 7, Gold); W.Set(MidX + 24, IY0 + 9, F + 7, Gold);
				Reserve(MidX + 16, IY0 + 8, MidX + 25, IY0 + 11);
				for (int32 Y = IY0 + 6; Y + 3 <= IY0 + 22; Y += 5) { Crate(IX1 - 3, Y, F); if (Y % 2) { Crate(IX1 - 3, Y, F + 4); } }
				Stove(IX0, IY0 + 22); // a stone hearth on the west side
			}
			// Tables and chairs fill the rest, keeping the way from the door clear.
			for (int32 Y = IY0 + 27; Y + 9 <= IY1 - 2; Y += 15)
				for (int32 X = IX0 + 6; X + 9 <= IX1 - 2; X += 22)
				{
					if (!IsFree(X - 1, Y - 5, X + 9, Y + 9)) continue;
					Table(X, Y, 8, 5);
					Chair(X + 2, Y - 4, -1);
					Chair(X + 2, Y + 6, 1);
				}
			Rug(MidX - 9, IY1 - 12, MidX + 8, IY1 - 3, RugGold, bInn ? RugRed : RugBlue);
			Picture(IX0, IY0 + 18, 0, 1, F + 10, (int32)(Rnd(3) * 4.f));
			Picture(IX1, IY0 + 30, 0, 1, F + 10, (int32)(Rnd(4) * 4.f) + 1);
			if (IsFree(IX0, IY1 - 3, IX0 + 3, IY1)) { Plant(IX0 + 1, IY1 - 3); }
			if (IsFree(IX1 - 4, IY1 - 3, IX1, IY1)) { Plant(IX1 - 3, IY1 - 3); }
			return;
		}

		// --- Home ---
		// A treasure chest hidden in a south corner behind a folding screen (the chest itself is an actor).
		if (Hs.bHiddenChest)
		{
			const FIntPoint HC = HiddenChestCorner(Hs);
			const bool bEast = !bMirror;
			// The screen: a north panel and a short side panel facing the room, three hinged leaves each.
			const int32 SY = HC.Y - 1;
			const int32 SX = bEast ? HC.X - 2 : HC.X + 7;
			const int32 NX0 = bEast ? SX : IX0, NX1 = bEast ? IX1 : SX;
			for (int32 X = NX0; X <= NX1; ++X)
			{
				const int32 Leaf = (X - NX0) / 3;
				const int32 Y = SY - (Leaf & 1);
				const bool bFrame = (X - NX0) % 3 == 0;
				for (int32 Z = F; Z <= F + 13; ++Z) { W.Set(X, Y, Z, (bFrame || Z == F + 13 || Z == F) ? WoodDark : (Z > F + 8 ? Linen : ((X + Z) % 5 == 0 ? RugRed : Linen))); }
			}
			for (int32 Y = SY; Y <= SY + 4; ++Y)
			{
				const bool bFrame = Y == SY || Y == SY + 4;
				for (int32 Z = F; Z <= F + 13; ++Z) { W.Set(SX, Y, Z, (bFrame || Z == F + 13 || Z == F) ? WoodDark : Linen); }
			}
			// Keep the corner, the screen and a way round its open end clear of other furniture.
			Reserve(FMath::Min(NX0, SX) - 1, SY - 2, FMath::Max(NX1, SX) + 1, IY1);
			Reserve(bEast ? SX - 6 : SX, IY1 - 5, bEast ? SX : SX + 6, IY1);
		}
		// Bed in a north corner, a stove and kitchen counter in the other north corner.
		const int32 BedX = bMirror ? IX1 - 6 : IX0;
		const bool bHero = Hs.Interior == InteriorHero;
Bed(BedX, IY0, bHero ? HeroPink : Blankets[(int32)(Rnd(2) * 4.f) & 3]);
if (bHero)
{
// v0.8 Hero's House: the old wooden practice sword over the bed, and a travel pack at its foot.
Box(BedX + 3, IY0, F + 9, BedX + 3, IY0, F + 16, Wood0);
Box(BedX + 1, IY0, F + 9, BedX + 5, IY0, F + 9, WoodDark);
Box(BedX + 3, IY0, F + 7, BedX + 3, IY0, F + 8, Leather);
Box(BedX + 2, IY0 + 13, F, BedX + 4, IY0 + 14, F + 3, Leather);
Box(BedX + 2, IY0 + 13, F + 4, BedX + 4, IY0 + 13, F + 4, LeatherDark);
Reserve(BedX + 1, IY0 + 13, BedX + 5, IY0 + 15);
}
		if (IsFree(MX(IX0 + 8), IY0, MX(IX0 + 8), IY0)) { Plant(bMirror ? IX1 - 10 : IX0 + 8, IY0); }
		const int32 StoveX = bMirror ? IX0 : IX1 - 5;
		Stove(StoveX, IY0);
		// Kitchen counter next to the stove with pots and food.
		{
			const int32 KX0 = bMirror ? IX0 + 6 : IX1 - 13, KX1 = KX0 + 7;
			if (IsFree(KX0, IY0, KX1, IY0 + 2))
			{
				Box(KX0, IY0, F, KX1, IY0 + 2, F + 5, Wood0);
				Box(KX0, IY0, F + 6, KX1, IY0 + 2, F + 6, Wood1);
				Box(KX0 + 1, IY0, F + 7, KX0 + 2, IY0 + 1, F + 8, SteelShade); // pot
				Food(KX0 + 4, IY0 + 1, F + 7, (int32)(Rnd(3) * 4.f));
				Reserve(KX0, IY0, KX1, IY0 + 2);
				// Shelf above the counter.
				Box(KX0, IY0, F + 12, KX1, IY0 + 1, F + 12, Wood1);
				for (int32 X = KX0; X <= KX1; X += 2) { W.Set(X, IY0, F + 13, (X / 2) & 1 ? Clay : PotionGlass); }
			}
		}
		// Pictures: one on the north wall between bed and kitchen, one on a side wall.
		Picture((IX0 + IX1) / 2 - 3, IY0, 1, 0, F + 11, (int32)(Rnd(4) * 4.f));
		Picture(bMirror ? IX0 : IX1, IY0 + 15, 0, 1, F + 10, (int32)(Rnd(5) * 4.f) + 1);
		// Rug and table with chairs in the middle.
		const int32 MidX = (IX0 + IX1) / 2, MidY = (IY0 + IY1) / 2 + 2;
		const uint8 RugEdge = Rnd(6) < 0.5f ? RugRed : RugBlue;
		Rug(MidX - 7, MidY - 5, MidX + 7, MidY + 5, RugEdge, RugCream);
		if (IsFree(MidX - 4, MidY - 3, MidX + 3, MidY + 2))
		{
			Table(MidX - 4, MidY - 2, 8, 5);
			if (IsFree(MidX - 2, MidY - 6, MidX, MidY - 4)) { Chair(MidX - 2, MidY - 6, -1); }
			if (IsFree(MidX - 2, MidY + 4, MidX, MidY + 6)) { Chair(MidX - 2, MidY + 4, 1); }
		}
		// Bookshelf on a side wall if there is room, then barrels, crates and plants along the south wall.
		{
			const int32 SX = bMirror ? IX1 - 1 : IX0;
			const int32 SY0 = IY0 + 15, SY1 = FMath::Min(IY1 - 6, SY0 + 9);
			if (SY1 > SY0 + 3 && IsFree(SX, SY0, SX + 1, SY1))
			{
				for (int32 Z = F; Z <= F + 12; ++Z) { W.Set(SX, SY0, Z, WoodDark); W.Set(SX, SY1, Z, WoodDark); W.Set(SX + 1, SY0, Z, WoodDark); W.Set(SX + 1, SY1, Z, WoodDark); }
				for (const int32 BZ : { F + 3, F + 7, F + 11 })
				{
					Box(SX, SY0, BZ, SX + 1, SY1, BZ, Wood1);
					for (int32 Y = SY0 + 1; Y < SY1; ++Y) { const float R = CMHash01(SX, Y, BZ, 233); if (R < 0.7f) { Box(SX, Y, BZ + 1, SX, Y, BZ + 2, R < 0.25f ? BookRed : R < 0.5f ? BookBlue : BookGreen); } }
				}
				Reserve(SX, SY0, SX + 1, SY1);
			}
		}
		int32 K = 0;
		for (int32 X = IX0; X + 3 <= IX1 && K < 4; X += 5)
		{
			const int32 PX = MX(X);
			const int32 AX = bMirror ? PX - 3 : PX;
			if (!IsFree(AX - 1, IY1 - 4, AX + 4, IY1)) continue;
			const float R = Rnd(20 + K);
			if (R < 0.4f) { Barrel(AX, IY1 - 3); }
			else if (R < 0.7f) { Crate(AX, IY1 - 3, F); if (R < 0.55f) { Food(AX + 1, IY1 - 2, F + 4, K); } }
			else { Plant(AX + 1, IY1 - 3); }
			++K;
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

	/** Dock clutter: a pair of barrels, stacked crates, or an iron cleat with a mooring rope running
	 *  off toward the boat in direction Dir (0 N, 1 E, 2 S, 3 W). */
	void BuildDockProp(const FWorldGrid& W, int32 CX, int32 CY, int32 Z0, int32 Kind, int32 Dir, uint32 Seed)
	{
		auto Barrel = [&](int32 X, int32 Y, int32 Z)
		{
			for (int32 K = 0; K <= 6; ++K)
				for (int32 J = 0; J < 4; ++J) for (int32 I = 0; I < 4; ++I)
				{
					if ((I == 0 || I == 3) && (J == 0 || J == 3)) continue;
					const bool bBand = K == 1 || K == 5;
					W.Set(X + I, Y + J, Z + K, bBand ? CMPal::Iron : (K == 6 ? CMPal::WoodDark : (((I + J) & 1) ? CMPal::Wood0 : CMPal::Wood1)));
				}
		};
		auto Crate = [&](int32 X, int32 Y, int32 Z, int32 N)
		{
			for (int32 K = 0; K < N; ++K) for (int32 J = 0; J < N; ++J) for (int32 I = 0; I < N; ++I)
			{
				const int32 Edges = (I == 0 || I == N - 1) + (J == 0 || J == N - 1) + (K == 0 || K == N - 1);
				const bool bDiag = (I == K || I == N - 1 - K) && (J == 0 || J == N - 1);
				W.Set(X + I, Y + J, Z + K, (Edges >= 2 || bDiag) ? CMPal::ChestWoodDark : CMPal::ChestWood);
			}
		};
		if (Kind == 0)
		{
			Barrel(CX - 4, CY - 3, Z0);
			Barrel(CX, CY - 1, Z0);
			if (Seed & 1) { Barrel(CX - 3, CY + 1, Z0); }
		}
		else if (Kind == 1)
		{
			Crate(CX - 4, CY - 3, Z0, 5);
			Crate(CX - 3, CY - 2, Z0 + 5, 4);
			Crate(CX + 1, CY - 1, Z0, 4);
		}
		else
		{
			// Cleat: a short iron post with a horn across the top, rope coiled at its foot.
			W.Set(CX, CY, Z0, CMPal::Iron); W.Set(CX, CY, Z0 + 1, CMPal::Iron);
			const bool bAlongX = Dir == 0 || Dir == 2;
			for (int32 K = -1; K <= 1; ++K) { if (bAlongX) W.Set(CX + K, CY, Z0 + 2, CMPal::Iron); else W.Set(CX, CY + K, Z0 + 2, CMPal::Iron); }
			static const int32 Ring[8][2] = { {-1,-1},{0,-1},{1,-1},{1,0},{1,1},{0,1},{-1,1},{-1,0} };
			for (const auto& R : Ring) { W.Set(CX + R[0], CY + R[1], Z0, CMPal::Rope); }
			// The mooring line: off the dock edge, sagging, to the boat's gunwale.
			const int32 DX = Dir == 1 ? 1 : Dir == 3 ? -1 : 0, DY = Dir == 2 ? 1 : Dir == 0 ? -1 : 0;
			for (int32 S = 1; S <= 12; ++S)
			{
				const float T = S / 12.f;
				const int32 Sag = FMath::RoundToInt(3.f * FMath::Sin(T * PI));
				const int32 Z = Z0 + 2 - FMath::RoundToInt(T * 1.f) - Sag;
				W.Set(CX + DX * S, CY + DY * S, Z, CMPal::Rope);
			}
		}
	}

	/**
	 * v0.7.1: a raised cargo deck beside the long pier: a plank platform half a meter up (two
	 * steps from the walkway on its west side), loaded with barrels, crates and open crates of
	 * goods, with a clear lane from the steps across the middle. (X0, Y0) is its north-west corner
	 * in world voxels; it is DX x DY voxels.
	 */
	void BuildCargoDeck(const FWorldGrid& W, int32 X0, int32 Y0, int32 Z0, int32 DX, int32 DY)
	{
		using namespace CMPal;
		const int32 Top = Z0 + 4;            // first empty voxel above the deck
		const int32 SY0 = DY / 2 - 8, SY1 = DY / 2 + 7; // the steps (and the clear lane) span these rows
		for (int32 Y = 0; Y < DY; ++Y)
			for (int32 X = 0; X < DX; ++X)
			{
				const bool bStep = Y >= SY0 && Y <= SY1 && X < 6;
				const int32 H = bStep ? (X < 3 ? 2 : 4) : 4;
				const bool bEdge = X == 0 || Y == 0 || Y == DY - 1 || X == DX - 1;
				for (int32 Z = 0; Z < H; ++Z)
				{
					const bool bTop = Z == H - 1;
					uint8 C = bTop ? ((Y % 4 == 3) ? WoodDark : ((Y / 4) % 2 ? Wood0 : Wood1)) : (bEdge ? WoodDark : Wood1);
					if (bStep && bTop) { C = (X == 0 || X == 3) ? WoodDark : Wood0; } // a dark nosing on each step
					W.Set(X0 + X, Y0 + Y, Z0 + Z, C);
				}
				// Posts at the corners and along the water sides, a rope strung between them.
				const bool bWaterSide = (Y == 0 || Y == DY - 1 || X == DX - 1);
				if (bWaterSide && (X % 8 == 0 || X == DX - 1) && (Y % 8 == 0 || Y == DY - 1)) { W.Set(X0 + X, Y0 + Y, Top, WoodDark); W.Set(X0 + X, Y0 + Y, Top + 1, WoodDark); W.Set(X0 + X, Y0 + Y, Top + 2, Wood0); }
				else if (bWaterSide) { W.Set(X0 + X, Y0 + Y, Top + 1, Rope); }
			}
		auto Barrel = [&](int32 X, int32 Y, int32 Z, bool bOpen, uint8 Fill)
		{
			for (int32 K = 0; K <= 6; ++K)
				for (int32 J = 0; J < 4; ++J) for (int32 I = 0; I < 4; ++I)
				{
					if ((I == 0 || I == 3) && (J == 0 || J == 3)) continue;
					const bool bBand = K == 1 || K == 5;
					uint8 C = bBand ? Iron : (K == 6 ? WoodDark : (((I + J) & 1) ? Wood0 : Wood1));
					if (K == 6 && bOpen && I > 0 && I < 3 && J > 0 && J < 3) { C = Fill; }
					W.Set(X0 + X + I, Y0 + Y + J, Z + K, C);
				}
		};
		// A crate; open ones have no lid and show their goods heaped inside (Goods 0 fish, 1 apples,
		// 2 cloth bolts, 3 ore, 4 bottles, 5 grain).
		auto Crate = [&](int32 X, int32 Y, int32 Z, int32 N, int32 Goods)
		{
			for (int32 K = 0; K < N; ++K) for (int32 J = 0; J < N; ++J) for (int32 I = 0; I < N; ++I)
			{
				const bool bInner = I > 0 && I < N - 1 && J > 0 && J < N - 1;
				if (Goods >= 0 && bInner && K >= N - 2) continue; // hollow top
				const int32 Edges = (I == 0 || I == N - 1) + (J == 0 || J == N - 1) + (K == 0 || K == N - 1);
				const bool bDiag = (I == K || I == N - 1 - K) && (J == 0 || J == N - 1);
				W.Set(X0 + X + I, Y0 + Y + J, Z + K, (Edges >= 2 || bDiag) ? ChestWoodDark : ChestWood);
			}
			if (Goods < 0) return;
			for (int32 J = 1; J < N - 1; ++J) for (int32 I = 1; I < N - 1; ++I)
			{
				const float R = CMHash01(X + I, Y + J, Goods, 701);
				uint8 C = Wood1;
				switch (Goods)
				{
				case 0: C = R < 0.6f ? Fish0 : (R < 0.85f ? Steel : SteelShade); break;
				case 1: C = R < 0.55f ? Apple : (R < 0.8f ? FireOrange : Leaf1); break;
				case 2: C = (J % 3 == 0) ? ClothRed : (J % 3 == 1) ? ClothBlue : ClothYellow; break;
				case 3: C = R < 0.45f ? Stone1 : (R < 0.75f ? Iron : (R < 0.9f ? RockDark : Gold)); break;
				case 4: C = ((I + J) & 1) ? PotionGreen : PotionGlass; break;
				default: C = R < 0.7f ? Bread : Sand2; break;
				}
				W.Set(X0 + X + I, Y0 + Y + J, Z + N - 2, C);
				if (R > 0.55f || Goods == 2) { W.Set(X0 + X + I, Y0 + Y + J, Z + N - 1, C); } // heaped
				if (Goods == 4 && ((I + J) & 1)) { W.Set(X0 + X + I, Y0 + Y + J, Z + N - 1, PotionGlass); W.Set(X0 + X + I, Y0 + Y + J, Z + N, Cork); }
			}
		};
		auto Sack = [&](int32 X, int32 Y, int32 Z)
		{
			W.Set(X0 + X, Y0 + Y, Z, Linen); W.Set(X0 + X + 1, Y0 + Y, Z, Linen); W.Set(X0 + X, Y0 + Y + 1, Z, Linen); W.Set(X0 + X + 1, Y0 + Y + 1, Z, Linen);
			W.Set(X0 + X, Y0 + Y, Z + 1, Bread); W.Set(X0 + X + 1, Y0 + Y + 1, Z + 1, Linen); W.Set(X0 + X + 1, Y0 + Y, Z + 1, Linen); W.Set(X0 + X, Y0 + Y + 1, Z + 1, Linen);
			W.Set(X0 + X, Y0 + Y, Z + 2, Rope);
		};
		auto RopeCoil = [&](int32 X, int32 Y, int32 Z)
		{
			static const int32 Ring[12][2] = { {1,0},{2,0},{3,1},{3,2},{2,3},{1,3},{0,2},{0,1},{1,1},{2,1},{2,2},{1,2} };
			for (int32 K = 0; K < 2; ++K) for (int32 R = 0; R < 8; ++R) { W.Set(X0 + X + Ring[R][0], Y0 + Y + Ring[R][1], Z + K, Rope); }
		};
		// North end (y 1 .. SY0-2).
		Barrel(2, 1, Top, false, 0); Barrel(6, 1, Top, true, Fish0); Barrel(2, 5, Top, false, 0);
		Crate(11, 1, Top, 6, -1); Crate(12, 2, Top + 6, 4, -1);
		Crate(18, 1, Top, 6, 0);                                  // fish
		Crate(25, 1, Top, 5, 1);                                  // apples
		Sack(8, 7, Top); Sack(11, 8, Top); Sack(9, 9, Top + 3);
		// South end (y SY1+2 .. DY-2).
		const int32 S = SY1 + 2;
		Crate(2, S, Top, 6, 2);                                   // cloth bolts
		Crate(9, S, Top, 5, 3);                                   // ore
		Crate(15, S, Top, 6, -1); Crate(16, S + 1, Top + 6, 4, 4); // bottles on top
		Barrel(23, S, Top, false, 0); Barrel(27, S, Top, false, 0); Barrel(25, S + 4, Top, true, Bread);
		RopeCoil(3, S + 8 < DY - 4 ? S + 8 : DY - 5, Top);
		Crate(21, S + 6 < DY - 6 ? S + 6 : DY - 7, Top, 5, 5);   // grain
		// The east end of the lane: a stack against the far rope.
		Crate(DX - 7, SY0 + 1, Top, 6, -1); Crate(DX - 6, SY0 + 2, Top + 6, 4, -1); Crate(DX - 7, SY0 + 8, Top, 6, 1);
	}

	uint8 PickGrass(int32 VX, int32 VY)
	{
		const float N = CMHash01(VX >> 1, VY >> 1, 0, 11);
		return N < 0.3f ? CMPal::Grass0 : N < 0.6f ? CMPal::Grass1 : N < 0.85f ? CMPal::Grass2 : CMPal::Grass3;
	}

	/**
	 * Cliff looks. 0: canyon strata - terraced red-brown layers, one per height level, each topped
	 * with a cream cap and undercut by a dark crevice, faint diagonal grain inside the layers.
	 * 1: mossy boulders - grey-brown blocks with dark cracks between them, moss on the upper
	 * faces and a grassy lip overhanging the top edge. Town cliffs and the Snapper's forest are
	 * boulders; the meadow is mostly strata with boulder outcrops.
	 */
	int32 CliffStyle(int32 TX, int32 TY, bool bFreshwater)
	{
		// v0.8 pass 2: Tidewell's cliffs take the Meadow's rock-wall look too (strata with the odd
		// boulder outcrop).
		if (!bFreshwater) return CMHash01(TX / 11, TY / 9, 0, 211) < 0.22f ? 1 : 0;
		if (TX >= 86) return 1;
		return CMHash01(TX / 11, TY / 9, 0, 211) < 0.28f ? 1 : 0;
	}

	uint8 StrataColor(int32 WX, int32 WY, int32 Z, int32 TX, int32 TY, bool bFace)
	{
		const int32 Rel = Z - BaseZ + 64;
		const int32 Layer = Rel / LevelVoxels, InLayer = Rel % LevelVoxels;
		if (InLayer == LevelVoxels - 1) { return CMHash01(WX, WY, Z, 223) < 0.8f ? CMPal::Rock1 : CMPal::Sand2; } // cream cap
		if (InLayer == 0 && bFace && CMHash01(WX >> 1, WY >> 1, Layer, 227) < 0.55f) { return CMPal::RockDark; } // crevice
		static const uint8 Body[5] = { CMPal::Rock0, CMPal::Clay, CMPal::Rock2, CMPal::ClayDark, CMPal::Rock3 };
		uint8 C = Body[CMHash(Layer, TX / 6, TY / 6, 229) % 5];
		// Diagonal grain.
		if (((WX + WY + Z * 2) >> 1) % 5 == 0) { C = C == CMPal::Rock2 ? CMPal::RockDark : CMPal::Rock2; }
		return C;
	}

	uint8 BoulderColor(int32 WX, int32 WY, int32 Z, int32 Depth, bool bFace)
	{
		// Rounded boulders: a jittered grid of centers on the face (along it, and up), each voxel
		// takes the nearest; a dark crack where two boulders meet, lighter toward the middle.
		const int32 A = WX + WY;
		const float CW = 7.f, CH = 6.f;
		const int32 CA = FMath::FloorToInt(A / CW), CZ = FMath::FloorToInt((Z + 64) / CH);
		float D1 = 1e9f, D2 = 1e9f; int32 Best = 0;
		for (int32 DZ = -1; DZ <= 1; ++DZ)
			for (int32 DA = -1; DA <= 1; ++DA)
			{
				const int32 IA = CA + DA, IZ = CZ + DZ;
				const float PA = (IA + 0.2f + 0.6f * CMHash01(IA, IZ, 0, 301)) * CW;
				const float PZ = (IZ + 0.2f + 0.6f * CMHash01(IA, IZ, 1, 303)) * CH - 64.f;
				const float D = FMath::Square((A + 0.5f - PA) / CW) + FMath::Square((Z + 0.5f - PZ) / CH);
				if (D < D1) { D2 = D1; D1 = D; Best = (int32)CMHash(IA, IZ, 0, 307); }
				else if (D < D2) { D2 = D; }
			}
		const float Edge = FMath::Sqrt(D2) - FMath::Sqrt(D1);
		if (bFace && Edge < 0.12f) return CMPal::RockDark;
		// Moss on the tops of the cliff and on the upper sides of boulders.
		if (Depth <= 2 && CMHash01(WX, WY, Z, 251) < 0.55f) return CMHash01(WX, WY, Z, 253) < 0.5f ? CMPal::Moss0 : CMPal::Moss1;
		if (bFace && Edge < 0.3f && (Best & 7) == 0) return CMPal::RuinMoss;
		static const uint8 Dark[4] = { CMPal::Stone1, CMPal::Shell, CMPal::Stone1, CMPal::Dirt1 };
		static const uint8 Mid[4] = { CMPal::Stone0, CMPal::Stone0, CMPal::Pebble, CMPal::Shell };
		static const uint8 Lite[4] = { CMPal::Stone2, CMPal::Pebble, CMPal::Stone2, CMPal::Stone2 };
		const int32 K = Best & 3;
		return Edge < 0.3f ? Dark[K] : (FMath::Sqrt(D1) < 0.35f ? Lite[K] : Mid[K]);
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
		FCMVoxelGrid Solid, Decor, Block, Water, Sway;
		FCMMeshData SolidMesh, DecorMesh, WaterMesh, SwayMesh;
		/** v0.8.0: tiny flowers (finer than a voxel): chunk voxel position of the stem's foot, and the petal colour. */
		struct FFlower { FIntVector V; uint8 Petal; uint8 Kind; };
		TArray<FFlower> Flowers;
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

	/**
	 * Plaza paving around the Memory Crystal: carved marble slabs whose pattern changes ring by
	 * ring (gold diamonds by the crystal, blue crystal insets further out) and a stepped curb on
	 * the outer edge. OutRaise, if given, receives how many voxels this spot stands above the floor.
	 */
	uint8 PlazaColor(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY, int32* OutRaise)
	{
		using namespace CMPal;
		if (OutRaise) { *OutRaise = 0; }
		int32 Ring = 9, CX = TX, CY = TY;
		for (int32 DY = -4; DY <= 4; ++DY)
			for (int32 DX = -4; DX <= 4; ++DX)
				if (Map.TerrainAt(TX + DX, TY + DY) == 'Y') { const int32 R = FMath::Max(FMath::Abs(DX), FMath::Abs(DY)); if (R < Ring) { Ring = R; CX = TX + DX; CY = TY + DY; } }
		if (Ring == 0) { return Marble; } // under the pedestal
		if (Ring > 4) { return (LX == 0 || LY == 0) ? Grout : (((TX + TY) & 1) ? PlazaA : PlazaB); }
		// Stepped curb along the plaza's outer edge: two voxels, the outer one higher.
		const bool bEdgeW = Map.TerrainAt(TX - 1, TY) != 'P' && Map.TerrainAt(TX - 1, TY) != 'Y';
		const bool bEdgeE = Map.TerrainAt(TX + 1, TY) != 'P' && Map.TerrainAt(TX + 1, TY) != 'Y';
		const bool bEdgeN = Map.TerrainAt(TX, TY - 1) != 'P' && Map.TerrainAt(TX, TY - 1) != 'Y';
		const bool bEdgeS = Map.TerrainAt(TX, TY + 1) != 'P' && Map.TerrainAt(TX, TY + 1) != 'Y';
		const int32 ToEdge = FMath::Min(FMath::Min(bEdgeW ? LX : 9, bEdgeE ? TileVoxels - 1 - LX : 9), FMath::Min(bEdgeN ? LY : 9, bEdgeS ? TileVoxels - 1 - LY : 9));
		if (ToEdge == 0) { if (OutRaise) { *OutRaise = 2; } return ((LX + LY) & 1) ? Stone0 : Stone1; }
		if (ToEdge == 1) { if (OutRaise) { *OutRaise = 1; } return MarbleShade; }
		// Grout lines and a carved border on every slab.
		if (LX == 0 || LY == 0) { return Grout; }
		if (LX == 1 || LY == 1 || LX == TileVoxels - 1 || LY == TileVoxels - 1) { return MarbleShade; }
		const int32 U = LX - 4, V = LY - 4; // -3..3 around the slab's middle
		const int32 Dm = FMath::Abs(U) + FMath::Abs(V);
		auto Raised = [&](uint8 Col) { if (OutRaise) { *OutRaise = 1; } return Col; };
		if (Ring == 1)
		{
			// Gold diamond around a blue crystal inset; the diamond points toward the crystal.
			if (Dm == 0) { return Raised(InlayBlue); }
			if (Dm == 2) { return Raised(Gold); }
			return Marble;
		}
		if (Ring == 2)
		{
			// Rays: slabs along the crystal's axes get a marble stripe, the others a checker.
			const bool bAxis = TX == CX || TY == CY;
			if (bAxis) { return (TX == CX ? FMath::Abs(U) <= 0 : FMath::Abs(V) <= 0) ? Raised(InlayBlue) : Marble; }
			return Dm <= 1 ? Raised(Marble) : (((U + V) & 1) ? PlazaA : PlazaB);
		}
		// Outer ring: plain grey slabs with a small blue crystal in every other one.
		if (((TX + TY) & 1) == 0 && Dm == 0) { return Raised(InlayBlue); }
		return ((TX + TY) & 1) ? PlazaA : PlazaB;
	}

	/**
	 * v0.7: cliffs that slope back instead of standing as straight layered walls. Within a rock tile
	 * next to lower ground, the drawn top drops toward that edge in rough two-voxel ledges, with
	 * noise so the face breaks up into outcrops. Only the look changes: the collision keeps the
	 * full block (see the Block fill in BuildChunkGrids), so nobody can climb the ledges.
	 */
	int32 CliffSlopeTop(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY, int32 FullTop)
	{
		if (IsWaterfallSource(Map, TX, TY)) return FullTop;
		const int32 H = Map.HeightAt(TX, TY);
		const int32 WX = TX * TileVoxels + LX, WY = TY * TileVoxels + LY;
		int32 Best = FullTop;
		static const int32 Sides[4][2] = { {0, 1}, {1, 0}, {-1, 0}, {0, -1} };
		for (const auto& S : Sides)
		{
			const TCHAR NT = Map.TerrainAt(TX + S[0], TY + S[1]);
			if (NT == 'R' || NT == 'C' || NT == 0) continue;
			const int32 DropV = (H - Map.HeightAt(TX + S[0], TY + S[1])) * LevelVoxels;
			if (DropV <= 8) continue;
			const int32 D = S[0] == 1 ? TileVoxels - 1 - LX : S[0] == -1 ? LX : S[1] == 1 ? TileVoxels - 1 - LY : LY;
			const float N = CMHash01(WX >> 1, WY >> 1, 0, 331) - 0.5f;
			const float Frac = FMath::Clamp((D + N * 3.2f) / (TileVoxels - 1.f), 0.f, 1.f);
			const int32 EdgeH = FMath::Max(6, FMath::RoundToInt(DropV * 0.45f));
			int32 Hh = FMath::FloorToInt((EdgeH + (DropV - EdgeH) * FMath::Pow(Frac, 0.8f)) / 2.f) * 2;
			Hh = FMath::Clamp(Hh, EdgeH, DropV);
			const int32 BelowTop = BaseZ + Map.HeightAt(TX + S[0], TY + S[1]) * LevelVoxels;
			Best = FMath::Min(Best, Hh >= DropV ? FullTop : BelowTop + Hh);
		}
		return Best;
	}

	int32 GroundTop(const FCMTileMap& Map, int32 TX, int32 TY, int32 LX, int32 LY)
	{
		const TCHAR T = Map.TerrainAt(TX, TY);
		const int32 H = Map.HeightAt(TX, TY);
		int32 Top = BaseZ + H * LevelVoxels;

		FRamp Ramp;
		if (RampAt(Map, TX, TY, Ramp))
		{
			const float Along = (Ramp.bNS ? TY * TileVoxels + LY : TX * TileVoxels + LX) + 0.5f;
			const float L = Ramp.At(Along);
			if (T == 'U')
			{
				// v0.8.0: eased ends, and a gentle unevenness across the slope away from its middle.
				const float Across = Ramp.bNS ? LX : LY;
				const float Side = FMath::Abs(Across - (TileVoxels - 1) * 0.5f) / ((TileVoxels - 1) * 0.5f);
				const float Lump = Side > 0.6f ? (SmoothNoise(TX * TileVoxels + LX, TY * TileVoxels + LY, 3, 421) - 0.5f) * 1.6f : 0.f;
				return FMath::RoundToInt(Ramp.AtSmooth(Along) + Lump);
			}
			// Wooden stairs: two-voxel steps that stay under the slope line (the collision ramp
			// follows the line, so the steps never catch the hero's feet).
			const float Lo = FMath::Min(Ramp.A, Ramp.B);
			return FMath::RoundToInt(Lo) + FMath::FloorToInt((L - Lo) / 2.f + 0.01f) * 2;
		}

		// v0.8.0 (Matt: ramps should be a more natural change of the ground): grass beside a dirt
		// slope or a dirt stair rises to meet it in a soft bank, instead of the slope standing up
		// out of the ground with straight sides.
		if (T == 'G' || T == 'g' || T == 'S' || T == 'E' || T == 'O')
		{
			const int32 PX = TX * TileVoxels + LX, PY = TY * TileVoxels + LY;
			int32 Bank = Top;
			for (int32 DY = -1; DY <= 1; ++DY)
				for (int32 DX = -1; DX <= 1; ++DX)
				{
					if (DX == 0 && DY == 0) continue;
					const int32 NX = TX + DX, NY = TY + DY;
					const TCHAR NT = Map.TerrainAt(NX, NY);
					if (NT != 'U' && NT != 'D') continue;
					// The neighbour's surface at the nearest voxel of it.
					const int32 QX = FMath::Clamp(PX, NX * TileVoxels, NX * TileVoxels + TileVoxels - 1);
					const int32 QY = FMath::Clamp(PY, NY * TileVoxels, NY * TileVoxels + TileVoxels - 1);
					const int32 NTop = GroundTop(Map, NX, NY, QX - NX * TileVoxels, QY - NY * TileVoxels);
					if (NTop <= Top) continue;
					const float Dist = FMath::Sqrt((float)FMath::Square(PX - QX) + (float)FMath::Square(PY - QY));
					// About 45 degrees, a little wavy along the bank.
					const float Fall = Dist * (1.1f + SmoothNoise(PX, PY, 4, 427) * 0.6f);
					Bank = FMath::Max(Bank, FMath::RoundToInt(NTop - Fall));
				}
			if (Bank > Top) { return FMath::Min(Bank, Top + 3 * LevelVoxels); }
		}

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

	/**
	 * A round broadleaf tree: a thick trunk with two branches and a lumpy canopy of leaf blobs.
	 * v0.7.8: bTrunk / bCanopy build either part on its own (the canopy rustles as its own mesh).
	 */
	void BuildBroadleaf(FCMVoxelGrid& G, int32 CX, int32 CY, int32 Z0, uint32 Seed, bool bTrunk = true, bool bCanopy = true)
	{
		const int32 TrunkH = 7 + (Seed % 3);
		if (bTrunk)
		{
		G.Box(CX - 1, CY - 1, Z0, CX, CY, Z0 + TrunkH, CMPal::Trunk);
		G.Box(CX - 2, CY - 1, Z0, CX + 1, CY, Z0, CMPal::Trunk); // root flare
		G.Box(CX - 1, CY - 2, Z0, CX, CY + 1, Z0, CMPal::Trunk);
		// Branches angling out.
		for (int32 I = 0; I < 3; ++I)
		{
			G.Set(CX + 1 + I, CY, Z0 + TrunkH - 3 + I, CMPal::BarkLight);
			G.Set(CX - 2 - I, CY - 1, Z0 + TrunkH - 2 + I, CMPal::BarkLight);
		}
		}
		if (!bCanopy) return;
		const int32 CZ = Z0 + TrunkH + 2;
		const float Blobs[5][4] = { { 0, 0, 1.5f, 5.8f }, { 3.5f, 1, 0, 4.2f }, { -3.5f, -1, 0.5f, 4.4f }, { 0.5f, 3.5f, -0.5f, 4.f }, { -0.5f, -3.5f, 0, 4.f } };
		for (const auto& B : Blobs)
		{
			const float BX = CX + B[0], BY = CY + B[1], BZ = CZ + B[2], R = B[3] - (Seed >> 3) % 2 * 0.4f;
			for (int32 Z = (int32)(BZ - R); Z <= (int32)(BZ + R); ++Z)
				for (int32 Y = (int32)(BY - R) - 1; Y <= (int32)(BY + R) + 1; ++Y)
					for (int32 X = (int32)(BX - R) - 1; X <= (int32)(BX + R) + 1; ++X)
					{
						const float DX = X + 0.5f - BX, DY = Y + 0.5f - BY, DZ = (Z + 0.5f - BZ) * 1.35f;
						if (DX * DX + DY * DY + DZ * DZ > R * R) continue;
						const float N = CMHash01(X, Y, Z, Seed);
						if (N < 0.08f && DX * DX + DY * DY + DZ * DZ > (R - 1.2f) * (R - 1.2f)) continue; // ragged edge
						const uint8 Col = Z < BZ - R * 0.4f ? CMPal::LeafDark : N < 0.45f ? CMPal::Leaf0 : N < 0.8f ? CMPal::Leaf1 : CMPal::Leaf2;
						G.Set(X, Y, Z, Col);
					}
		}
	}

	/**
	 * v0.7.8: a little patch of 3 or 4 single grass blades, to soften edges: short ones a bit taller
	 * than the one-block tufts, tall ones a bit taller than the tall grass.
	 */
	void BuildBladeTuft(FCMVoxelGrid& G, int32 CX, int32 CY, int32 Z0, uint32 Seed, bool bTall)
	{
		static const int32 Spots[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { -1, 1 }, { 1, -1 }, { -1, 0 } };
		const int32 N = 3 + (int32)(Seed % 2);
		const int32 First = (Seed >> 2) % 6;
		for (int32 I = 0; I < N; ++I)
		{
			const int32* S = Spots[(First + I * 2) % 6];
			const uint32 H = CMHash(CX + S[0], CY + S[1], 7, Seed);
			const int32 BladeH = bTall ? 6 + (int32)(H % 2) - (I == N - 1 ? 1 : 0) : 2 + (int32)((H >> 3) % 2 == 0 && I == 0);
			for (int32 Z = 0; Z < BladeH; ++Z)
			{
				G.Set(CX + S[0], CY + S[1], Z0 + Z, Z == BladeH - 1 ? CMPal::GrassTip : (Z < BladeH / 2 ? CMPal::GrassDark0 : CMPal::GrassDark1));
			}
		}
	}

	/** A low round bush, sometimes with red berries. */
	void BuildBush(FCMVoxelGrid& G, int32 CX, int32 CY, int32 Z0, uint32 Seed)
	{
		const bool bBerries = Seed % 3 == 0;
		const float RX = 2.6f + (Seed >> 4) % 3 * 0.5f, RY = 2.4f + (Seed >> 6) % 3 * 0.5f, RZ = 2.4f;
		for (int32 Z = Z0; Z < Z0 + 4; ++Z)
			for (int32 Y = CY - 4; Y <= CY + 4; ++Y)
				for (int32 X = CX - 4; X <= CX + 4; ++X)
				{
					const float DX = (X + 0.5f - CX) / RX, DY = (Y + 0.5f - CY) / RY, DZ = (Z + 0.5f - Z0) / RZ;
					if (DX * DX + DY * DY + DZ * DZ > 1.f) continue;
					const float N = CMHash01(X, Y, Z, Seed);
					uint8 Col = N < 0.35f ? CMPal::LeafDark : N < 0.75f ? CMPal::Leaf0 : CMPal::Leaf1;
					if (bBerries && N > 0.93f) { Col = CMPal::Berry; }
					G.Set(X, Y, Z, Col);
				}
	}

	/** A fern: fronds arching out from the middle, one voxel thick. */
	void BuildFern(FCMVoxelGrid& G, int32 CX, int32 CY, int32 Z0, uint32 Seed)
	{
		static const int32 Dirs[6][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, -1 } };
		G.Set(CX, CY, Z0, CMPal::Fern0);
		for (int32 D = 0; D < 6; ++D)
		{
			if ((Seed >> D) & 1 && D >= 4) continue;
			for (int32 I = 1; I <= 3; ++I)
			{
				const int32 Z = Z0 + (I == 1 ? 1 : I == 2 ? 1 : 0);
				G.Set(CX + Dirs[D][0] * I, CY + Dirs[D][1] * I, Z, I == 3 ? CMPal::Fern1 : CMPal::Fern0);
			}
		}
		G.Set(CX, CY, Z0 + 1, CMPal::Fern1);
	}

	/** Old stone ruins: a broken wall and toppled pillars, mossy, about two tiles across. */
	void BuildRuin(const FWorldGrid& W, int32 CX, int32 CY, int32 Z0, uint32 Seed)
	{
		auto Stone = [&](int32 X, int32 Y, int32 Z)
		{
			const float N = CMHash01(X, Y, Z, Seed);
			return N < 0.18f ? CMPal::RuinMoss : N < 0.6f ? CMPal::RuinStone0 : CMPal::RuinStone1;
		};
		// Broken wall along X with a jagged top and an arch gap.
		for (int32 X = -7; X <= 7; ++X)
		{
			const int32 H = 9 - FMath::Abs(X) / 2 + (int32)(CMHash01(X, 0, 0, Seed) * 3.f) - (X > 3 ? 4 : 0);
			for (int32 Z = 0; Z < H; ++Z)
			{
				if (FMath::Abs(X) <= 1 && Z < 6) continue; // doorway
				for (int32 Y = -1; Y <= 0; ++Y) { W.Set(CX + X, CY + Y - 4, Z0 + Z, Stone(CX + X, CY + Y, Z)); }
			}
			if (FMath::Abs(X) <= 2) { W.Set(CX + X, CY - 5, Z0 + 6, CMPal::RuinStone1); W.Set(CX + X, CY - 4, Z0 + 6, CMPal::RuinStone1); }
		}
		// Standing pillar, broken pillar, and a fallen drum.
		for (int32 Z = 0; Z < 11; ++Z) { W.Set(CX - 6, CY + 4, Z0 + Z, Stone(CX - 6, CY + 4, Z)); W.Set(CX - 5, CY + 4, Z0 + Z, Stone(CX - 5, CY + 4, Z)); W.Set(CX - 6, CY + 5, Z0 + Z, Stone(CX - 6, CY + 5, Z)); W.Set(CX - 5, CY + 5, Z0 + Z, Stone(CX - 5, CY + 5, Z)); }
		for (int32 Z = 0; Z < 4; ++Z) { W.Set(CX + 5, CY + 4, Z0 + Z, Stone(CX + 5, CY + 4, Z)); W.Set(CX + 6, CY + 4, Z0 + Z, Stone(CX + 6, CY + 4, Z)); W.Set(CX + 5, CY + 5, Z0 + Z, Stone(CX + 5, CY + 5, Z)); W.Set(CX + 6, CY + 5, Z0 + Z, Stone(CX + 6, CY + 5, Z)); }
		for (int32 X = 1; X <= 5; ++X) { W.Set(CX + X, CY + 7, Z0, Stone(CX + X, CY + 7, 0)); W.Set(CX + X, CY + 8, Z0, Stone(CX + X, CY + 8, 0)); W.Set(CX + X, CY + 7, Z0 + 1, Stone(CX + X, CY + 7, 1)); }
		// Scattered blocks.
		W.Set(CX - 2, CY + 2, Z0, CMPal::RuinStone1); W.Set(CX + 3, CY - 1, Z0, CMPal::RuinMoss); W.Set(CX - 8, CY - 1, Z0, CMPal::RuinStone0);
	}

	/** Voxel extent of a house with room for the roof overhang and the door step. */
	constexpr int32 HousePad = 2;

	/**
	 * A house split into what always shows (low walls, floor, furniture, with collision) and the
	 * pieces that fade: roof, the upper part of each wall and tall furniture.
	 */
	struct FHouseBuild
	{
		FCMMeshData Walls;
		FCMMeshData Pieces[HousePieces];
		TArray<TArray<FVector>> CollisionBoxes; // walls, floor and furniture
	};

	void MeshHouse(const FHouse& Hs, FHouseBuild& Out)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 OX = X0 - HousePad, OY = Y0 - HousePad;
		FCMVoxelGrid G(X1 - X0 + 1 + 2 * HousePad, Y1 - Y0 + 1 + 2 * HousePad, Hs.TopZ + 3);
		FCMVoxelGrid FG(G.SX, G.SY, G.SZ);
		BuildHouse(FWorldGrid{ G, OX, OY }, Hs);
		DecorateInterior(FWorldGrid{ FG, OX, OY }, Hs);
		// Rugs replace floorboards in the house grid itself.
		for (int32 Y = 0; Y < G.SY; ++Y)
			for (int32 X = 0; X < G.SX; ++X)
			{
				if (const uint8 V = FG.Get(X, Y, Hs.GroundZ)) { G.Set(X, Y, Hs.GroundZ, V); FG.Set(X, Y, Hs.GroundZ, CMPal::Empty); }
			}

		// The fading part: everything above knee height (1 m) - walls by side, roof by color.
		const int32 WallTop = Hs.GroundZ + HouseWallH;
		const int32 CutZ = Hs.GroundZ + 8;
		FCMVoxelGrid WallGrid(G.SX, G.SY, G.SZ);
		TArray<FCMVoxelGrid> PieceGrids;
		for (int32 I = 0; I < HousePieces; ++I) { PieceGrids.Emplace(G.SX, G.SY, G.SZ); }
		auto IsRoofColor = [&Hs](uint8 V)
		{
			return (Hs.Roof0 && (V == Hs.Roof0 || V == Hs.Roof1)) || V == CMPal::RoofRed0 || V == CMPal::RoofRed1 || V == CMPal::RoofTeal0 || V == CMPal::RoofTeal1 || V == CMPal::RoofSlate0 || V == CMPal::RoofSlate1;
		};
		for (int32 Z = 0; Z < G.SZ; ++Z)
			for (int32 Y = 0; Y < G.SY; ++Y)
				for (int32 X = 0; X < G.SX; ++X)
				{
					const int32 WX = X + OX, WY = Y + OY;
					if (const uint8 FV = FG.Get(X, Y, Z))
					{
						(Z >= CutZ + 4 ? PieceGrids[5] : WallGrid).Set(X, Y, Z, FV);
					}
					const uint8 V = G.Get(X, Y, Z);
					if (!V) continue;
					const bool bInside = WX >= X0 && WX <= X1 && WY >= Y0 && WY <= Y1;
					// v0.8 pass 2: everything above the wall top (gable ends, chimneys) lifts away with the roof.
					if (IsRoofColor(V) || (!bInside && Z >= WallTop - 1) || Z >= WallTop) { PieceGrids[0].Set(X, Y, Z, V); continue; }
					if (Z < CutZ || !bInside) { WallGrid.Set(X, Y, Z, V); continue; }
					// Upper wall: the nearest side (1 north, 2 south, 3 east, 4 west).
					const int32 DN = WY - Y0, DS = Y1 - WY, DE = X1 - WX, DW = WX - X0;
					const int32 M = FMath::Min(FMath::Min(DN, DS), FMath::Min(DE, DW));
					const int32 Piece = M == DN ? 1 : M == DS ? 2 : M == DE ? 3 : 4;
					PieceGrids[Piece].Set(X, Y, Z, V);
				}
		const FVector Origin(0, 0, -BaseZ * VoxelSize);
		CMVoxelMesher::Build(WallGrid, VoxelSize, Origin, Out.Walls);
		for (int32 I = 0; I < HousePieces; ++I) { CMVoxelMesher::Build(PieceGrids[I], VoxelSize, Origin, Out.Pieces[I]); }
		// Collision for the walls and furniture, not the roof (nothing can reach it).
		FCMVoxelGrid Solid(G.SX, G.SY, G.SZ);
		for (int32 Z = 0; Z < FMath::Min(G.SZ, WallTop + 1); ++Z)
			for (int32 Y = 0; Y < G.SY; ++Y)
				for (int32 X = 0; X < G.SX; ++X)
				{
					const uint8 V = G.Get(X, Y, Z) ? G.Get(X, Y, Z) : FG.Get(X, Y, Z);
					if (V && !IsRoofColor(V)) { Solid.Set(X, Y, Z, V); }
				}
		// Close the top of the walls so nothing can climb in over them.
		CollisionBoxesFor(Solid, FCMVoxelGrid(), VoxelSize, Origin, Out.CollisionBoxes);
	}

	/**
	 * Smooth collision over ramps and stairs: one sloped box per tile following the ramp's line,
	 * so the hero glides up instead of catching on the voxel steps.
	 */
	void AddRampHulls(const FCMTileMap& Map, FChunkBuild& C, const FVector& Origin)
	{
		for (int32 TY = C.ChunkTile.Y; TY < C.ChunkTile.Y + ChunkTiles; ++TY)
			for (int32 TX = C.ChunkTile.X; TX < C.ChunkTile.X + ChunkTiles; ++TX)
			{
				FRamp R;
				if (!RampAt(Map, TX, TY, R)) continue;
				const float LX0 = (TX - C.ChunkTile.X) * TileVoxels, LY0 = (TY - C.ChunkTile.Y) * TileVoxels;
				const float S0 = (R.bNS ? TY : TX) * TileVoxels, S1 = S0 + TileVoxels;
				const float Z0 = R.At(S0), Z1 = R.At(S1);
				const float Bot = FMath::Min(Z0, Z1) - 4.f;
				auto P = [&](float Al, float Ac, float Z)
				{
					const float LocalAl = Al - S0; // 0..8 within the tile
					const FVector V = R.bNS ? FVector(LX0 + Ac, LY0 + LocalAl, Z) : FVector(LX0 + LocalAl, LY0 + Ac, Z);
					return Origin + V * VoxelSize;
				};
				TArray<FVector>& H = C.CollisionBoxes.AddDefaulted_GetRef();
				H = { P(S0, 0, Bot), P(S0, TileVoxels, Bot), P(S1, 0, Bot), P(S1, TileVoxels, Bot),
				      P(S0, 0, Z0), P(S0, TileVoxels, Z0), P(S1, 0, Z1), P(S1, TileVoxels, Z1) };
			}
	}

	void BuildChunkGrids(const FCMTileMap& Map, const TArray<FHouse>& Houses, FChunkBuild& C, bool bFreshwater)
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
		int32 SZ = MaxTop + (bHasTree ? 30 : 14);
		// v0.8: the town wall and the scenery props stand taller than trees.
		for (int32 TY = C.ChunkTile.Y - 1; TY <= C.ChunkTile.Y + ChunkTiles; ++TY)
			for (int32 TX = C.ChunkTile.X - 1; TX <= C.ChunkTile.X + ChunkTiles; ++TX)
			{
				if (Map.TerrainAt(TX, TY) == 'Q') { SZ = FMath::Max(SZ, BaseZ + Map.HeightAt(TX, TY) * LevelVoxels + 26); }
			}
		for (const FCMPropEntry& P : Map.Props)
		{
			const int32 PH = CMTownProps::Height(P.Type);
			if (PH > 0 && P.Overlaps(FIntRect(C.ChunkTile - FIntPoint(2, 2), C.ChunkTile + FIntPoint(ChunkTiles + 2, ChunkTiles + 2))))
			{
				SZ = FMath::Max(SZ, BaseZ + Map.HeightAt((P.Min.X + P.Max.X) / 2, (P.Min.Y + P.Max.Y) / 2) * LevelVoxels + PH + 4);
			}
		}
		const FIntRect ChunkRect(C.ChunkTile - FIntPoint(2, 2), C.ChunkTile + FIntPoint(ChunkTiles + 2, ChunkTiles + 2));
		for (const FCMSpawnEntry& E : Map.Spawns)
		{
			if (E.Type.ToString().StartsWith(TEXT("Boat"))) { SZ = FMath::Max(SZ, BaseZ + 20); }
		}
		C.Solid.Init(N, N, SZ);
		C.Decor.Init(N, N, SZ);
		C.Block.Init(N, N, SZ);
		C.Water.Init(N, N, SZ);
		C.Sway.Init(N, N, SZ);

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
					// Stepped river bed under translucent water: sand at the banks, pebbles, then
					// darker mossy stone in the deep middle. The water surface is one voxel layer in
					// its own grid (M_VoxelWater), tinted lighter near the banks with foam at the edge.
					const float Dist = WaterDistance(Map, TX, TY, LX, LY);
					// Shallows ('w') stay wadeable: at most two voxels deep. Deep water ('W') drops away.
					// Deep water ('W') shelves away from the shore: three voxels at the edge, down to
					// fifteen (almost 2 m) a few tiles out, so the sea and lakes really get deep.
					const int32 Steps = T == 'w' ? (Dist < 2.5f ? 1 : 2)
						: FMath::Clamp(FMath::RoundToInt(2.f + Dist * 0.55f + 2.f * CMHash01(WX >> 2, WY >> 2, 9, 77)), 3, 15);
					const int32 BedTop = BaseZ - 2 - Steps;
					const int32 Bed = BedTop; // dock and bridge posts reach down to the bed
					const float BH = CMHash01(WX, WY, 5, 61);
					uint8 BedCol;
					if (Steps == 1) { BedCol = BH < 0.5f ? CMPal::BedSand : CMPal::Sand1; }
					else if (Steps == 2) { BedCol = BH < 0.12f ? CMPal::Pebble : BH < 0.2f ? CMPal::Stone1 : BH < 0.6f ? CMPal::RiverBed : CMPal::BedSand; }
					else if (Steps < 8) { BedCol = BH < 0.1f ? CMPal::Stone0 : BH < 0.35f ? CMPal::BedMoss : CMPal::RiverBed; }
					else { BedCol = BH < 0.25f ? CMPal::BedMoss : BH < 0.3f ? CMPal::Stone0 : CMPal::WaterAbyss; } // dim, far down
					C.Solid.Box(VX, VY, 0, VX, VY, BedTop - 1, CMPal::RiverBed);
					C.Solid.Set(VX, VY, BedTop, BedCol);
					// The odd rock on the bed.
					if (Steps >= 2 && CMHash01(WX >> 1, WY >> 1, 6, 67) < 0.025f) { C.Solid.Set(VX, VY, BedTop + 1, CMPal::Stone2); }
					const float WN = CMHash01(WX >> 1, WY >> 1, 0, 3);
					uint8 Surface;
					if (Dist < 1.2f && WN < 0.75f) { Surface = CMPal::Foam; }
					else if (Dist < 4.f) { Surface = WN < 0.6f ? CMPal::WaterShallow : CMPal::Water1; }
					else if (Dist < 9.f) { Surface = WN < 0.5f ? CMPal::WaterMid : CMPal::Water0; }
					else { Surface = WN < 0.6f ? CMPal::WaterDeep : CMPal::WaterAbyss; }
					// v0.7.1: salt water gets the swelling sea sheet (ACMSea) instead of a voxel surface.
					if (bFreshwater) { C.Water.Set(VX, VY, BaseZ - 2, Surface); }
					// Lily pads drifting in calm fresh water away from the banks.
					// v0.8.0 (Matt): not spread out evenly. Pads gather in loose clumps of 3 or 4 (with
					// the odd loner), more in some stretches of water than others, and now and then a
					// little frog sits on one.
					if (bFreshwater && T == 'W' && Dist >= 5.f)
					{
						constexpr int32 PadCell = 28; // voxels (3.5 m): one clump at most per cell
						const int32 CX0 = FMath::FloorToInt((float)WX / PadCell), CY0 = FMath::FloorToInt((float)WY / PadCell);
						bool bSet = false;
						for (int32 NY = CY0 - 1; NY <= CY0 + 1 && !bSet; ++NY)
							for (int32 NX = CX0 - 1; NX <= CX0 + 1 && !bSet; ++NX)
							{
								const uint32 LH = CMHash(NX, NY, 7, 71);
								// Patchy: a slow noise decides how lush this stretch is.
								const float Lush = CMHash01(NX >> 2, NY >> 2, 8, 72) * 0.6f + CMHash01(NX >> 1, NY >> 1, 9, 73) * 0.4f;
								if ((LH % 100) >= (uint32)(15.f + 55.f * Lush)) continue;
								const bool bLoner = (LH >> 7) % 4 == 0;
								const int32 NPads = bLoner ? 1 : 3 + (int32)((LH >> 9) % 2);
								const int32 KX = NX * PadCell + 6 + (int32)((LH >> 11) % (PadCell - 12)), KY = NY * PadCell + 6 + (int32)((LH >> 16) % (PadCell - 12));
								const bool bFrogClump = (LH >> 21) % 9 == 0;
								for (int32 PI2 = 0; PI2 < NPads && !bSet; ++PI2)
								{
									const uint32 PH = CMHash(NX * 7 + PI2, NY * 13 - PI2, 11, 77);
									// Pads of a clump sit close, edges almost touching; sizes vary.
									const float Ang = PI2 * 2.1f + (PH % 628) * 0.01f;
									const float Rad = PI2 == 0 ? 0.f : 3.2f + (PH >> 10) % 3 * 0.6f;
									const int32 PCX = KX + FMath::RoundToInt(FMath::Cos(Ang) * Rad), PCY = KY + FMath::RoundToInt(FMath::Sin(Ang) * Rad);
									const int32 PadR2 = PI2 == 0 ? 5 : ((PH >> 4) % 3 == 0 ? 2 : 4);
									const int32 RDX = WX - PCX, RDY = WY - PCY;
									const int32 R2 = RDX * RDX + RDY * RDY;
									if (R2 > PadR2) continue;
									// A notch cut into each pad, turned a different way on each.
									static const int32 Notch[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
									const int32* NO = Notch[(PH >> 2) % 4];
									if ((NO[0] != 0 && FMath::Sign(RDX) == NO[0] && RDY == 0) || (NO[1] != 0 && FMath::Sign(RDY) == NO[1] && RDX == 0)) continue;
									bSet = true;
									const uint8 Col = R2 <= 1 ? CMPal::LilyPad : CMPal::LilyPadDark;
									C.Decor.Set(VX, VY, BaseZ - 1, Col);
									const bool bFlower = !bFrogClump && PI2 == 1 && (LH >> 24) % 2 == 0;
									const bool bFrog = bFrogClump && PI2 == 0;
									if (bFlower && R2 == 0) { C.Decor.Set(VX, VY, BaseZ, CMPal::LilyFlowerCore); }
									else if (bFlower && R2 == 1) { C.Decor.Set(VX, VY, BaseZ, CMPal::LilyFlower); }
									else if (bFrog && R2 <= 1 && RDX <= 0)
									{
										// A little frog: a two-by-two body, a head row with two eyes on top.
										const bool bHead = RDX == 0;
										C.Decor.Set(VX, VY, BaseZ, bHead ? CMPal::Toad1 : CMPal::Toad0);
										if (bHead && RDY != 0) { C.Decor.Set(VX, VY, BaseZ + 1, CMPal::EyeWhite); }
										if (!bHead && RDY == 0) { C.Decor.Set(VX, VY, BaseZ + 1, CMPal::Toad0); }
									}
								}
							}
					}

					if (T == 'W' || T == 'w')
					{
						// Open water: the hero can wade in (deep water drowns); enemies are kept out of
						// deep water by ACMArea::DeepWaterBlocker.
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
						// Bridge deck: planks run across the direction of travel, and the whole deck arches
						// up over the water, highest in the middle of the span.
						const bool bAlongX = Map.TerrainAt(TX - 1, TY) == 'B' || Map.TerrainAt(TX + 1, TY) == 'B';
						const int32 Across = bAlongX ? WX : WY;
						const bool bStoneBridge = Map.FindPropAt(TEXT("ArchBridge"), FIntPoint(TX, TY)) != nullptr; // v0.8: the stone arch on the north road
			const uint8 Plank = bStoneBridge ? (CMHash01(WX >> 1, WY >> 1, 0, 25) < 0.5f ? CMPal::Stone1 : CMPal::Stone0)
				: (Across % 3 == 2) ? CMPal::WoodDark : ((Across / 3) % 2 ? CMPal::Wood0 : CMPal::Wood1);
						const int32 Along = bAlongX ? WX : WY;
						int32 T0 = bAlongX ? TX : TY, T1 = T0;
						while (T0 - (bAlongX ? TX : TY) > -16 && Map.TerrainAt(bAlongX ? T0 - 1 : TX, bAlongX ? TY : T0 - 1) == 'B') { --T0; }
						while (T1 - (bAlongX ? TX : TY) < 16 && Map.TerrainAt(bAlongX ? T1 + 1 : TX, bAlongX ? TY : T1 + 1) == 'B') { ++T1; }
						const float Span = (T1 - T0 + 1) * TileVoxels;
						const float Pos = FMath::Clamp((Along - T0 * TileVoxels + 0.5f) / Span, 0.f, 1.f);
						const int32 Arch = FMath::RoundToInt((Span >= 40.f ? 6.f : 3.f) * FMath::Sin(PI * Pos));
						C.Solid.Set(VX, VY, BaseZ - 1 + Arch, Plank);
						// A beam under the deck so the arch reads as solid from the side.
						if (Arch > 0) { C.Solid.Box(VX, VY, BaseZ - 2 + Arch - FMath::Min(Arch, 2), VX, VY, BaseZ - 2 + Arch, bStoneBridge ? CMPal::Stone2 : CMPal::WoodDark); }
						// Rails on the open sides.
						const bool bRailSide = bAlongX
							? ((LY == 0 && Map.TerrainAt(TX, TY - 1) != 'B') || (LY == TileVoxels - 1 && Map.TerrainAt(TX, TY + 1) != 'B'))
							: ((LX == 0 && Map.TerrainAt(TX - 1, TY) != 'B') || (LX == TileVoxels - 1 && Map.TerrainAt(TX + 1, TY) != 'B'));
						if (bRailSide)
						{
							// Railings arch up toward the middle of the span: posts every four voxels,
							// a wooden handrail on top and a rope halfway down.
							const int32 RailH = 6 + FMath::RoundToInt(2.f * FMath::Sin(PI * Pos));
							const int32 RZ = BaseZ + Arch;
							if (bStoneBridge)
							{
								// A solid stone parapet with a capping course.
								C.Solid.Box(VX, VY, RZ, VX, VY, RZ + 4, ((Along / 3) % 2) ? CMPal::Stone1 : CMPal::Stone0);
								C.Solid.Set(VX, VY, RZ + 5, CMPal::Stone2);
							}
							else if (Along % 4 == 0) { C.Solid.Box(VX, VY, RZ, VX, VY, RZ + RailH, CMPal::WoodDark); }
							else { C.Solid.Set(VX, VY, RZ + RailH / 2, CMPal::Rope); }
							C.Solid.Set(VX, VY, RZ + RailH, CMPal::Wood0);
							C.Block.Box(VX, VY, RZ, VX, VY, RZ + 14, 1);
						}
						// Posts under the deck.
						if (!bStoneBridge && (WX % 8 == 0) && (WY % 8 == 0)) { C.Solid.Box(VX, VY, BaseZ - 6, VX, VY, BaseZ - 2, CMPal::WoodDark); }
					}
					continue;
				}

				const int32 FullTop = GroundTop(Map, TX, TY, LX, LY); // first empty voxel
				const int32 Top = T == 'R' ? CliffSlopeTop(Map, TX, TY, LX, LY, FullTop) : FullTop;
				if (Top < FullTop) { C.Block.Box(VX, VY, Top, VX, VY, FullTop - 1, 1); } // the cliff still blocks as a full block
				// Is this column on a cliff face (an edge over lower ground)?
				bool bOnFace = false;
				int32 FaceDX = 0, FaceDY = 0, FaceDrop = 0;
				if (T == 'R')
				{
					static const int32 Sides[4][2] = { {0, 1}, {1, 0}, {-1, 0}, {0, -1} }; // south first: the camera sees it
					for (const auto& S : Sides)
					{
						const bool bEdge = (S[0] == 1 && LX == TileVoxels - 1) || (S[0] == -1 && LX == 0) || (S[1] == 1 && LY == TileVoxels - 1) || (S[1] == -1 && LY == 0);
						if (!bEdge) continue;
						const TCHAR NT = Map.TerrainAt(TX + S[0], TY + S[1]);
						const int32 Drop = Map.HeightAt(TX, TY) - Map.HeightAt(TX + S[0], TY + S[1]);
						if (NT != 'R' || Drop > 0)
						{
							if (!bOnFace || Drop > FaceDrop) { FaceDX = S[0]; FaceDY = S[1]; FaceDrop = FMath::Max(Drop, 1); }
							bOnFace = true;
						}
					}
				}
				for (int32 Z = 0; Z < Top && Z < C.Solid.SZ; ++Z)
				{
					uint8 Col;
					const int32 Depth = Top - 1 - Z;
					if (T == 'R')
					{
						if (CliffStyle(TX, TY, bFreshwater) == 0)
						{
							Col = Depth == 0 ? (CMHash01(WX, WY, Z, 7) < 0.75f ? CMPal::Rock1 : CMPal::Sand2) : StrataColor(WX, WY, Z, TX, TY, bOnFace);
							// v0.8 pass 2: Tidewell's cliffs are grass to the edge on top (as on Matt's map).
							if (!bFreshwater && Map.InBounds(TX, TY) && Depth <= 1) { Col = Depth == 0 ? PickGrass(WX, WY) : CMPal::GrassDark1; }
						}
						else
						{
							// Grassy cliff tops on the boulders.
							Col = Depth == 0 ? PickGrass(WX, WY) : Depth == 1 ? CMPal::GrassDark1 : BoulderColor(WX, WY, Z, Depth, bOnFace);
						}
						// v0.7.1: the mountains past the map edge turn to hazy blue rock and snow up high,
						// blending into the painted mountains of the sky.
						if (!Map.InBounds(TX, TY))
						{
							const int32 Alt = (Z - BaseZ) / LevelVoxels; // levels above the base
							const int32 Edge = 16 + (int32)(CMHash01(WX >> 3, WY >> 3, 0, 241) * 4.f);
							if (Alt >= Edge + 8) { Col = Depth <= 2 || CMHash01(WX >> 1, WY >> 1, Z >> 1, 243) < 0.6f ? CMPal::CloudWhite : CMPal::CloudShade; }
							else if (Alt >= Edge) { Col = Depth == 0 ? CMPal::CloudWhite : (CMHash01(WX >> 1, WY >> 1, Z >> 1, 245) < 0.5f ? CMPal::Mountain0 : CMPal::Mountain1); }
						}
					}
					else if (T == 'C')
					{
						Col = CMPal::Black;
					}
					else if (Depth == 0)
					{
						switch (T)
						{
						case 'N':
						{
							// The tunnel floor: packed dark dirt with stones and the odd plank.
							const float S = CMHash01(WX, WY, 0, 19);
							Col = S < 0.08f ? CMPal::Pebble : S < 0.5f ? CMPal::Dirt0 : S < 0.85f ? CMPal::Dirt1 : CMPal::Path1;
							break;
						}
						case 'S': case 'X':
						{
							const float S = CMHash01(WX, WY, 0, 17);
							Col = S < 0.04f ? CMPal::Pebble : S < 0.45f ? CMPal::Sand0 : S < 0.8f ? CMPal::Sand1 : CMPal::Sand2;
							break;
						}
						case 'Z':
						{
							// Plank treads with a dark nosing every two voxels along the flight.
							FRamp Rp; RampAt(Map, TX, TY, Rp);
							const int32 Al = Rp.bNS ? WY : WX, Ac = Rp.bNS ? WX : WY;
							Col = (Ac % 4 == 3) ? CMPal::WoodDark : ((Al / 2) % 2 ? CMPal::Wood0 : CMPal::Wood1);
							if (const FCMPropEntry* St = Map.FindPropAt(TEXT("Stairs"), FIntPoint(TX, TY)); St && St->Get(TEXT("style")) == TEXT("stone"))
							{
								Col = (Al % 2 == 1) ? CMPal::Stone2 : (CMHash01(WX >> 1, WY >> 2, 0, 23) < 0.5f ? CMPal::Stone0 : CMPal::Stone1); // v0.8: stone steps
							}
							break;
						}
						case 'D': case 'U':
						{
							// v0.8.0: worn earth in soft patches (not voxel speckle), a meandering edge
							// that grass grows over, stones in little clusters.
							const float Patch = SmoothNoise(WX, WY, 4, 409);
							Col = Patch < 0.42f ? CMPal::Path0 : Patch < 0.8f ? CMPal::Path1 : CMPal::Dirt1;
							if (CMHash01(WX, WY, 0, 19) < 0.18f) { Col = Col == CMPal::Path0 ? CMPal::Path1 : CMPal::Path0; }
							const float ToGrass = DistToTerrain(Map, TX, TY, LX, LY, TEXT("GgTEO"));
							const float R = CMHash01(WX, WY, 0, 157);
							const float Edge = ToGrass + PathWobble(WX, WY) - 1.f; // < 0: grass has taken this bit back
							if (ToGrass < 6.f && Edge < 0.f) { Col = PickGrass(WX, WY); }
							else if (ToGrass < 6.f && Edge < 1.6f && R < 0.45f - Edge * 0.25f) { Col = R < 0.15f ? CMPal::GrassDark1 : PickGrass(WX, WY); }
							else if (SmoothNoise(WX, WY, 5, 411) > 0.8f && R > 0.72f) { Col = CMPal::Pebble; }
							else if (R > 0.985f) { Col = CMPal::Pebble; }
							break;
						}
						case 'T':
							Col = CMHash01(WX, WY, 0, 23) < 0.5f ? CMPal::GrassDark0 : CMPal::GrassDark2;
							break;
						case 'P': case 'Y':
							Col = PlazaColor(Map, TX, TY, LX, LY, nullptr);
							break;
						case 'H':
							Col = CMPal::Stone1;
							break;
						case 'V':
						{
							// v0.8 vegetable plot: tilled rows, dark furrows between them.
							const int32 Row = WY % 3;
							Col = Row == 0 ? CMPal::Dirt1 : (CMHash01(WX, WY, 0, 29) < 0.5f ? CMPal::Dirt0 : CMPal::Path1);
							break;
						}
						case 'M': case 'Q':
							// v0.8: packed stone under a scenery building or the town wall.
							Col = ((WX >> 1) + (WY >> 1)) % 3 == 0 ? CMPal::Stone0 : (CMHash01(WX, WY, 0, 31) < 0.5f ? CMPal::Stone1 : CMPal::Pebble);
							break;
						default:
						{
							Col = PickGrass(WX, WY);
							// Patchy, worn grass along dirt paths: bare spots, darker dirt and pebbles.
							if (T == 'G' || T == 'g')
							{
								const float ToPath = DistToTerrain(Map, TX, TY, LX, LY, TEXT("D"));
								// v0.8.0: the path's meandering edge spills onto the grass in places.
								if (ToPath < 3.f && ToPath + 1.f < PathWobble(WX, WY) - 1.f)
								{
									const float Patch = SmoothNoise(WX, WY, 4, 409);
									Col = Patch < 0.42f ? CMPal::Path0 : CMPal::Path1;
								}
								else if (ToPath < 3.f)
								{
									const float R = CMHash01(WX, WY, 0, 163), R2 = CMHash01(WX >> 1, WY >> 1, 1, 167);
									const float Chance = 0.5f - ToPath * 0.16f;
									if (R2 < Chance) { Col = R < 0.5f ? CMPal::Path1 : CMPal::Dirt0; }
									else if (R < 0.05f) { Col = CMPal::Pebble; }
								}
							}
							break;
						}
						}
					}
					else if (T == 'Z')
					{
						Col = Depth <= 1 ? CMPal::Wood1 : CMPal::WoodDark; // risers and the frame under the treads
					}
					else if (Depth <= 2 && T != 'S' && T != 'X' && T != 'N')
					{
						Col = (Depth == 1 && (T == 'G' || T == 'g' || T == 'T' || T == 'E' || T == 'O')) ? CMPal::GrassDark1 : CMPal::Dirt0;
					}
					else if (T == 'S' || T == 'X' || T == 'N')
					{
						Col = CMPal::Sand1;
					}
					else
					{
						Col = PickRock(WX, WY, Z);
					}
					C.Solid.Set(VX, VY, Z, Col);
				}

				// Ornate plaza: raised inlays and a stepped curb around the edge.
				if (T == 'P')
				{
					int32 Raise = 0;
					const uint8 Col = PlazaColor(Map, TX, TY, LX, LY, &Raise);
					for (int32 I = 0; I < Raise; ++I) { C.Solid.Set(VX, VY, Top + I, I == Raise - 1 ? Col : CMPal::Grout); }
				}

				// Wooden stairs: a stringer along each open side, posts and a handrail.
				if (T == 'Z')
				{
					FRamp Rp; RampAt(Map, TX, TY, Rp);
					const int32 Ac = Rp.bNS ? LX : LY;
					const bool bLo = Ac == 0 && (Rp.bNS ? Map.TerrainAt(TX - 1, TY) : Map.TerrainAt(TX, TY - 1)) != 'Z';
					const bool bHi = Ac == TileVoxels - 1 && (Rp.bNS ? Map.TerrainAt(TX + 1, TY) : Map.TerrainAt(TX, TY + 1)) != 'Z';
					if (bLo || bHi)
					{
						const int32 Al = Rp.bNS ? WY : WX;
						const int32 Line = FMath::RoundToInt(Rp.At(Al + 0.5f));
						if (Map.FindPropAt(TEXT("Stairs"), FIntPoint(TX, TY)))
						{
							// v0.8 stone flight: a low stone parapet instead of the wooden rail.
							C.Solid.Box(VX, VY, Top, VX, VY, Line + 4, StoneParapet(WX, WY, Line));
							C.Solid.Set(VX, VY, Line + 5, CMPal::Stone2);
						}
						else
						{
							C.Solid.Box(VX, VY, Top, VX, VY, Line + 1, CMPal::WoodDark); // stringer
							if (Al % 6 == 0) { C.Solid.Box(VX, VY, Line + 2, VX, VY, Line + 8, CMPal::WoodDark); }
							C.Solid.Set(VX, VY, Line + 9, CMPal::Wood0); // handrail
						}
					}
				}

				// Cliff face dressing (decor only: the collision stays the plain block).
				if (T == 'R' && bOnFace && FaceDY >= 0)
				{
					const int32 LipX = VX + FaceDX, LipY = VY + FaceDY;
					if (LipX >= 0 && LipY >= 0 && LipX < N && LipY < N)
					{
						const int32 BelowTop = BaseZ + Map.HeightAt(TX + FaceDX, TY + FaceDY) * LevelVoxels;
						if (CliffStyle(TX, TY, bFreshwater) == 0)
						{
							// Terraces: each cream cap juts out a voxel, so the face reads as stepped strata.
							for (int32 Z = BelowTop + LevelVoxels - 1; Z < Top - 1; Z += LevelVoxels)
							{
								if (((Z - BaseZ + 64) % LevelVoxels) != LevelVoxels - 1) continue;
								if (CMHash01(WX >> 2, WY >> 2, Z, 271) < 0.78f) { C.Decor.Set(LipX, LipY, Z, CMHash01(WX, WY, Z, 277) < 0.7f ? CMPal::Rock1 : CMPal::Sand2); }
							}
						}
						else if (Top - BelowTop >= 3 && !(FaceDY == 1 && IsWaterfallSource(Map, TX, TY))) // no grass where the water pours over
						{
							// A grassy lip curling over the edge, with tufts and the odd hanging blade.
							C.Decor.Set(LipX, LipY, Top - 1, PickGrass(WX, WY));
							if (CMHash01(WX, WY, 1, 281) < 0.5f) { C.Decor.Set(LipX, LipY, Top - 2, CMPal::GrassDark0); }
							if (CMHash01(WX, WY, 2, 283) < 0.25f) { C.Decor.Set(LipX, LipY, Top - 3, CMPal::GrassDark2); }
							if (CMHash01(WX, WY, 3, 293) < 0.45f) { C.Decor.Set(VX, VY, Top, CMPal::GrassTip); }
						}
					}
				}

				// Vines hanging down the south faces of cliffs (the faces the camera sees): painted
				// into the rock with leaf clumps poking out every few voxels.
				if (T == 'R' && LY == TileVoxels - 1)
				{
					const TCHAR Below = Map.TerrainAt(TX, TY + 1);
					const int32 BelowTop = BaseZ + Map.HeightAt(TX, TY + 1) * LevelVoxels;
					if (Below != 'R' && Below != 'C' && !IsWaterish(Below) && Top - BelowTop >= 6 && !IsWaterfallSource(Map, TX, TY)
						&& CMHash01(WX >> 2, TY, 1, 101) < 0.45f && CMHash01(WX, TY, 0, 97) < 0.8f)
					{
						// Curtains about four voxels wide, each strand its own length.
						const float Base = CMHash01(WX >> 2, TY, 5, 113);
						const int32 Len = 3 + (int32)((0.35f + 0.65f * Base) * CMHash01(WX, TY, 2, 103) * (Top - BelowTop - 2));
						for (int32 I = 0; I < Len; ++I)
						{
							const int32 Z = Top - 1 - I;
							if (Z <= BelowTop) break;
							C.Solid.Set(VX, VY, Z, (I + WX) % 3 == 0 ? CMPal::VineDark : CMPal::Vine);
							if (VY + 1 < N && CMHash01(WX, Z, 3, 107) < 0.45f) { C.Decor.Set(VX, VY + 1, Z, CMHash01(WX, Z, 4, 109) < 0.5f ? CMPal::Leaf0 : CMPal::LeafDark); }
						}
						// A tuft of leaves over the cliff edge.
						C.Decor.Set(VX, VY, Top, CMPal::Vine);
					}
				}

				// Waterfall: the river pours out of the cliff it starts in. v0.8: the rock face stays
				// (dark and wet, with mossy patches and hollows), the falling water is a translucent
				// animated sheet in front of it (ACMWaterfalls); here only a shallow channel of water
				// runs over the top to the lip. The rock beside a fall frames it, so neighbouring falls
				// read as separate ones.
				FFallPlan Fall;
				const bool bFallTile = T == 'R' && FallPlanAt(Map, TX, TY, Fall);
				if (bFallTile)
				{
					const bool bL = LX > 0 || IsWaterfallSource(Map, TX - 1, TY);
					const bool bR = LX < TileVoxels - 1 || IsWaterfallSource(Map, TX + 1, TY);
					// v0.7.8: a channel over the top only where a pond behind feeds it.
					if (Fall.Style == EFallStyle::Pond && bL && bR && Top - 1 >= 0 && Top - 1 < C.Solid.SZ)
					{
						for (int32 Z = BaseZ + Fall.TopR; Z < Top; ++Z) { C.Solid.Set(VX, VY, Z, CMPal::Empty); C.Block.Set(VX, VY, Z, 1); }
						const int32 WZ = BaseZ + Fall.TopR - 1;
						C.Solid.Set(VX, VY, WZ, CMPal::Empty);
						const float R = CMHash01(WX, WY, WZ, 611);
						C.Water.Set(VX, VY, WZ, LY >= TileVoxels - 2 && R < 0.6f ? CMPal::Foam : R < 0.5f ? CMPal::Fall0 : CMPal::WaterShallow);
					}
					if (LY >= TileVoxels - 2)
					{
						const int32 BelowTop = BaseZ + Map.HeightAt(TX, TY + 1) * LevelVoxels;
						for (int32 Z = FMath::Max(BelowTop - 6, 0); Z < Top - 1 && Z < C.Solid.SZ; ++Z)
						{
							if (C.Solid.Get(VX, VY, Z) == CMPal::Empty) continue;
							// Blocky hollows in the outer layer so the face has depth behind the water.
							if (LY == TileVoxels - 1 && Z > BelowTop && CMHash01(WX >> 1, TY, Z >> 1, 613) < 0.24f) { C.Solid.Set(VX, VY, Z, CMPal::Empty); continue; }
							const float R = CMHash01(WX, WY, Z, 617);
							const float M = CMHash01(WX >> 2, TY, Z >> 2, 619);
							C.Solid.Set(VX, VY, Z, M < 0.3f && R < 0.7f ? (R < 0.35f ? CMPal::Moss0 : CMPal::Moss1) : R < 0.55f ? CMPal::RockDark : R < 0.8f ? CMPal::Stone1 : CMPal::Rock0);
						}
					}
				}

				// v0.7.8: the fall's source (see FFallPlan).
				if (bFallTile)
				{
					const int32 RX = WX - Fall.X0 * TileVoxels;
					const bool bInside = RX >= 1 && RX < Fall.Width() - 1; // a voxel of rock frames the fall
					auto Wet = [&](int32 Z, uint32 Seed)
					{
						const float R = CMHash01(WX, WY, Z, Seed);
						const float M = CMHash01(WX >> 1, TY, Z >> 1, Seed + 2);
						return M < 0.25f && R < 0.7f ? (R < 0.35f ? CMPal::Moss0 : CMPal::Moss1) : R < 0.6f ? CMPal::RockDark : R < 0.85f ? CMPal::Stone1 : CMPal::Rock0;
					};
					auto Clear = [&](int32 Z)
					{
						if (Z < 0 || Z >= C.Solid.SZ) return;
						C.Solid.Set(VX, VY, Z, CMPal::Empty);
						C.Block.Set(VX, VY, Z, 1); // only the look changes: the cliff still blocks
					};
					if (Fall.Style == EFallStyle::Cascade && bInside && LY >= Fall.FaceLY)
					{
						// The upper part of the face is set back half a tile: a ledge with a plunge pool.
						const int32 Ledge = BaseZ + Fall.LedgeR;
						for (int32 Z = Ledge; Z < FMath::Max(Top, BaseZ + Fall.TopR + 2); ++Z) { Clear(Z); }
						if (LY < TileVoxels - 1)
						{
							Clear(Ledge - 1);
							C.Water.Set(VX, VY, Ledge - 1, CMHash01(WX, WY, 5, 631) < 0.25f ? CMPal::Foam : CMPal::WaterShallow);
							if (LY == Fall.FaceLY + 1 && RX >= 2 && RX < Fall.Width() - 2)
							{
								Clear(Ledge - 2);
								C.Water.Set(VX, VY, Ledge - 2, CMPal::WaterMid);
								C.Solid.Set(VX, VY, Ledge - 3, CMHash01(WX, 3, 7, 633) < 0.5f ? CMPal::BedMoss : CMPal::Pebble);
							}
							else { C.Solid.Set(VX, VY, Ledge - 2, CMHash01(WX, WY, 2, 635) < 0.5f ? CMPal::BedSand : CMPal::Pebble); }
						}
						else
						{
							// The lip: water spills over it, a few stones at the ends.
							const bool bStone = RX <= 2 || RX >= Fall.Width() - 3 || CMHash01(WX, 9, 9, 637) < 0.12f;
							Clear(Ledge - 1);
							if (bStone) { C.Solid.Set(VX, VY, Ledge - 1, CMHash01(WX, 1, 1, 639) < 0.5f ? CMPal::Stone1 : CMPal::RuinMoss); }
							else { C.Water.Set(VX, VY, Ledge - 1, CMPal::Foam); }
						}
					}
					if (Fall.Style == EFallStyle::Cascade && bInside && LY == Fall.FaceLY - 1)
					{
						// The set-back upper face: wet dark stone and moss.
						for (int32 Z = BaseZ + Fall.LedgeR; Z < BaseZ + Fall.TopR - 1 && Z < C.Solid.SZ; ++Z)
						{
							if (C.Solid.Get(VX, VY, Z) != CMPal::Empty) { C.Solid.Set(VX, VY, Z, Wet(Z, 641)); }
						}
					}
					if (Fall.Style != EFallStyle::Pond)
					{
						// The spring mouth(s) in the face, three voxels deep.
						const int32 Face = Fall.FaceLY; // first voxel row outside the face
						const int32 Hm = FallMouthHeight(Fall, RX);
						const int32 Zb = BaseZ + Fall.MouthR;
						const int32 Depth = 3;
						if (LY >= Face - Depth && LY < Face)
						{
							if (Hm > 0)
							{
								// The opening, water flowing out along its floor, foam where it tips over.
								for (int32 Z = Zb + 1; Z <= Zb + Hm; ++Z) { Clear(Z); }
								Clear(Zb);
								C.Water.Set(VX, VY, Zb, LY == Face - 1 ? CMPal::Foam : (CMHash01(WX, WY, Zb, 643) < 0.5f ? CMPal::Fall0 : CMPal::WaterShallow));
								C.Solid.Set(VX, VY, Zb - 1, LY == Face - 1 ? CMPal::Stone1 : CMPal::RockDark); // the lip, wet bed
							}
							else if (LY == Face - 1)
							{
								// Wet dark stone around the mouths, moss above them.
								const int32 Near = FMath::Max(FallMouthHeight(Fall, RX - 1), FallMouthHeight(Fall, RX + 1));
								for (int32 Z = Zb - 1; Z <= Zb + FMath::Max(Near, 1) + 2 && Z < C.Solid.SZ; ++Z)
								{
									if (C.Solid.Get(VX, VY, Z) != CMPal::Empty) { C.Solid.Set(VX, VY, Z, Wet(Z, 645)); }
								}
							}
						}
						if (LY == Face - Depth - 1 && Hm > 0)
						{
							// The dark back of the mouth, where the water comes from.
							for (int32 Z = Zb; Z <= Zb + Hm && Z < C.Solid.SZ; ++Z) { C.Solid.Set(VX, VY, Z, CMPal::Black); }
						}
						if (LY == Face - 1 && Hm > 0 && Zb + Hm + 1 < C.Solid.SZ)
						{
							// Moss and a drip of vine over the arch.
							const float R = CMHash01(WX, 5, Zb, 647);
							if (R < 0.6f) { C.Solid.Set(VX, VY, Zb + Hm + 1, R < 0.3f ? CMPal::Moss0 : CMPal::Moss1); }
							if (R < 0.15f && Hm > 2) { C.Decor.Set(VX, VY, Zb + Hm, CMPal::Vine); }
						}
					}
				}
				// v0.7.8: the spring-fed pond on the cliff top behind a Pond fall, and its channel to the lip.
				{
					// The pond spreads a tile to each side where the rock is as high.
					FFallPlan Below;
					int32 PondDX = 0;
					bool bPond = false;
					for (int32 DXT = 0; DXT <= 1 && !bPond; ++DXT)
						for (const int32 Sg : { 1, -1 })
						{
							if (T == 'R' && FallPlanAt(Map, TX + DXT * Sg, TY + 1, Below) && Below.Style == EFallStyle::Pond && Top >= BaseZ + Below.TopR && Map.HeightAt(TX, TY) * LevelVoxels == Below.TopR)
							{
								PondDX = DXT * Sg; bPond = true; break;
							}
							if (DXT == 0) break;
						}
					if (bPond)
					{
						// Voxel offsets from the middle of the fall's tile, one tile north.
						const float PX = (LX + 0.5f) - PondDX * TileVoxels - TileVoxels * 0.5f;
						const float DX = PX / 9.5f, DY = (LY + 0.5f - 3.8f) / 3.3f;
						const float D = DX * DX + DY * DY;
						const bool bChannel = PondDX == 0 && LY >= 5 && LX >= 1 && LX <= TileVoxels - 2;
						for (int32 Z = Top; Z < Top + 10 && Z < C.Decor.SZ && (D < 1.f || bChannel); ++Z) { C.Decor.Set(VX, VY, Z, CMPal::Empty); }
						const int32 Surf = BaseZ + Below.TopR - 1; // level, whatever the bumps of the rock top
						if ((D < 1.f || bChannel) && Surf >= 1 && Surf < C.Solid.SZ)
						{
							for (int32 Z = Surf + 1; Z < Top && Z < C.Solid.SZ; ++Z) { C.Solid.Set(VX, VY, Z, CMPal::Empty); C.Block.Set(VX, VY, Z, 1); }
							C.Solid.Set(VX, VY, Surf, CMPal::Empty); C.Block.Set(VX, VY, Surf, 1);
							const bool bSpring = D < 0.05f;
							C.Water.Set(VX, VY, Surf, bSpring ? CMPal::Foam : D < 0.45f ? CMPal::Water0 : CMPal::WaterShallow);
							if (D < 0.55f && Surf - 1 >= 1)
							{
								C.Solid.Set(VX, VY, Surf - 1, CMPal::Empty); C.Block.Set(VX, VY, Surf - 1, 1);
								C.Water.Set(VX, VY, Surf - 1, CMPal::WaterMid);
								C.Solid.Set(VX, VY, Surf - 2, CMHash01(WX, WY, 3, 651) < 0.4f ? CMPal::BedMoss : CMPal::Pebble);
							}
							else { C.Solid.Set(VX, VY, Surf - 1, CMHash01(WX, WY, 4, 653) < 0.5f ? CMPal::BedSand : CMPal::Pebble); }
						}
						else if (D < 1.9f && Top + 4 < C.Solid.SZ)
						{
							// Banks: reeds and cattails, the odd stone.
							const float R = CMHash01(WX, WY, 6, 655);
							if (R < 0.12f) { C.Solid.Set(VX, VY, Top, CMPal::Stone1); }
							else if (R < 0.5f)
							{
								const int32 RH = 2 + (int32)(CMHash01(WX, WY, 7, 657) * 3.f);
								for (int32 Z = 0; Z < RH; ++Z) { C.Sway.Set(VX, VY, Top + Z, Z == RH - 1 && R < 0.25f ? CMPal::Cattail : (R < 0.35f ? CMPal::Reed : CMPal::ReedDark)); }
							}
						}
					}
				}

				// River banks: reeds with cattails along the water, the odd mossy stone at the edge.
				if ((T == 'G' || T == 'g' || T == 'T' || T == 'S') && Map.HeightAt(TX, TY) == 0)
				{
					const float BD = BankDistance(Map, TX, TY, LX, LY);
					if (BD < 3.5f)
					{
						const float R = CMHash01(WX, WY, 8, 73);
						if (BD < 1.5f && CMHash01(WX >> 1, WY >> 1, 9, 79) < 0.06f)
						{
							C.Solid.Set(VX, VY, Top, CMHash01(WX, WY, 10, 83) < 0.5f ? CMPal::Stone1 : CMPal::RuinMoss);
						}
						else if (T != 'S' && R < 0.22f)
						{
							const int32 H = 4 + (int32)(CMHash01(WX, WY, 11, 89) * 4.f);
							for (int32 Z = 0; Z < H; ++Z) { C.Sway.Set(VX, VY, Top + Z, Z < H / 2 ? CMPal::ReedDark : CMPal::Reed); }
							if (R < 0.05f) { C.Sway.Set(VX, VY, Top + H, CMPal::Cattail); C.Sway.Set(VX, VY, Top + H + 1, CMPal::Cattail); }
						}
					}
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
						C.Solid.Box(VX, VY, Top, VX, VY, Top + 6, CMPal::WoodDark);
						C.Solid.Set(VX, VY, Top + 7, CMPal::Wood0);
					}
					else if (bRail)
					{
						C.Solid.Set(VX, VY, Top + 3, CMPal::Wood1);
						C.Solid.Set(VX, VY, Top + 6, CMPal::Wood0);
					}
					if (bPost || bRail) { C.Block.Box(VX, VY, Top, VX, VY, Top + 7, 1); }
				}

				// v0.8: the stone town wall (Q): coursed blocks about 2.5 m high with merlons on top,
				// six voxels thick across the run.
				if (T == 'Q')
				{
					auto IsWall = [&Map](int32 X, int32 Y) { const TCHAR N = Map.TerrainAt(X, Y); return N == 'Q' || N == 'M'; };
					const bool bNS = IsWall(TX, TY - 1) || IsWall(TX, TY + 1);
					const int32 Ac = bNS ? LX : LY, Al = bNS ? WY : WX;
					if (Ac >= 1 && Ac <= 6)
					{
						const int32 WallH = 18;
						for (int32 Z = 0; Z < WallH; ++Z)
						{
							const int32 Course = Z / 3;
							const bool bJoint = Z % 3 == 2 || ((Al + Course * 2) % 5 == 0);
							const float R = CMHash01(Al / 5, Course, Ac, 337);
							C.Solid.Set(VX, VY, Top + Z, bJoint ? CMPal::Grout : (R < 0.4f ? CMPal::Stone0 : R < 0.8f ? CMPal::Stone1 : CMPal::Stone2));
						}
						const bool bMerlon = (Al / 3) % 2 == 0;
						if (Ac == 1 || Ac == 6) { if (bMerlon) { C.Solid.Box(VX, VY, Top + WallH, VX, VY, Top + WallH + 2, CMPal::Stone2); } }
						else { C.Solid.Set(VX, VY, Top + WallH, CMPal::Stone2); } // walkway cap
						C.Block.Box(VX, VY, Top, VX, VY, Top + WallH + 4, 1);
					}
				}
				// v0.8: crops on the vegetable plots (no collision): leafy rows with the odd ripe vegetable.
				if (T == 'V' && WY % 3 == 1)
				{
					const float R = CMHash01(WX, WY, 1, 341);
					const int32 Bed = (TX * 7 + TY * 3) % 3;
					if (R < 0.7f)
					{
						C.Decor.Set(VX, VY, Top, R < 0.35f ? CMPal::Leaf0 : CMPal::LeafDark);
						if (Bed == 0 && R < 0.3f) { C.Decor.Set(VX, VY, Top + 1, CMPal::Leaf1); C.Decor.Set(VX, VY, Top + 2, CMPal::Leaf2); } // tall greens
						else if (R < 0.08f) { C.Decor.Set(VX, VY, Top + 1, Bed == 1 ? CMPal::Apple : (Bed == 2 ? CMPal::Cheese : CMPal::Soup)); } // tomatoes, squash, carrots
					}
				}
				// v0.8: a scenery building's footprint blocks (the building is a prop over it).
				if (T == 'M') { C.Block.Box(VX, VY, Top, VX, VY, Top + 20, 1); }

				// Decoration on walkable tiles.
				if (T == 'T')
				{
					// Tall grass is built per tile as swaying, cuttable tufts (ACMArea::BuildGrass).
				}
				else if (T == 'G' || T == 'g')
				{
					const float R = CMHash01(WX, WY, 3, 37);
					const float FlowerChance = T == 'g' ? 0.035f : 0.004f;
					if (R < FlowerChance)
					{
						// v0.8.0 (Matt): tiny flowers, a thin stem and a little head finer than a voxel (SecSway).
						static const uint8 Flowers[4] = { CMPal::FlowerPink, CMPal::FlowerWhite, CMPal::FlowerYellow, CMPal::FlowerBlue };
						C.Flowers.Add({ FIntVector(VX, VY, Top), Flowers[CMHash(WX, WY, 4, 41) % 4], (uint8)(CMHash(WX, WY, 5, 43) % 4) });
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
				if (T == 'G' || T == 'g')
				{
					// Scattered bushes, ferns and, near cliffs, crystal clusters.
					const float R = CMHash01(TX, TY, 9, 113);
					const int32 SX = TX * TileVoxels + 2 + (int32)(CMHash(TX, TY, 1, 127) % 4) - OX;
					const int32 SY = TY * TileVoxels + 2 + (int32)(CMHash(TX, TY, 2, 131) % 4) - OY;
					const int32 SZ0 = BaseZ + Map.HeightAt(TX, TY) * LevelVoxels;
					bool bNearCliff = false;
					for (int32 D = 0; D < 4; ++D)
					{
						static const int32 N4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
						bNearCliff |= Map.TerrainAt(TX + N4[D][0], TY + N4[D][1]) == 'R';
					}
					const bool bNearWater = IsWaterish(Map.TerrainAt(TX + 1, TY)) || IsWaterish(Map.TerrainAt(TX - 1, TY))
						|| IsWaterish(Map.TerrainAt(TX, TY + 1)) || IsWaterish(Map.TerrainAt(TX, TY - 1));
					if ((bNearCliff && R < 0.06f) || (bFreshwater && !bNearWater && R < 0.014f)) { /* a gatherable crystal cluster (ACMShardCluster) */ }
					else if (!bNearWater && R > 0.06f && R < 0.095f) { BuildBush(C.Solid, SX, SY, SZ0, CMHash(TX, TY, 4, 139)); }
					else if (R > 0.095f && R < 0.16f) { BuildFern(C.Sway, SX, SY, SZ0, CMHash(TX, TY, 5, 149)); }
					else
					{
						// v0.7.8: blade tufts where grass meets something: tall ones by the tall grass, short
						// ones by trees, rocks, fences, walls and path edges, now and then out in the open.
						bool bByTall = false, bByEdge = false;
						for (int32 D = 0; D < 8; ++D)
						{
							static const int32 N8[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 } };
							const TCHAR NT = Map.TerrainAt(TX + N8[D][0], TY + N8[D][1]);
							bByTall |= NT == 'T';
							bByEdge |= NT == 'E' || NT == 'O' || NT == 'F' || NT == 'H' || NT == 'Q' || NT == 'M' || NT == 'D' || NT == 'P' || NT == 'R';
						}
						const float RT = CMHash01(TX, TY, 11, 151);
						const bool bTall = bByTall && RT < 0.45f;
						static IConsoleVariable* Tufts = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Grass.Tufts"));
						if ((!Tufts || Tufts->GetInt() != 0) && (bTall || (bByTall && RT < 0.7f) || (bByEdge && RT < 0.22f) || RT < 0.025f))
						{
							const uint32 TS = CMHash(TX, TY, 12, 157);
							BuildBladeTuft(C.Sway, TX * TileVoxels + 1 + (int32)(TS % 6) - OX, TY * TileVoxels + 1 + (int32)((TS >> 4) % 6) - OY, SZ0, TS, bTall);
						}
					}
					continue;
				}
				if (T != 'E' && T != 'O') continue;
				const int32 CX = TX * TileVoxels + TileVoxels / 2 - OX;
				const int32 CY = TY * TileVoxels + TileVoxels / 2 - OY;
				const int32 Z0 = BaseZ + Map.HeightAt(TX, TY) * LevelVoxels;
				const uint32 Seed = CMHash(TX, TY, 0, 53);
				if (T == 'E')
				{
					const int32 JX = (int32)(Seed % 3) - 1, JY = (int32)((Seed >> 4) % 3) - 1;
					// v0.7.8: only the trunk is terrain; the leafy crown rustles on its own (SpawnSwayTrees).
					if ((Seed >> 8) % 5 < 2) { BuildBroadleaf(C.Solid, CX + JX, CY + JY, Z0, Seed, true, CVarTreeCrowns.GetValueOnAnyThread() == 0); }
					else
					{
						// Only the trunk is terrain; the canopy sways on its own (SpawnSwayTrees).
						const int32 TrunkH = 5 + (Seed % 2);
						C.Solid.Box(CX + JX - 1, CY + JY - 1, Z0, CX + JX, CY + JY, Z0 + TrunkH, CMPal::Trunk);
					}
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
			if (Type == TEXT("Ruin"))
			{
				if (!ChunkRect.Contains(E.Tile)) continue;
				const int32 Z0 = BaseZ + Map.HeightAt(E.Tile.X, E.Tile.Y) * LevelVoxels;
				BuildRuin(WG, E.Tile.X * TileVoxels + TileVoxels / 2, E.Tile.Y * TileVoxels + TileVoxels / 2, Z0, CMHash(E.Tile.X, E.Tile.Y, 0, 151));
				continue;
			}
			if (Type == TEXT("CargoDeck"))
			{
				// Four tiles across, five along; it may straddle a chunk border (voxels outside are dropped).
				if (!FIntRect(ChunkRect.Min - FIntPoint(5, 6), ChunkRect.Max + FIntPoint(1, 1)).Contains(E.Tile)) continue;
				BuildCargoDeck(WG, E.Tile.X * TileVoxels, E.Tile.Y * TileVoxels, BaseZ, 4 * TileVoxels, 5 * TileVoxels);
				continue;
			}
			if (Type.StartsWith(TEXT("Dock")))
			{
				// Props may lean over chunk borders a little; build them for neighbors too.
				if (!ChunkRect.Contains(E.Tile) && !FIntRect(ChunkRect.Min - FIntPoint(1, 1), ChunkRect.Max + FIntPoint(1, 1)).Contains(E.Tile)) continue;
				const int32 Z0 = BaseZ + Map.HeightAt(E.Tile.X, E.Tile.Y) * LevelVoxels;
				const int32 Kind = Type == TEXT("DockBarrels") ? 0 : Type == TEXT("DockCrates") ? 1 : 2;
				const int32 Dir = Type.EndsWith(TEXT("N")) ? 0 : Type.EndsWith(TEXT("E")) ? 1 : Type.EndsWith(TEXT("S")) ? 2 : 3;
				BuildDockProp(WG, E.Tile.X * TileVoxels + TileVoxels / 2, E.Tile.Y * TileVoxels + TileVoxels / 2, Z0, Kind, Dir, CMHash(E.Tile.X, E.Tile.Y, 0, 77));
				continue;
			}
			if (!Type.StartsWith(TEXT("Boat"))) continue;
			if (!bFreshwater) continue; // v0.7.1: sea boats are built by BuildSea, to ride the swell
			if (!ChunkRect.Contains(E.Tile)) continue;
			BuildBoat(WG, E.Tile.X * TileVoxels + TileVoxels / 2, E.Tile.Y * TileVoxels + TileVoxels / 2, Type == TEXT("BoatEW"));
		}

		// Pass 4 (v0.8): the town's scenery props from the map's [props] section.
		for (const FCMPropEntry& P : Map.Props)
		{
			if (CMTownProps::Height(P.Type) <= 0 || !P.Overlaps(ChunkRect)) continue;
			const int32 Z0 = BaseZ + Map.HeightAt((P.Min.X + P.Max.X) / 2, (P.Min.Y + P.Max.Y) / 2) * LevelVoxels;
			CMTownProps::Build(C.Solid, C.Decor, C.Block, OX, OY, Z0, P, Map);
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
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WaterMat(TEXT("/Game/Voxel/M_VoxelWater.M_VoxelWater"));
	if (WaterMat.Succeeded()) { WaterMaterial = WaterMat.Object; }
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SwayMat(TEXT("/Game/Voxel/M_VoxelSway.M_VoxelSway"));
	if (SwayMat.Succeeded()) { SwayMaterial = SwayMat.Object; }
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FadeMat(TEXT("/Game/Voxel/M_VoxelFade.M_VoxelFade"));
	if (FadeMat.Succeeded()) { FadeMaterial = FadeMat.Object; }

	EnemyClasses.Add(TEXT("Capling"), ACMCapling::StaticClass());
	EnemyClasses.Add(TEXT("Slime"), ACMSlime::StaticClass());
	EnemyClasses.Add(TEXT("Shoalcrab"), ACMSlime::StaticClass()); // old maps: crabs became slimes
	EnemyClasses.Add(TEXT("Tuskboar"), ACMTuskboar::StaticClass());
	EnemyClasses.Add(TEXT("Thornhorn"), ACMTuskboar::StaticClass()); // older map files
	EnemyClasses.Add(TEXT("CrystalSnapper"), ACMCrystalSnapper::StaticClass());
	EnemyClasses.Add(TEXT("Mossback"), ACMCrystalSnapper::StaticClass()); // older map files
}

bool ACMArea::LoadMap()
{
	Map = FCMTileMap();
	LayoutSuggestions.Reset();
	if (WorldData.IsValid() && WorldData->Regions.IsValidIndex(RegionIndex))
	{
		// v0.7.9: a region of the world (layout edits and the world's carves are already in).
		Map = WorldData->Regions[RegionIndex].Map;
		LayoutSuggestions = WorldData->Regions[RegionIndex].Suggestions;
	}
	else
	{
		FString Error;
		if (!Map.LoadFromFile(FCMTileMap::MapDataPath(MapName), Error))
		{
			UE_LOG(LogCrystal, Error, TEXT("ACMArea: %s"), *Error);
			return false;
		}
		// v0.7.8 (dev and test builds): the Town Layout Editor's edits, before anything is built.
		CMLayout::Apply(Map, MapName, &LayoutSuggestions, true);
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
			Hs.TopZ = Hs.GroundZ + HouseWallH + Span + 1;
			// v0.8: the map's [props] Building line over this house names its roof and its inside.
			if (const FCMPropEntry* B = Map.Props.FindByPredicate([&Hs](const FCMPropEntry& P) { return P.Type == TEXT("Building") && P.Contains(Hs.Min); }))
			{
				const FString Roof = B->Get(TEXT("roof"));
				static const TMap<FString, TPair<uint8, uint8>> RoofColors = {
					{ TEXT("red"), { CMPal::RoofRed0, CMPal::RoofRed1 } },     { TEXT("teal"), { CMPal::RoofTeal0, CMPal::RoofTeal1 } },
					{ TEXT("slate"), { CMPal::RoofSlate0, CMPal::RoofSlate1 } }, { TEXT("blue"), { CMPal::RugBlue, CMPal::BookBlue } },
					{ TEXT("orange"), { CMPal::Clay, CMPal::ClayDark } },     { TEXT("dark"), { CMPal::Iron, CMPal::CliffCrack } },
					{ TEXT("thatch"), { CMPal::Bread, CMPal::Apron } },        { TEXT("wood"), { CMPal::ChestWood, CMPal::ChestWoodDark } },
				};
				if (const TPair<uint8, uint8>* RC = RoofColors.Find(Roof)) { Hs.Roof0 = RC->Key; Hs.Roof1 = RC->Value; }
				const FString Kind = B->Get(TEXT("kind"));
				Hs.Interior = Kind == TEXT("inn") ? InteriorInn : Kind == TEXT("tavern") ? InteriorTavern : B->Has(TEXT("start")) ? InteriorHero : InteriorHome;
				const FString Shape = B->Get(TEXT("shape"));
				Hs.RoofShape = Shape == TEXT("hip") ? 1 : Shape == TEXT("cross") ? 2 : Shape == TEXT("wings") ? 3 : 0;
				Hs.bTimber = B->Get(TEXT("timber")) == TEXT("1");
				Hs.bSmoke = B->Get(TEXT("smoke")) == TEXT("1");
				Hs.bSteps = B->Get(TEXT("steps")) == TEXT("1");
				if (B->Has(TEXT("forge_x"))) { Hs.ForgeVX = FCString::Atoi(*B->Get(TEXT("forge_x"))) * TileVoxels + TileVoxels / 2; }
			}
			// A shopkeeper (items) or smith (weapons and armor) placed inside makes it a shop.
			for (const FCMSpawnEntry& E : Map.Spawns)
			{
				if (E.Tile.X < Hs.Min.X || E.Tile.X > Hs.Max.X || E.Tile.Y < Hs.Min.Y || E.Tile.Y > Hs.Max.Y) continue;
				if (E.Type == TEXT("NPC_Shopkeeper")) { Hs.Shop = 1; }
				else if (E.Type == TEXT("NPC_Smith")) { Hs.Shop = 2; }
			}
			if (Hs.Shop)
			{
				const int32 IX0 = Hs.Min.X * TileVoxels + 2, IX1 = (Hs.Max.X + 1) * TileVoxels - 3;
				Hs.KeeperVoxel = FIntPoint((IX0 + IX1) / 2 + (Hs.Shop == 2 ? 8 : 0), Hs.Min.Y * TileVoxels + 2 + ShopBackDepth(Hs) + 8); // v0.8: in the middle of the aisle behind the counter
			}
			Houses.Add(Hs);
		}
	// A spawn "ChestHidden" inside a home puts that home's treasure behind a folding screen.
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		if (E.Type != TEXT("ChestHidden")) continue;
		for (FHouse& Hs : Houses)
		{
			if (!Hs.Shop && E.Tile.X >= Hs.Min.X && E.Tile.X <= Hs.Max.X && E.Tile.Y >= Hs.Min.Y && E.Tile.Y <= Hs.Max.Y) { Hs.bHiddenChest = true; }
		}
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

// ---------------------------------------------------------------------------------------------
// v0.7.9: chunk streaming. Chunk data is built on worker threads; the game thread only puts a
// finished chunk into the world, a little each frame, and cooks its collision in the background.
// ---------------------------------------------------------------------------------------------

struct ACMArea::FStreamState
{
	enum EStep : uint8 { Data, Sections, SectionsDecor, SectionsWater, Collision, Cooking, Done };
	struct FSlot
	{
		TSharedPtr<FChunkBuild, ESPMode::ThreadSafe> Build;
		TFuture<void> Task;
		UProceduralMeshComponent* Mesh = nullptr; // the ground and its collision; kept alive by ACMArea::ChunkMeshes
		UProceduralMeshComponent* Extra[2] = { nullptr, nullptr }; // decoration, water: meshes of their own, so no one step is long
		EStep Step = Data;
		bool bReady = false;                      // collision is in place
		UBodySetup* SetupBefore = nullptr;
		double CookStart = 0.0;
	};
	TMap<FIntPoint, FSlot> Slots; // by chunk coordinate (first tile / 16, this area's frame)
	TArray<TFuture<void>> Orphans; // builds of chunks no longer wanted, still running
	mutable TMap<FIntPoint, uint8> Ownership;
	FIntPoint Focus = FIntPoint(MIN_int32, MIN_int32);
	bool bAll = false;
	int32 Built = 0;
	double WorstStepMs = 0.0, WorstMeshMs = 0.0, WorstCollisionMs = 0.0, LastLog = 0.0;
};

namespace
{
	/** Everything about one chunk that needs no game thread. Mask: 16 x 16, false where another region owns the tile. */
	/** An axis-aligned box into a mesh (for the tiny flowers, finer than the voxel grid). */
	void AddBox(FCMMeshData& M, const FVector& Min, const FVector& Max, const FLinearColor& Col)
	{
		static const int32 Faces[6][4] = { { 0, 2, 6, 4 }, { 1, 5, 7, 3 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 6, 7, 5 } };
		static const FVector Normals[6] = { FVector(-1, 0, 0), FVector(1, 0, 0), FVector(0, -1, 0), FVector(0, 1, 0), FVector(0, 0, -1), FVector(0, 0, 1) };
		auto Corner = [&](int32 I) { return FVector(I & 1 ? Max.X : Min.X, I & 2 ? Max.Y : Min.Y, I & 4 ? Max.Z : Min.Z); };
		for (int32 F = 0; F < 6; ++F)
		{
			if (F == 4) continue; // nobody sees the underside
			const int32 B0 = M.Vertices.Num();
			for (int32 K = 0; K < 4; ++K) { M.Vertices.Add(Corner(Faces[F][K])); M.Normals.Add(Normals[F]); M.Colors.Add(Col); }
			M.UVs.Add(FVector2D(0, 0)); M.UVs.Add(FVector2D(1, 0)); M.UVs.Add(FVector2D(1, 1)); M.UVs.Add(FVector2D(0, 1));
			// Same winding rule as the greedy mesher (CMVoxelMesher::Build).
			const FVector Cross = FVector::CrossProduct(M.Vertices[B0 + 1] - M.Vertices[B0], M.Vertices[B0 + 3] - M.Vertices[B0]);
			if (FVector::DotProduct(Cross, Normals[F]) > 0.f) { M.Triangles.Append({ B0, B0 + 2, B0 + 1, B0, B0 + 3, B0 + 2 }); }
			else { M.Triangles.Append({ B0, B0 + 1, B0 + 2, B0, B0 + 2, B0 + 3 }); }
		}
	}

	/**
	 * v0.8.0 (Matt): tiny flowers. A thin stem about a voxel tall and a head a third of a voxel across:
	 * a centre with four petals (a daisy), a little cup, or a tiny cluster, so a meadow reads as
	 * many small flowers instead of single coloured blocks.
	 */
	void AddTinyFlowers(FChunkBuild& B, const FVector& Origin)
	{
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		const FLinearColor Stem = Pal[CMPal::GrassDark1], Core = Pal[CMPal::FlowerYellow], White = Pal[CMPal::FlowerWhite];
		for (const FChunkBuild::FFlower& F : B.Flowers)
		{
			const uint32 H = CMHash(F.V.X, F.V.Y, F.V.Z, 977);
			const FVector Foot = Origin + FVector((F.V.X + 0.2f + (H % 7) * 0.09f) * VoxelSize, (F.V.Y + 0.2f + ((H >> 3) % 7) * 0.09f) * VoxelSize, F.V.Z * VoxelSize);
			const float SH = VoxelSize * (0.7f + ((H >> 6) % 5) * 0.12f); // stem height
			const float T = 0.9f, P = 2.2f;
			AddBox(B.SwayMesh, Foot - FVector(T * 0.5f, T * 0.5f, 0.f), Foot + FVector(T * 0.5f, T * 0.5f, SH), Stem);
			if ((H >> 9) & 1) { AddBox(B.SwayMesh, Foot + FVector(0.f, T * 0.5f, SH * 0.35f), Foot + FVector(2.4f, T * 0.5f + 1.2f, SH * 0.35f + 0.8f), Stem); } // a leaf
			const FVector Head = Foot + FVector(0, 0, SH);
			const FLinearColor Pet = Pal[F.Petal];
			const FLinearColor Mid = F.Petal == CMPal::FlowerYellow ? White : Core;
			switch (F.Kind)
			{
			case 0: case 1: // a daisy: centre and four petals
				AddBox(B.SwayMesh, Head + FVector(-P * 0.5f, -P * 0.5f, 0.f), Head + FVector(P * 0.5f, P * 0.5f, P * 0.6f), Mid);
				AddBox(B.SwayMesh, Head + FVector(P * 0.5f, -P * 0.5f, 0.f), Head + FVector(P * 1.4f, P * 0.5f, P * 0.45f), Pet);
				AddBox(B.SwayMesh, Head + FVector(-P * 1.4f, -P * 0.5f, 0.f), Head + FVector(-P * 0.5f, P * 0.5f, P * 0.45f), Pet);
				AddBox(B.SwayMesh, Head + FVector(-P * 0.5f, P * 0.5f, 0.f), Head + FVector(P * 0.5f, P * 1.4f, P * 0.45f), Pet);
				AddBox(B.SwayMesh, Head + FVector(-P * 0.5f, -P * 1.4f, 0.f), Head + FVector(P * 0.5f, -P * 0.5f, P * 0.45f), Pet);
				break;
			case 2: // a little cup (tulip-like)
				AddBox(B.SwayMesh, Head + FVector(-P * 0.7f, -P * 0.7f, 0.f), Head + FVector(P * 0.7f, P * 0.7f, P * 1.3f), Pet);
				break;
			default: // a tiny cluster of three buds
				AddBox(B.SwayMesh, Head + FVector(-P * 0.9f, -P * 0.5f, 0.f), Head + FVector(0.f, P * 0.4f, P * 0.8f), Pet);
				AddBox(B.SwayMesh, Head + FVector(0.1f, -P * 0.2f, P * 0.3f), Head + FVector(P * 0.9f, P * 0.7f, P * 1.1f), Pet);
				AddBox(B.SwayMesh, Head + FVector(-P * 0.3f, -P * 1.1f, P * 0.2f), Head + FVector(P * 0.5f, -P * 0.3f, P * 0.9f), Pet * 0.85f);
				break;
			}
		}
	}

	/**
	 * v0.8.0: the swaying plants bend by height above the ground: the vertex colour's alpha carries
	 * that weight (0 at the foot, 1 from about half a metre up) for M_VoxelSway's bend.
	 */
	void SetSwayWeights(const FCMTileMap& Map, FChunkBuild& B)
	{
		const float Full = VoxelSize * 4.f;
		for (int32 I = 0; I < B.SwayMesh.Vertices.Num(); ++I)
		{
			const FVector& V = B.SwayMesh.Vertices[I];
			// Nudge inward along the face so a vertex on a tile edge reads the tile its plant stands on.
			const FVector Q = V - B.SwayMesh.Normals[I] * 0.5f;
			const int32 TX = B.ChunkTile.X + FMath::FloorToInt(Q.X / TileSize), TY = B.ChunkTile.Y + FMath::FloorToInt(Q.Y / TileSize);
			const float Ground = Map.HeightAt(TX, TY) * LevelVoxels * VoxelSize;
			B.SwayMesh.Colors[I].A = FMath::Clamp((V.Z - Ground) / Full, 0.f, 1.f);
		}
	}

	/**
	 * v0.8.0: how many voxels up from Z 0 the ground of world voxel column (WX, WY) is certainly
	 * solid, whichever chunk (or neighbouring region) builds it. Every column is filled from Z 0:
	 * water beds sit at least BaseZ - 17 high (the deepest shelf), and land never drops more than
	 * a level below the lowest tile around it (cliff slopes, ramps and banks only blend between
	 * neighbouring heights). Water nearby, or anything else in doubt, gives the bed's floor.
	 */
	int32 SolidFloorAt(const FCMTileMap& Map, int32 WX, int32 WY)
	{
		const int32 TX = FMath::FloorToInt((float)WX / TileVoxels), TY = FMath::FloorToInt((float)WY / TileVoxels);
		constexpr int32 BedFloor = BaseZ - 17;
		int32 MinH = MAX_int32;
		for (int32 DY = -1; DY <= 1; ++DY)
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				if (IsWaterish(Map.TerrainAt(TX + DX, TY + DY))) return BedFloor;
				MinH = FMath::Min(MinH, Map.HeightAt(TX + DX, TY + DY));
			}
		return FMath::Max(BedFloor, BaseZ + (MinH - 1) * LevelVoxels);
	}

	/** The faces of chunk B's Solid grid hidden by the neighbouring chunks' ground and by the earth below. */
	void HiddenBoundsFor(const FCMTileMap& Map, const FChunkBuild& B, CMVoxelMesher::FHiddenBounds& Out)
	{
		const int32 N = ChunkTiles * TileVoxels;
		const int32 OX = B.ChunkTile.X * TileVoxels, OY = B.ChunkTile.Y * TileVoxels;
		Out.bBottom = true;
		for (TArray<int16>& A : Out.Side) { A.SetNumUninitialized(N); }
		for (int32 I = 0; I < N; ++I)
		{
			Out.Side[0][I] = (int16)SolidFloorAt(Map, OX - 1, OY + I);
			Out.Side[1][I] = (int16)SolidFloorAt(Map, OX + N, OY + I);
			Out.Side[2][I] = (int16)SolidFloorAt(Map, OX + I, OY - 1);
			Out.Side[3][I] = (int16)SolidFloorAt(Map, OX + I, OY + N);
		}
	}

	void BuildChunkData(const FCMTileMap& Map, const TArray<FHouse>& Houses, FChunkBuild& B, bool bFreshwater, const TArray<bool>* Mask)
	{
		BuildChunkGrids(Map, Houses, B, bFreshwater);
		if (Mask)
		{
			// The neighbor region builds these tiles (in its own frame); leave them empty here.
			FCMVoxelGrid* Grids[5] = { &B.Solid, &B.Decor, &B.Block, &B.Water, &B.Sway };
			for (int32 TY = 0; TY < ChunkTiles; ++TY)
				for (int32 TX = 0; TX < ChunkTiles; ++TX)
				{
					if ((*Mask)[TY * ChunkTiles + TX]) continue;
					B.Flowers.RemoveAll([TX, TY](const FChunkBuild::FFlower& F) { return F.V.X / TileVoxels == TX && F.V.Y / TileVoxels == TY; });
					for (FCMVoxelGrid* G : Grids)
					{
						for (int32 Z = 0; Z < G->SZ; ++Z)
							for (int32 Y = TY * TileVoxels; Y < (TY + 1) * TileVoxels; ++Y)
							{
								FMemory::Memzero(&G->Data[(Z * G->SY + Y) * G->SX + TX * TileVoxels], TileVoxels);
							}
					}
				}
		}
		const FVector Origin(0, 0, -BaseZ * VoxelSize);
		// v0.8.0: the seam walls and the underside are never seen; leave them out of the Solid mesh.
		// (Block is only for collision: it is never drawn, so it is not meshed.)
		CMVoxelMesher::FHiddenBounds Hidden;
		const bool bCull = CVarCullHidden.GetValueOnAnyThread() != 0;
		if (bCull) { HiddenBoundsFor(Map, B, Hidden); }
		CMVoxelMesher::Build(B.Solid, VoxelSize, Origin, B.SolidMesh, false, bCull ? &Hidden : nullptr);
		CMVoxelMesher::Build(B.Decor, VoxelSize, Origin, B.DecorMesh, false);
		CMVoxelMesher::Build(B.Water, VoxelSize, Origin, B.WaterMesh, false);
		CMVoxelMesher::Build(B.Sway, VoxelSize, Origin, B.SwayMesh, false);
		AddTinyFlowers(B, Origin);
		SetSwayWeights(Map, B);
		CollisionBoxesFor(B.Solid, B.Block, VoxelSize, Origin, B.CollisionBoxes);
		AddRampHulls(Map, B, Origin);
		B.Solid.Data.Empty(); B.Decor.Data.Empty(); B.Block.Data.Empty(); B.Water.Data.Empty(); B.Sway.Data.Empty(); B.Flowers.Empty();
	}

	int32 Cheb(FIntPoint A, FIntPoint B) { return FMath::Max(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y)); }
	FIntPoint ChunkOfTile(FIntPoint T) { return FIntPoint(FMath::FloorToInt((float)T.X / ChunkTiles), FMath::FloorToInt((float)T.Y / ChunkTiles)); }
}

void ACMArea::SetWorld(const TSharedPtr<FCMWorldData>& InWorld, int32 InRegion)
{
	WorldData = InWorld;
	RegionIndex = InRegion;
	if (WorldData.IsValid() && WorldData->Regions.IsValidIndex(RegionIndex))
	{
		const FCMRegion& R = WorldData->Regions[RegionIndex];
		MapName = R.Name;
		DisplayName = FText::FromString(R.Label);
		SetActorLocation(FVector(R.Offset.X * TileSize, R.Offset.Y * TileSize, 0.f));
	}
	bBuilt = false;
}

bool ACMArea::OwnsTile(FIntPoint Tile) const
{
	if (!WorldData.IsValid() || !WorldData->Regions.IsValidIndex(RegionIndex)) return true;
	return WorldData->Owner(Tile + WorldData->Regions[RegionIndex].Offset) == RegionIndex;
}

ACMArea* ACMArea::Current(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	if (const ACMGameMode* GM = W->GetAuthGameMode<ACMGameMode>()) { if (ACMArea* A = GM->GetArea()) return A; }
	for (TActorIterator<ACMArea> It(W); It; ++It) { return *It; }
	return nullptr;
}

bool ACMArea::ChunkInRange(FIntPoint C) const
{
	// The map's chunks and one ring around them (the margin: cliffs or sea), as always.
	return C.X >= -1 && C.Y >= -1 && C.X <= FMath::DivideAndRoundUp(Map.Width, ChunkTiles) && C.Y <= FMath::DivideAndRoundUp(Map.Height, ChunkTiles);
}

int32 ACMArea::ChunkOwnership(FIntPoint C) const
{
	if (!WorldData.IsValid()) return 2;
	if (const uint8* Known = Stream->Ownership.Find(C)) return *Known;
	int32 N = 0;
	for (int32 TY = 0; TY < ChunkTiles; ++TY)
		for (int32 TX = 0; TX < ChunkTiles; ++TX) { N += OwnsTile(FIntPoint(C.X * ChunkTiles + TX, C.Y * ChunkTiles + TY)) ? 1 : 0; }
	const uint8 O = N == 0 ? 0 : N == ChunkTiles * ChunkTiles ? 2 : 1;
	Stream->Ownership.Add(C, O);
	return O;
}

void ACMArea::ClearChunks()
{
	if (Stream.IsValid())
	{
		// Worker threads read Map and Houses: let every build finish before those can change.
		for (auto& Pair : Stream->Slots) { if (Pair.Value.Task.IsValid()) { Pair.Value.Task.Wait(); } }
		for (TFuture<void>& F : Stream->Orphans) { if (F.IsValid()) { F.Wait(); } }
		Stream.Reset();
	}
	for (UProceduralMeshComponent* C : ChunkMeshes)
	{
		if (C) { C->DestroyComponent(); }
	}
	ChunkMeshes.Reset();
}

void ACMArea::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearChunks();
	Super::EndPlay(Reason);
}

void ACMArea::ForceLoadAll()
{
	if (!Stream.IsValid()) return;
	Stream->bAll = true;
	PrimeStreaming(GetActorLocation());
}

void ACMArea::PrimeStreaming(const FVector& FocusLoc)
{
	if (!Stream.IsValid()) return;
	FStreamState& St = *Stream;
	const double T0 = FPlatformTime::Seconds();
	const FIntPoint FC = ChunkOfTile(WorldToTile(FocusLoc));
	St.Focus = FC;
	// What must stand at once: everything (bAll), else the chunks right around the point.
	constexpr int32 SyncR = 2;
	const int32 X0 = St.bAll ? -1 : FC.X - SyncR, X1 = St.bAll ? FMath::DivideAndRoundUp(Map.Width, ChunkTiles) : FC.X + SyncR;
	const int32 Y0 = St.bAll ? -1 : FC.Y - SyncR, Y1 = St.bAll ? FMath::DivideAndRoundUp(Map.Height, ChunkTiles) : FC.Y + SyncR;
	TArray<FIntPoint> Need;
	for (int32 Y = Y0; Y <= Y1; ++Y)
		for (int32 X = X0; X <= X1; ++X)
		{
			const FIntPoint C(X, Y);
			if (!ChunkInRange(C) || ChunkOwnership(C) == 0) continue;
			if (const FStreamState::FSlot* S = St.Slots.Find(C); S && S->bReady) continue;
			Need.Add(C);
		}
	if (Need.Num() == 0) return;
	// Data: wait for builds already running, build the rest now on every core.
	TArray<FIntPoint> Fresh;
	TArray<TArray<bool>> Masks;
	for (const FIntPoint& C : Need)
	{
		FStreamState::FSlot& S = St.Slots.FindOrAdd(C);
		if (S.Task.IsValid()) { S.Task.Wait(); S.Task = TFuture<void>(); }
		if (S.Step == FStreamState::Data && !S.Build.IsValid())
		{
			S.Build = MakeShared<FChunkBuild, ESPMode::ThreadSafe>();
			S.Build->ChunkTile = C * ChunkTiles;
			Fresh.Add(C);
			TArray<bool>& M = Masks.AddDefaulted_GetRef();
			if (ChunkOwnership(C) == 1)
			{
				M.SetNumUninitialized(ChunkTiles * ChunkTiles);
				for (int32 TY = 0; TY < ChunkTiles; ++TY)
					for (int32 TX = 0; TX < ChunkTiles; ++TX) { M[TY * ChunkTiles + TX] = OwnsTile(FIntPoint(C.X * ChunkTiles + TX, C.Y * ChunkTiles + TY)); }
			}
		}
	}
	const bool bFreshwater = MapName != TEXT("Tidewell"); // lily pads in rivers and ponds, not the sea
	ParallelFor(Fresh.Num(), [this, &St, &Fresh, &Masks, bFreshwater](int32 I)
	{
		BuildChunkData(Map, Houses, *St.Slots.FindChecked(Fresh[I]).Build, bFreshwater, Masks[I].Num() ? &Masks[I] : nullptr);
	});
	// Into the world, collision cooked here and now.
	for (const FIntPoint& C : Need)
	{
		FStreamState::FSlot& S = St.Slots[C];
		if (S.Step == FStreamState::Data) { S.Step = FStreamState::Sections; }
		if (S.Step == FStreamState::Cooking && S.Mesh && S.Build.IsValid())
		{
			// Its background cook is still running: cook it again here instead.
			S.Step = FStreamState::Collision;
		}
		while (S.Step != FStreamState::Done && S.Step != FStreamState::Cooking) { StepChunk(C, true); }
		if (S.Step == FStreamState::Cooking) { S.bReady = true; S.Step = FStreamState::Done; S.Build.Reset(); }
	}
	TArray<int32> Tris;
	const int32 AllTris = TerrainTriangles(&Tris);
	UE_LOG(LogCrystal, Log, TEXT("Stream: '%s' built %d chunks at once around chunk %d,%d in %.2fs (%d terrain triangles: ground %d, decor %d, plants %d, water %d)"),
		*MapName, Need.Num(), FC.X, FC.Y, FPlatformTime::Seconds() - T0, AllTris, Tris[SecSolid], Tris[SecDecor], Tris[SecSway], Tris[SecWater]);
}

bool ACMArea::IsGroundShownAt(const FVector& World) const
{
	if (!Stream.IsValid() || Stream->bAll) return true;
	const FIntPoint T = WorldToTile(World);
	const FStreamState::FSlot* S = Stream->Slots.Find(FIntPoint(FMath::FloorToInt((float)T.X / ChunkTiles), FMath::FloorToInt((float)T.Y / ChunkTiles)));
	return S && S->Mesh != nullptr;
}

int32 ACMArea::TerrainTriangles(TArray<int32>* PerSection) const
{
	int32 N = 0;
	if (PerSection) { PerSection->Init(0, 5); }
	for (const UProceduralMeshComponent* M : ChunkMeshes)
	{
		if (!M) continue;
		for (int32 I = 0; I < M->GetNumSections(); ++I)
		{
			if (const FProcMeshSection* Sec = const_cast<UProceduralMeshComponent*>(M)->GetProcMeshSection(I)) { N += Sec->ProcIndexBuffer.Num() / 3; if (PerSection && PerSection->IsValidIndex(I)) { (*PerSection)[I] += Sec->ProcIndexBuffer.Num() / 3; } }
		}
	}
	return N;
}

void ACMArea::StepChunk(FIntPoint C, bool bSyncCook)
{
	FStreamState::FSlot& S = Stream->Slots.FindChecked(C);
	if (!S.Build.IsValid()) { S.Step = FStreamState::Done; return; }
	FChunkBuild& B = *S.Build;
	auto NewMesh = [this, &B](bool bCollide)
	{
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
		Mesh->SetupAttachment(Root);
		Mesh->SetRelativeLocation(FVector(B.ChunkTile.X * TileSize, B.ChunkTile.Y * TileSize, 0));
		Mesh->RegisterComponent();
		// Collision is a set of boxes built from the voxel grids (Solid + Block). The render
		// triangles are not used: as a trimesh their faces pointed inward for physics, so
		// characters sank through the surface and stood about a meter inside the ground.
		Mesh->bUseComplexAsSimpleCollision = false;
		if (bCollide) { Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName); }
		else { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		Mesh->SetCastShadow(true);
		ChunkMeshes.Add(Mesh);
		return Mesh;
	};
	if (!SwayMID && SwayMaterial) { SwayMID = UMaterialInstanceDynamic::Create(SwayMaterial, this); }
	if (S.Step == FStreamState::Sections)
	{
		S.Mesh = NewMesh(true);
		S.Mesh->bUseAsyncCooking = !bSyncCook;
		if (!B.SolidMesh.IsEmpty())
		{
			CMVoxelMesher::CreateSection(S.Mesh, SecSolid, B.SolidMesh, false);
			if (VoxelMaterial) { S.Mesh->SetMaterial(SecSolid, VoxelMaterial); }
		}
		S.Step = FStreamState::SectionsDecor;
	}
	else if (S.Step == FStreamState::SectionsDecor)
	{
		if (!B.DecorMesh.IsEmpty() || !B.SwayMesh.IsEmpty())
		{
			S.Extra[0] = NewMesh(false);
			if (!B.DecorMesh.IsEmpty())
			{
				CMVoxelMesher::CreateSection(S.Extra[0], SecDecor, B.DecorMesh, false);
				if (VoxelMaterial) { S.Extra[0]->SetMaterial(SecDecor, VoxelMaterial); }
			}
			if (!B.SwayMesh.IsEmpty())
			{
				// v0.8.0: plants that lean away from the hero and the puppy as they brush by (M_VoxelSway).
				CMVoxelMesher::CreateSection(S.Extra[0], SecSway, B.SwayMesh, false);
				UMaterialInterface* SM = SwayMID ? (UMaterialInterface*)SwayMID.Get() : VoxelMaterial.Get();
				if (SM) { S.Extra[0]->SetMaterial(SecSway, SM); }
			}
		}
		S.Step = FStreamState::SectionsWater;
	}
	else if (S.Step == FStreamState::SectionsWater)
	{
		if (!B.WaterMesh.IsEmpty())
		{
			S.Extra[1] = NewMesh(false);
			CMVoxelMesher::CreateSection(S.Extra[1], SecWater, B.WaterMesh, false);
			S.Extra[1]->SetMaterial(SecWater, WaterMaterial ? WaterMaterial.Get() : VoxelMaterial.Get());
			S.Extra[1]->SetCastShadow(false); // v0.8.0: the see-through surface casts none anyway; skip it in the shadow passes
			// v0.8.0 voxel look: the water surface sorts first among see-through things, so slimes,
			// sword swooshes and spray in it draw on top instead of flickering behind it.
			S.Extra[1]->SetTranslucentSortPriority(-1);
		}
		S.Step = FStreamState::Collision;
	}
	else if (S.Step == FStreamState::Collision)
	{
		S.Mesh->bUseAsyncCooking = !bSyncCook;
		S.SetupBefore = S.Mesh->ProcMeshBodySetup;
		S.CookStart = FPlatformTime::Seconds();
		S.Mesh->SetCollisionConvexMeshes(B.CollisionBoxes);
		S.Step = FStreamState::Cooking;
		++Stream->Built;
	}
}

void ACMArea::UpdateStreaming(const FVector& FocusLoc)
{
	if (!Stream.IsValid() || Stream->bAll) return;
	FStreamState& St = *Stream;
	const FIntPoint FC = ChunkOfTile(WorldToTile(FocusLoc));
	St.Focus = FC;
	const int32 R = FMath::Clamp(CVarStreamRadius.GetValueOnGameThread(), 2, 12);

	// Put away what is far behind (one ring of slack, so pacing back and forth builds nothing).
	int32 Removed = 0;
	for (auto It = St.Slots.CreateIterator(); It; ++It)
	{
		if (Cheb(It.Key(), FC) <= R + 1) continue;
		FStreamState::FSlot& S = It.Value();
		if (S.Mesh && Removed >= 2) continue; // a couple a frame
		if (S.Task.IsValid() && !S.Task.IsReady()) { St.Orphans.Add(MoveTemp(S.Task)); }
		if (S.Mesh) { ChunkMeshes.RemoveSingleSwap(S.Mesh); S.Mesh->DestroyComponent(); ++Removed; }
		for (UProceduralMeshComponent* E : S.Extra) { if (E) { ChunkMeshes.RemoveSingleSwap(E); E->DestroyComponent(); } }
		It.RemoveCurrent();
	}
	St.Orphans.RemoveAllSwap([](const TFuture<void>& F) { return !F.IsValid() || F.IsReady(); });

	// Start building what has come into range, nearest first, a few at a time.
	int32 InFlight = St.Orphans.Num();
	for (const auto& Pair : St.Slots) { InFlight += (Pair.Value.Step == FStreamState::Data && Pair.Value.Task.IsValid() && !Pair.Value.Task.IsReady()) ? 1 : 0; }
	if (InFlight < 6)
	{
		TArray<FIntPoint> Want;
		for (int32 Y = FC.Y - R; Y <= FC.Y + R; ++Y)
			for (int32 X = FC.X - R; X <= FC.X + R; ++X)
			{
				const FIntPoint C(X, Y);
				if (St.Slots.Contains(C) || !ChunkInRange(C) || ChunkOwnership(C) == 0) continue;
				Want.Add(C);
			}
		Want.Sort([FC](const FIntPoint& A, const FIntPoint& B) { return Cheb(A, FC) < Cheb(B, FC); });
		const bool bFreshwater = MapName != TEXT("Tidewell");
		for (const FIntPoint& C : Want)
		{
			if (InFlight >= 6) break;
			FStreamState::FSlot& S = St.Slots.Add(C);
			S.Build = MakeShared<FChunkBuild, ESPMode::ThreadSafe>();
			S.Build->ChunkTile = C * ChunkTiles;
			TArray<bool> Mask;
			if (ChunkOwnership(C) == 1)
			{
				Mask.SetNumUninitialized(ChunkTiles * ChunkTiles);
				for (int32 TY = 0; TY < ChunkTiles; ++TY)
					for (int32 TX = 0; TX < ChunkTiles; ++TX) { Mask[TY * ChunkTiles + TX] = OwnsTile(FIntPoint(C.X * ChunkTiles + TX, C.Y * ChunkTiles + TY)); }
			}
			// Map and Houses do not change while a build runs (ClearChunks waits for every build).
			const FCMTileMap* MapPtr = &Map;
			const TArray<FHouse>* HousesPtr = &Houses;
			S.Task = Async(EAsyncExecution::ThreadPool, [Build = S.Build, MapPtr, HousesPtr, bFreshwater, Mask = MoveTemp(Mask)]()
			{
				BuildChunkData(*MapPtr, *HousesPtr, *Build, bFreshwater, Mask.Num() ? &Mask : nullptr);
			});
			++InFlight;
		}
	}

	// Put finished chunks into the world, nearest first, within the frame's budget.
	const double Budget = FMath::Max(0.2, (double)CVarStreamBudget.GetValueOnGameThread()) / 1000.0;
	const double T0 = FPlatformTime::Seconds();
	for (;;)
	{
		FIntPoint BestC(0, 0);
		FStreamState::FSlot* Best = nullptr;
		for (auto& Pair : St.Slots)
		{
			FStreamState::FSlot& S = Pair.Value;
			if (S.Step == FStreamState::Data)
			{
				if (!S.Task.IsValid() || !S.Task.IsReady()) continue;
				S.Task = TFuture<void>();
				S.Step = FStreamState::Sections;
			}
			if (S.Step == FStreamState::Cooking)
			{
				// The background cook swaps in a new body setup when it is done.
				if ((S.Mesh && S.Mesh->ProcMeshBodySetup && S.Mesh->ProcMeshBodySetup != S.SetupBefore) || FPlatformTime::Seconds() - S.CookStart > 3.0)
				{
					S.bReady = true;
					S.Step = FStreamState::Done;
					S.Build.Reset();
				}
				continue;
			}
			if (S.Step == FStreamState::Done) continue;
			if (!Best || Cheb(Pair.Key, FC) < Cheb(BestC, FC)) { Best = &S; BestC = Pair.Key; }
		}
		if (!Best) break;
		const double S0 = FPlatformTime::Seconds();
		const bool bMeshStep = Best->Step != FStreamState::Collision;
		StepChunk(BestC, false);
		const double Now = FPlatformTime::Seconds();
		St.WorstStepMs = FMath::Max(St.WorstStepMs, (Now - S0) * 1000.0);
		double& Worst = bMeshStep ? St.WorstMeshMs : St.WorstCollisionMs;
		Worst = FMath::Max(Worst, (Now - S0) * 1000.0);
		if (Now - T0 >= Budget) break;
	}
	if (CVarStreamLog.GetValueOnGameThread() != 0 && FPlatformTime::Seconds() - St.LastLog > 5.0)
	{
		St.LastLog = FPlatformTime::Seconds();
		UE_LOG(LogCrystal, Log, TEXT("Stream: '%s' holds %d chunks (%d meshes), %d put in so far, worst single step %.1f ms (mesh %.1f, collision %.1f)"), *MapName, St.Slots.Num(), ChunkMeshes.Num(), St.Built, St.WorstStepMs, St.WorstMeshMs, St.WorstCollisionMs);
		St.WorstStepMs = St.WorstMeshMs = St.WorstCollisionMs = 0.0;
	}
}

bool ACMArea::IsGroundLive(const FVector& World) const
{
	if (!Stream.IsValid()) return true;
	if (Stream->bAll) return true;
	const FIntPoint C = ChunkOfTile(WorldToTile(World));
	const FStreamState::FSlot* S = Stream->Slots.Find(C);
	if (!S || !S->bReady) return false;
	const int32 R = FMath::Clamp(CVarStreamRadius.GetValueOnGameThread(), 2, 12);
	return Cheb(C, Stream->Focus) <= R - 1;
}


void ACMArea::BuildChunks()
{
	const double T0 = FPlatformTime::Seconds();
	ClearChunks();
	Stream = MakeShared<FStreamState>();
	// In a game the chunks come and go around the hero (PrimeStreaming, UpdateStreaming). The
	// editor's preview builds the whole map at once, as before.
	if (!GetWorld() || !GetWorld()->IsGameWorld()) { ForceLoadAll(); }
	BuildHouseMeshes();
	BuildGrass();
	BuildDeepWaterBlocker();
	BuildFarSea();
	BuildUnderlay();
	BuildSea();
	BuildWaterfalls();
	UE_LOG(LogCrystal, Log, TEXT("ACMArea: built %d chunks and %d houses for '%s' in %.2fs"), ChunkMeshes.Num(), Houses.Num(), *MapName, FPlatformTime::Seconds() - T0);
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
			CMVoxelMesher::CreateSection(Mesh, 0, Data, false);
			if (VoxelMaterial) { Mesh->SetMaterial(0, VoxelMaterial); }
			if (Boxes) { Mesh->SetCollisionConvexMeshes(*Boxes); }
		}
		Mesh->SetCastShadow(true);
		return Mesh;
	};
	PieceFade.Init(0.f, Builds.Num() * HousePieces);
	bHouseFadesPrimed = false;
	PieceTarget.Init(0.f, Builds.Num() * HousePieces);
	PieceMIDs.Init(nullptr, Builds.Num() * HousePieces);
	for (int32 I = 0; I < Builds.Num(); ++I)
	{
		HouseWalls.Add(MakeMesh(Houses[I], Builds[I].Walls, &Builds[I].CollisionBoxes));
		// The fading pieces: one section each, so each can fade on its own.
		UProceduralMeshComponent* Up = MakeMesh(Houses[I], FCMMeshData(), nullptr);
		for (int32 P = 0; P < HousePieces; ++P)
		{
			const FCMMeshData& D = Builds[I].Pieces[P];
			if (D.IsEmpty()) { continue; }
			CMVoxelMesher::CreateSection(Up, P, D, false);
			if (VoxelMaterial) { Up->SetMaterial(P, VoxelMaterial); }
		}
		HouseRoofs.Add(Up);
	}
}

// ---------------------------------------------------------------------------------------------
// Tall grass: one small mesh per tile, pivoting at the ground so it can lean as things push
// through it, and rebuilt as short stubs when a sword cuts it.
// ---------------------------------------------------------------------------------------------

namespace
{
	FCMVoxelGrid MakeTuftGrid(int32 TX, int32 TY, bool bCut)
	{
		FCMVoxelGrid G(TileVoxels, TileVoxels, 6);
		for (int32 LY = 0; LY < TileVoxels; ++LY)
			for (int32 LX = 0; LX < TileVoxels; ++LX)
			{
				const int32 WX = TX * TileVoxels + LX, WY = TY * TileVoxels + LY;
				const float R = CMHash01(WX, WY, 1, 29);
				if (R >= 0.7f) continue;
				if (bCut)
				{
					if (R < 0.45f) { G.Set(LX, LY, 0, CMHash01(WX, WY, 5, 43) < 0.5f ? CMPal::GrassStub : CMPal::GrassDark1); }
					continue;
				}
				const int32 BladeH = 2 + (int32)(CMHash01(WX, WY, 2, 31) * 4.f);
				for (int32 Z = 0; Z < BladeH; ++Z)
				{
					G.Set(LX, LY, Z, Z == BladeH - 1 ? CMPal::GrassTip : (R < 0.35f ? CMPal::GrassDark0 : CMPal::GrassDark1));
				}
			}
		return G;
	}
}

void ACMArea::BuildGrass()
{
	for (FGrassTuft& G : Grass) { if (G.Mesh) { G.Mesh->DestroyComponent(); } }
	Grass.Reset();
	GrassMeshes.Reset();
	for (int32 TY = 0; TY < Map.Height; ++TY)
		for (int32 TX = 0; TX < Map.Width; ++TX)
		{
			if (Map.TerrainAt(TX, TY) != 'T') continue;
			FGrassTuft T;
			T.Tile = FIntPoint(TX, TY);
			UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
			M->SetupAttachment(Root);
			const int32 Top = BaseZ + Map.HeightAt(TX, TY) * LevelVoxels;
			M->SetRelativeLocation(FVector((TX + 0.5f) * TileSize, (TY + 0.5f) * TileSize, (Top - BaseZ) * VoxelSize));
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCastShadow(false);
			M->RegisterComponent();
			CMVoxelMesher::BuildSection(M, 0, MakeTuftGrid(TX, TY, false), VoxelSize, FVector(-TileSize * 0.5f, -TileSize * 0.5f, 0.f), false, VoxelMaterial);
			T.Mesh = M;
			GrassMeshes.Add(M);
			Grass.Add(T);
		}
	if ((Grass.Num() || SwayMaterial) && GetWorld() && GetWorld()->IsGameWorld())
	{
		GetWorldTimerManager().SetTimer(GrassTimer, this, &ACMArea::UpdateGrass, 1.f / 30.f, true);
	}
}

void ACMArea::UpdateSway()
{
	if (!SwayMID) return;
	// Up to three pushers: the hero, the puppy, and the creature nearest the hero. W = reach (cm).
	FVector4 P[3] = { FVector4(0, 0, -1e7, 0), FVector4(0, 0, -1e7, 0), FVector4(0, 0, -1e7, 0) };
	APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Hero) { P[0] = FVector4(Hero->GetActorLocation() - FVector(0, 0, Hero->GetSimpleCollisionHalfHeight()), 85.f); }
	float Best = 1e12f;
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* A = *It;
		if (A == Hero || A->IsA<ACMNPC>()) continue;
		const FVector L = A->GetActorLocation() - FVector(0, 0, A->GetSimpleCollisionHalfHeight());
		if (A->GetClass()->GetName().Contains(TEXT("Puppy"))) { P[1] = FVector4(L, 60.f); continue; }
		const float D = Hero ? FVector::DistSquared(L, Hero->GetActorLocation()) : 0.f;
		if (D < Best && (!A->IsA<ACMCombatCharacter>() || !Cast<ACMCombatCharacter>(A)->IsDead())) { Best = D; P[2] = FVector4(L, 75.f); }
	}
	static const FName Names[3] = { TEXT("Pusher0"), TEXT("Pusher1"), TEXT("Pusher2") };
	for (int32 I = 0; I < 3; ++I) { SwayMID->SetVectorParameterValue(Names[I], FLinearColor(P[I].X, P[I].Y, P[I].Z, P[I].W)); }
}

void ACMArea::UpdateGrass()
{
	UpdateSway();
	// Everything walking through tall grass pushes it over; it springs back afterwards.
	const float Dt = 1.f / 30.f;
	TArray<FVector, TInlineAllocator<32>> Pushers;
	for (TActorIterator<ACMCombatCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && !It->IsA<ACMNPC>()) { Pushers.Add(It->GetActorLocation() - GetActorLocation()); }
	}
	for (FGrassTuft& T : Grass)
	{
		if (!T.Mesh) continue;
		const FVector2D C((T.Tile.X + 0.5f) * TileSize, (T.Tile.Y + 0.5f) * TileSize);
		FVector2D Push = FVector2D::ZeroVector;
		for (const FVector& P : Pushers)
		{
			const FVector2D D = C - FVector2D(P);
			const float L = D.Size();
			if (L < TileSize * 0.9f) { Push += (L > 1.f ? D / L : FVector2D(1, 0)) * (1.f - L / (TileSize * 0.9f)); }
		}
		if (Push.IsNearlyZero() && T.Bend.IsNearlyZero(0.05f) && T.BendVel.IsNearlyZero(0.05f)) { continue; }
		// A damped spring toward the push (degrees).
		const FVector2D Target = Push.GetClampedToMaxSize(1.f) * (T.bCut ? 0.f : 28.f);
		T.BendVel += ((Target - T.Bend) * 90.f - T.BendVel * 9.f) * Dt;
		T.Bend += T.BendVel * Dt;
		// Lean away from the pusher: pitch tips along X, roll along Y.
		T.Mesh->SetRelativeRotation(FRotator(-T.Bend.X, 0.f, T.Bend.Y));
	}
}

int32 ACMArea::CutGrass(const FVector& Center, float Radius)
{
	int32 Cut = 0;
	const FVector Local = Center - GetActorLocation();
	for (FGrassTuft& T : Grass)
	{
		if (T.bCut || !T.Mesh) continue;
		const FVector2D C((T.Tile.X + 0.5f) * TileSize, (T.Tile.Y + 0.5f) * TileSize);
		if (FVector2D::Distance(C, FVector2D(Local)) > Radius + TileSize * 0.4f) continue;
		T.bCut = true;
		++Cut;
		CMVoxelMesher::BuildSection(T.Mesh, 0, MakeTuftGrid(T.Tile.X, T.Tile.Y, true), VoxelSize, FVector(-TileSize * 0.5f, -TileSize * 0.5f, 0.f), false, VoxelMaterial);
		T.Mesh->SetRelativeRotation(FRotator::ZeroRotator);
		T.Bend = T.BendVel = FVector2D::ZeroVector;
		const FVector W = GetActorLocation() + FVector(C.X, C.Y, T.Mesh->GetRelativeLocation().Z);
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			for (int32 I = 0; I < 16; ++I)
			{
				FCMVoxelParticle P;
				P.Location = W + FVector(FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(-40.f, 40.f), FMath::FRandRange(5.f, 40.f));
				P.Velocity = FVector(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(180.f, 380.f));
				P.Color = I % 3 == 0 ? CMPal::LinearColors()[CMPal::GrassTip] : CMPal::LinearColors()[I & 1 ? CMPal::GrassDark0 : CMPal::GrassDark1];
				P.Size = FMath::FRandRange(4.f, 8.f); P.Life = FMath::FRandRange(0.5f, 0.9f);
				P.Gravity = 700.f; P.Drag = 1.5f; P.SpinSpeed = 360.f; P.bBounce = true;
				FX->Add(P);
			}
		}
		// Sometimes something was hiding in the grass.
		const float R = FMath::FRand();
		if (R < 0.07f) { ACMPickup::SpawnPickup(GetWorld(), W + FVector(0, 0, 30.f), ECMPickupType::Heart, 8); }
		else if (R < 0.15f) { ACMPickup::SpawnPickup(GetWorld(), W + FVector(0, 0, 30.f), ECMPickupType::Gold, 1); }
	}
	return Cut;
}

void ACMArea::BuildDeepWaterBlocker()
{
	if (DeepWaterBlocker) { DeepWaterBlocker->DestroyComponent(); DeepWaterBlocker = nullptr; }
	// One box per run of deep water tiles along each row, from the river bed to well above the banks.
	TArray<TArray<FVector>> Boxes;
	const float Z0 = -6.f * VoxelSize, Z1 = 16.f * VoxelSize;
	for (int32 TY = 0; TY < Map.Height; ++TY)
	{
		int32 Run = -1;
		for (int32 TX = 0; TX <= Map.Width; ++TX)
		{
			const bool bDeep = TX < Map.Width && Map.TerrainAt(TX, TY) == 'W';
			if (bDeep && Run < 0) { Run = TX; }
			if (!bDeep && Run >= 0)
			{
				const float X0 = Run * TileSize, X1 = TX * TileSize, Y0 = TY * TileSize, Y1 = (TY + 1) * TileSize;
				Boxes.Add({ FVector(X0, Y0, Z0), FVector(X1, Y0, Z0), FVector(X0, Y1, Z0), FVector(X1, Y1, Z0),
					FVector(X0, Y0, Z1), FVector(X1, Y0, Z1), FVector(X0, Y1, Z1), FVector(X1, Y1, Z1) });
				Run = -1;
			}
		}
	}
	if (Boxes.Num() == 0) return;
	DeepWaterBlocker = NewObject<UProceduralMeshComponent>(this, TEXT("DeepWaterBlocker"), RF_Transient);
	DeepWaterBlocker->SetupAttachment(Root);
	DeepWaterBlocker->bUseComplexAsSimpleCollision = false;
	DeepWaterBlocker->SetCollisionObjectType(ECC_Vehicle);
	DeepWaterBlocker->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	DeepWaterBlocker->SetCollisionResponseToAllChannels(ECR_Ignore);
	DeepWaterBlocker->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	DeepWaterBlocker->SetHiddenInGame(true);
	DeepWaterBlocker->RegisterComponent();
	DeepWaterBlocker->SetCollisionConvexMeshes(Boxes);
}

int32 ACMArea::HouseAt(const FVector& WorldLoc) const
{
	const FIntPoint T = WorldToTile(WorldLoc);
	for (int32 I = 0; I < Houses.Num(); ++I)
	{
		const FHouse& Hs = Houses[I];
		if (T.X >= Hs.Min.X && T.X <= Hs.Max.X && T.Y >= Hs.Min.Y && T.Y <= Hs.Max.Y) return I;
	}
	return -1;
}

void ACMArea::UpdateHouseFades(float Dt)
{
	// Each piece eases toward its target in about 0.3 s. Solid pieces use the plain opaque
	// material; while fading they switch to a dithered copy; fully faded ones are hidden.
	const float Step = Dt / 0.3f;
	for (int32 I = 0; I < HouseRoofs.Num(); ++I)
	{
		UProceduralMeshComponent* Up = HouseRoofs[I];
		if (!Up) continue;
		for (int32 P = 0; P < HousePieces && P < Up->GetNumSections(); ++P)
		{
			const int32 K = I * HousePieces + P;
			if (!PieceFade.IsValidIndex(K)) continue;
			const float Old = PieceFade[K];
			const float New = FMath::FInterpConstantTo(Old, PieceTarget[K], 1.f, Step);
			if (New == Old && Dt > 0.f) continue;
			PieceFade[K] = New;
			Up->SetMeshSectionVisible(P, New < 0.999f);
			if (New <= 0.001f || !FadeMaterial)
			{
				Up->SetMaterial(P, VoxelMaterial);
			}
			else
			{
				if (!PieceMIDs[K]) { PieceMIDs[K] = UMaterialInstanceDynamic::Create(FadeMaterial, this); }
				PieceMIDs[K]->SetScalarParameterValue(TEXT("Fade"), New);
				Up->SetMaterial(P, PieceMIDs[K]);
			}
		}
	}
}

void ACMArea::UpdateWaterSound()
{
	if (!WaterSound) return;
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Hero) return;
	const FIntPoint C = WorldToTile(Hero->GetActorLocation());
	int32 Best = MAX_int32;
	FIntPoint BestT(0, 0);
	for (int32 DY = -8; DY <= 8; ++DY)
		for (int32 DX = -8; DX <= 8; ++DX)
		{
			const int32 X = C.X + DX, Y = C.Y + DY;
			if (!Map.InBounds(X, Y)) continue;
			const TCHAR T = Map.TerrainAt(X, Y);
			if (T != 'W' && T != 'w') continue;
			const int32 D = DX * DX + DY * DY;
			if (D < Best) { Best = D; BestT = FIntPoint(X, Y); }
		}
	// v0.7.9: one area's water at a time (they all hear the same water through the world map).
	const float Target = Best == MAX_int32 || (WorldData.IsValid() && Current(this) != this) ? 0.f : 0.45f;
	if (Best != MAX_int32) { WaterSound->SetWorldLocation(TileToWorld(BestT)); }
	WaterVolume = FMath::FInterpConstantTo(WaterVolume, Target, 0.25f, 0.8f);
	WaterSound->SetVolumeMultiplier(FMath::Max(0.001f, WaterVolume));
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
	// Stepping through a door: a creak and a soft swoosh as the roof lifts away.
	const int32 InHouse = HouseAt(HeroLoc);
	if (InHouse != HeroHouse)
	{
		if (InHouse >= 0) { CMSfx::Play(this, TEXT("DoorOpen"), 0.4f); }
		CMSfx::Play(this, TEXT("RoofFade"), 0.5f);
		HeroHouse = InHouse;
	}
	for (int32 I = 0; I < Houses.Num() && I < HouseRoofs.Num(); ++I)
	{
		const FHouse& Hs = Houses[I];
		// Roofs only lift once the hero is through this house's door: panning the camera around
		// outside leaves every house whole.
		// Inside this house: the roof, tall furniture stays, and the walls facing the camera fade.
		const bool bInside = HeroLoc.X >= A.X + Hs.Min.X * TileSize && HeroLoc.X <= A.X + (Hs.Max.X + 1) * TileSize
			&& HeroLoc.Y >= A.Y + Hs.Min.Y * TileSize && HeroLoc.Y <= A.Y + (Hs.Max.Y + 1) * TileSize;
		// v0.7.8: nothing lifts for a hero merely behind a house (the "Show hero behind objects"
		// silhouette covers that); only being inside opens it up.
		static const FVector2D Normals[HousePieces] = { FVector2D::ZeroVector, FVector2D(0, -1), FVector2D(0, 1), FVector2D(1, 0), FVector2D(-1, 0), FVector2D::ZeroVector };
		for (int32 P = 0; P < HousePieces; ++P)
		{
			const int32 K = I * HousePieces + P;
			if (!PieceTarget.IsValidIndex(K)) continue;
			float T = 0.f;
			if (bInside)
			{
				// Roof and gables stay gone the whole time; of the upper walls, those between the camera
				// and the room. Hysteresis keeps a wall from flickering as the camera turns past it.
				const float Dot = FVector2D::DotProduct(Normals[P], FVector2D(ToCam2D));
				T = (P == 0) ? 1.f : (P == 5 ? 0.f : (Dot > (PieceTarget[K] > 0.5f ? 0.1f : 0.35f) ? 1.f : 0.f));
			}
			PieceTarget[K] = T;
		}
	}
	// The first frame after the town is built (a New Game starts inside the Hero's House, a load
	// may too): already open, no fade.
	UpdateHouseFades(bHouseFadesPrimed ? (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.033f) : 10.f);
	bHouseFadesPrimed = true;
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
	if (!WorldData.IsValid())
	{
		AddWall(FVector(-50, H / 2, 500), FVector(50, H / 2 + 100, 1000));
		AddWall(FVector(W + 50, H / 2, 500), FVector(50, H / 2 + 100, 1000));
		AddWall(FVector(W / 2, -50, 500), FVector(W / 2 + 100, 50, 1000));
		AddWall(FVector(W / 2, H + 50, 500), FVector(W / 2 + 100, 50, 1000));
	}
	else
	{
		// v0.7.9: no wall where another region lies right across the edge (the ground there decides).
		const FIntPoint Off = WorldData->Regions[RegionIndex].Offset;
		auto Open = [this, Off](int32 TX, int32 TY)
		{
			for (int32 I = 0; I < WorldData->Regions.Num(); ++I)
			{
				if (I != RegionIndex && WorldData->Regions[I].Contains(FIntPoint(TX, TY) + Off)) return true;
			}
			return false;
		};
		// Side 0 north, 1 east, 2 south, 3 west; runs of closed edge become one wall each.
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const bool bAlongX = Side == 0 || Side == 2;
			const int32 Len = bAlongX ? Map.Width : Map.Height;
			int32 Run = -1;
			for (int32 T = 0; T <= Len; ++T)
			{
				const bool bClosed = T < Len && !(bAlongX ? Open(T, Side == 0 ? -1 : Map.Height) : Open(Side == 3 ? -1 : Map.Width, T));
				if (bClosed && Run < 0) { Run = T; }
				if (!bClosed && Run >= 0)
				{
					const float A = Run * TileSize - (Run == 0 ? 100.f : 0.f), B = T * TileSize + (T == Len ? 100.f : 0.f);
					const float Mid = (A + B) * 0.5f, Half = (B - A) * 0.5f;
					if (bAlongX) { AddWall(FVector(Mid, Side == 0 ? -50.f : H + 50.f, 500), FVector(Half, 50, 1000)); }
					else { AddWall(FVector(Side == 3 ? -50.f : W + 50.f, Mid, 500), FVector(50, Half, 1000)); }
					Run = -1;
				}
			}
		}
	}

	// Exit triggers.
	for (int32 Y = 0; Y < Map.Height; ++Y)
		for (int32 X = 0; X < Map.Width; ++X)
		{
			const TCHAR T = Map.TerrainAt(X, Y);
			if (const FName* Target = Map.Exits.Find(T))
			{
				// v0.7.9: a region of the same world is walked into, not travelled to.
				if (WorldData.IsValid() && WorldData->Find(Target->ToString()) != INDEX_NONE) continue;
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

FVector ACMArea::SnapToCrystal(const FVector& Respawn) const
{
	FVector Best = Respawn;
	float BestD = TNumericLimits<float>::Max();
	for (int32 Y = 0; Y < Map.Height; ++Y)
		for (int32 X = 0; X < Map.Width; ++X)
		{
			if (Map.TerrainAt(X, Y) != 'Y') continue;
			// Matches ACMMemoryCrystal::GetRespawnLocation for a crystal spawned on this tile.
			const FVector R = TileToWorld(FIntPoint(X, Y)) + FVector(0, 220.f, 100.f);
			const float D = FVector::Dist2D(R, Respawn);
			if (D < 300.f) return Respawn; // saved at a crystal of this layout
			if (D < BestD) { BestD = D; Best = R; }
		}
	if (BestD < TNumericLimits<float>::Max())
	{
		UE_LOG(LogCrystal, Log, TEXT("SnapToCrystal: %s respawn %s is by no crystal (older layout); moved to %s"), *MapName, *Respawn.ToString(), *Best.ToString());
	}
	return Best;
}

bool ACMArea::GetArrivalYaw(FName FromArea, float& OutYaw) const
{
	if (FromArea.IsNone()) return false;
	for (const FCMPropEntry& P : Map.Props)
	{
		if (P.Type == TEXT("Arrival") && P.Get(TEXT("from")) == FromArea.ToString())
		{
			OutYaw = FCString::Atof(*P.Get(TEXT("yaw"), TEXT("90")));
			return true;
		}
	}
	return false;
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
#if !UE_BUILD_SHIPPING
	// The layout editor's suggestion boxes.
	for (const CMLayout::FSuggestion& S : LayoutSuggestions)
	{
		const FIntPoint T(FMath::FloorToInt(S.Center.X), FMath::FloorToInt(S.Center.Y));
		const FVector Ground = GetActorLocation() + FVector(S.Center.X * TileSize, S.Center.Y * TileSize, Map.HeightAt(T.X, T.Y) * LevelHeight);
		FActorSpawnParameters P; P.Owner = this;
		if (ACMLayoutBox* B = GetWorld()->SpawnActor<ACMLayoutBox>(ACMLayoutBox::StaticClass(), FTransform(Ground), P)) { B->Setup(S, Ground); }
	}
#endif
	SetActorTickInterval(0.f); // v0.7.9: chunk streaming works every frame
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>(); GI && !WorldData.IsValid())
	{
		if (GI->Music) { GI->Music->Play(UCMMusic::TrackForArea(MapName), 1.5f); } // in the open world the game mode plays the region's music
	}
	// Water ambience: one looping sound that follows the water nearest the hero.
	WaterSound = CMSfx::Loop(RootComponent, TEXT("AmbWater"), 0.0f, 900.f);
	if (WaterSound) { WaterSound->SetUsingAbsoluteLocation(true); }
	GetWorldTimerManager().SetTimer(WaterSoundTimer, this, &ACMArea::UpdateWaterSound, 0.25f, true);
	if (Houses.Num() > 0)
	{
		GetWorldTimerManager().SetTimer(RoofTimer, this, &ACMArea::UpdateRoofCutaway, 0.0166f, true);
	}
}

void ACMArea::SpawnTownFolk()
{
	UWorld* World = GetWorld();
	if (!World) return;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	int32 VillagerIndex = 0;
	int32 AnimalIndex = 0;
	int32 ArenaRockIndex = 0;
	TArray<FIntPoint> TunnelCorners;
	int32 FisherIndex = 0;
	Secrets.Reset();
	SpawnFoam();
	SpawnShardClusters();
	SpawnSwayTrees();
	// v0.8.0 (Matt): fish in the rivers too, not only the ponds the map names: a small school every
	// few metres of open fresh water, away from the banks and from the schools the map places.
	if (MapName != TEXT("Tidewell"))
	{
		TArray<FIntPoint> Schools;
		for (const FCMSpawnEntry& E : Map.Spawns) { if (E.Type == TEXT("Fish")) { Schools.Add(E.Tile); } }
		int32 Added = 0;
		for (int32 TY = 2; TY < Map.Height - 2; ++TY)
			for (int32 TX = 2; TX < Map.Width - 2; ++TX)
			{
				if (Map.TerrainAt(TX, TY) != 'W' || CMHash01(TX, TY, 21, 991) > 0.035f) continue;
				// Water on both sides along at least one axis (mid-river, not the edge).
				const bool bAcross = Map.TerrainAt(TX - 1, TY) == 'W' && Map.TerrainAt(TX + 1, TY) == 'W';
				const bool bAlong = Map.TerrainAt(TX, TY - 1) == 'W' && Map.TerrainAt(TX, TY + 1) == 'W';
				if (!bAcross && !bAlong) continue;
				bool bClose = false;
				for (const FIntPoint& S : Schools) { bClose |= FMath::Abs(S.X - TX) + FMath::Abs(S.Y - TY) < 9; }
				if (bClose) continue;
				Schools.Add(FIntPoint(TX, TY));
				const FTransform T(FRotator::ZeroRotator, TileToWorld(FIntPoint(TX, TY)) - FVector(0, 0, CMWorld::VoxelSize * 1.6f));
				if (ACMFishSchool* FS = World->SpawnActorDeferred<ACMFishSchool>(ACMFishSchool::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
				{
					FS->Count = 2 + (int32)(CMHash(TX, TY, 22, 993) % 3);
					FS->Radius = 70.f;
					FS->FinishSpawning(T);
					++Added;
				}
			}
		UE_LOG(LogCrystal, Log, TEXT("River fish: %d schools in %s"), Added, *MapName);
	}
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		// v0.7.8: a spawn the layout editor turned: whatever this line spawns turns about its tile.
		struct FTurnSpawned
		{
			UWorld* W; float Turn; FVector Pivot; FDelegateHandle H; TArray<TWeakObjectPtr<AActor>> Got;
			~FTurnSpawned()
			{
				if (!H.IsValid()) return;
				W->RemoveOnActorSpawnedHandler(H);
				const FQuat Q = FRotator(0.f, Turn, 0.f).Quaternion();
				for (const TWeakObjectPtr<AActor>& A : Got)
				{
					if (!A.IsValid() || A->GetAttachParentActor()) continue;
					A->SetActorLocationAndRotation(Pivot + Q.RotateVector(A->GetActorLocation() - Pivot), Q * A->GetActorQuat());
				}
			}
		} TurnSpawned{ World, E.Turn, TileToWorld(E.Tile) };
		if (E.Turn != 0.f) { TurnSpawned.H = World->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([&TurnSpawned](AActor* A) { TurnSpawned.Got.Add(A); })); }
		const FString Type = E.Type.ToString();
		if (Type == TEXT("Sign"))
		{
			// Signposts: what they say depends on where they stand.
			struct FSignText { const TCHAR* Map; int32 X, Y; float Yaw; const TCHAR* Text; };
			static const FSignText Signs[] = {
				{ TEXT("Meadow"), 12, 38, 180.f, TEXT("West: Tidewell, the harbor town.\nEast: Brackenfold Meadow. Mind the slimes by the river.") },
				{ TEXT("Meadow"), 31, 43, 0.f, TEXT("Brackenfold Bridge.\nEast: the meadow hills and the old ruins.\nBeware the old cave in the north-east!") },
				{ TEXT("Tidewell"), 40, 18, 0.f, TEXT("East: Brackenfold Meadow.\nWest: Tidewell harbor and the docks.") },
			};
			FString Text = TEXT("The writing has worn away.");
			float Yaw = 0.f;
			for (const FSignText& S : Signs)
			{
				if (MapName == S.Map && E.Tile == FIntPoint(S.X, S.Y)) { Text = S.Text; Yaw = S.Yaw; }
			}
			// v0.8: the map's own [props] SignText (pages split by '|') wins over the table above.
			if (const FCMPropEntry* ST = Map.FindPropAt(TEXT("SignText"), E.Tile))
			{
				Text = ST->Get(TEXT("text"), *Text).Replace(TEXT("|"), TEXT("\n"));
				Yaw = FCString::Atof(*ST->Get(TEXT("yaw"), TEXT("0")));
			}
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile) + FVector(0, -30.f, 0));
			if (ACMSignpost* Sign = World->SpawnActorDeferred<ACMSignpost>(ACMSignpost::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				TArray<FString> Pages;
				Text.ParseIntoArray(Pages, TEXT("\n"));
				for (const FString& P : Pages) { Sign->Lines.Add(FText::FromString(P)); }
				Sign->ArrowYaw = Yaw;
				Sign->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("Lamp"))
		{
			World->SpawnActor<ACMLampPost>(ACMLampPost::StaticClass(), TileToWorld(E.Tile), FRotator(0, 90.f, 0), Params);
			continue;
		}
		if (Type == TEXT("GuardianStatue"))
		{
			const FTransform T(FRotator(0, 0.f, 0), TileToWorld(E.Tile)); // faces east, toward the step up
			if (ACMGuardianStatue* St = World->SpawnActorDeferred<ACMGuardianStatue>(ACMGuardianStatue::StaticClass(), T, this, nullptr, Params.SpawnCollisionHandlingOverride))
			{
				St->Flag = FName(*FString::Printf(TEXT("Statue_%s_%d_%d"), *MapName, E.Tile.X, E.Tile.Y));
				St->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("Tunnel")) { TunnelCorners.Add(E.Tile); continue; }
		if (Type == TEXT("HideTree") || Type == TEXT("HideBush"))
		{
			// v0.7.1: foliage that hides a secret (it fades while the hero is right by it).
			const uint32 Seed = CMHash(E.Tile.X, E.Tile.Y, 0, 733);
			const FVector Jit((int32)(Seed % 3) - 1, (int32)((Seed >> 3) % 3) - 1, 0.f);
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile) + Jit * VoxelSize);
			if (ACMThicket* Th = World->SpawnActorDeferred<ACMThicket>(ACMThicket::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Th->Kind = Type == TEXT("HideTree") ? 0 : 1;
				Th->Seed = Seed;
				Th->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("ArenaRock"))
		{
			const FTransform T(FRotator(0, 37.f * E.Tile.X + 61.f * E.Tile.Y, 0), TileToWorld(E.Tile));
			if (ACMArenaRock* Rk = World->SpawnActorDeferred<ACMArenaRock>(ACMArenaRock::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Rk->Variant = ArenaRockIndex++ % 3;
				Rk->Flag = FName(*FString::Printf(TEXT("ArenaRock_%s_%d_%d"), *MapName, E.Tile.X, E.Tile.Y));
				Rk->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("ArenaTree"))
		{
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile));
			if (ACMArenaTree* Tr = World->SpawnActorDeferred<ACMArenaTree>(ACMArenaTree::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Tr->FallYaw = 0.f; // east, across the forest path
				Tr->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("Secret")) { Secrets.Add(E.Tile); continue; }
		if (Type == TEXT("Cat") || Type == TEXT("Chicken") || Type == TEXT("Dog"))
		{
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile));
			if (ACMAnimal* An = World->SpawnActorDeferred<ACMAnimal>(ACMAnimal::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				An->Kind = E.Type;
				An->Variant = AnimalIndex++;
				An->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("Reedskitter"))
		{
			// v0.8.0: the little grass ambushers are gone; old maps that name one spawn nothing.
			continue;
		}
		if (Type == TEXT("Lilytoad"))
		{
			// A harmless pond toad now (it was an enemy before 0.7.2): ambient life, not a spawn slot.
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile));
			World->SpawnActor<ACMPondToad>(ACMPondToad::StaticClass(), T, Params);
			continue;
		}
		if (Type == TEXT("Birds") || Type == TEXT("Gulls"))
		{
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile));
			if (ACMBirdFlock* Fl = World->SpawnActorDeferred<ACMBirdFlock>(ACMBirdFlock::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Fl->bGulls = Type == TEXT("Gulls");
				Fl->Count = Fl->bGulls ? 3 : 4;
				Fl->FinishSpawning(T);
			}
			continue;
		}
		if (Type == TEXT("Fish"))
		{
			// Just under the surface of the water (surface voxel is one below the bank).
			const FTransform T(FRotator::ZeroRotator, TileToWorld(E.Tile) - FVector(0, 0, CMWorld::VoxelSize * 1.6f));
			World->SpawnActor<ACMFishSchool>(ACMFishSchool::StaticClass(), T, Params);
			continue;
		}
		if (Type == TEXT("BossChest"))
		{
			// Appears after the Snapper falls (the fight spawns it); a journey that beat the boss
			// before chests existed finds it waiting, unopened.
			const UCMGameInstance* BGI = GetGameInstance<UCMGameInstance>();
			if (BGI && BGI->DefeatedBosses.Contains(TEXT("CrystalSnapper")))
			{
				const FTransform T(FRotator(0, 90.f, 0), TileToWorld(E.Tile));
				if (ACMChest* Chest = World->SpawnActorDeferred<ACMChest>(ACMChest::StaticClass(), T, this, nullptr, Params.SpawnCollisionHandlingOverride))
				{
					Chest->ChestId = TEXT("BossChest_Snapper");
					Chest->bBossChest = true;
					Chest->ItemReward = TEXT("Boots");
					Chest->GoldReward = 0;
					Chest->PotionReward = 0;
					Chest->FinishSpawning(T);
				}
			}
			continue;
		}
		if (Type == TEXT("ChestHidden"))
		{
			const FHouse* Home = Houses.FindByPredicate([](const FHouse& Hs) { return Hs.bHiddenChest; });
			if (!Home) continue;
			const FIntPoint HC = HiddenChestCorner(*Home);
			const bool bEast = !HouseMirror(*Home);
			// Faces into the room, its back to the side wall.
			const FVector Loc = GetActorLocation() + FVector((HC.X + 3.f) * VoxelSize, (HC.Y + 5.f) * VoxelSize, (Home->GroundZ + 1 - BaseZ) * VoxelSize);
			const FTransform T(FRotator(0, bEast ? 180.f : 0.f, 0), Loc);
			if (ACMChest* Chest = World->SpawnActorDeferred<ACMChest>(ACMChest::StaticClass(), T, this, nullptr, Params.SpawnCollisionHandlingOverride))
			{
				// The chest that used to sit on the Tidewell beach: same id, so opened saves stay opened.
				const FIntPoint IdTile = MapName == TEXT("Tidewell") ? FIntPoint(36, 34) : E.Tile;
				Chest->ChestId = FName(*FString::Printf(TEXT("%s_%d_%d"), *MapName, IdTile.X, IdTile.Y));
				Chest->GoldReward = 30 + (IdTile.X * 7 + IdTile.Y * 13) % 4 * 10;
				Chest->FinishSpawning(T);
			}
			continue;
		}
		if (Type.StartsWith(TEXT("Chest")))
		{
			// "Chest" faces south (toward the camera); ChestE / ChestW / ChestN turn it.
			const float Yaw = Type == TEXT("ChestE") ? 0.f : Type == TEXT("ChestW") ? 180.f : Type == TEXT("ChestN") ? -90.f : 90.f;
			const FTransform T(FRotator(0, Yaw, 0), TileToWorld(E.Tile));
			if (ACMChest* Chest = World->SpawnActorDeferred<ACMChest>(ACMChest::StaticClass(), T, this, nullptr, Params.SpawnCollisionHandlingOverride))
			{
				Chest->ChestId = FName(*FString::Printf(TEXT("%s_%d_%d"), *MapName, E.Tile.X, E.Tile.Y));
				Chest->GoldReward = 30 + (E.Tile.X * 7 + E.Tile.Y * 13) % 4 * 10;
				if (Type == TEXT("Chest50")) { Chest->GoldReward = 50; Chest->PotionReward = 0; }
				Chest->FinishSpawning(T);
			}
			continue;
		}
		if (!Type.StartsWith(TEXT("NPC_"))) continue;
		const FName RoleName(*Type.RightChop(4));
		FVector NPCLoc = TileToWorld(E.Tile) + FVector(0, 0, 92);
		// Shop keepers stand behind their counter.
		const int32 HouseIdx = HouseAt(TileToWorld(E.Tile));
		if (Houses.IsValidIndex(HouseIdx) && Houses[HouseIdx].Shop && Houses[HouseIdx].KeeperVoxel.X >= 0)
		{
			const FHouse& Hs = Houses[HouseIdx];
			NPCLoc = GetActorLocation() + FVector((Hs.KeeperVoxel.X + 0.5f) * VoxelSize, (Hs.KeeperVoxel.Y + 0.5f) * VoxelSize,
				(Hs.GroundZ + 1 - BaseZ) * VoxelSize + 92.f);
		}
		// v0.8 pass 2: the innkeeper behind the inn's bar, the trader behind the Trading Company's desk.
		else if (Houses.IsValidIndex(HouseIdx) && ((RoleName == TEXT("Innkeeper") && Houses[HouseIdx].Interior == InteriorInn) ||
			(RoleName == TEXT("Trader") && Houses[HouseIdx].Interior == InteriorTavern)))
		{
			const FHouse& Hs = Houses[HouseIdx];
			const int32 IX0 = Hs.Min.X * TileVoxels + 2, IX1 = (Hs.Max.X + 1) * TileVoxels - 3, IY0 = Hs.Min.Y * TileVoxels + 2;
			const int32 MidX = (IX0 + IX1) / 2;
			const FVector2D V = RoleName == TEXT("Innkeeper") ? FVector2D(MidX + 14.5f, IY0 + 12.5f) : FVector2D(MidX + 20.5f, IY0 + 4.5f);
			NPCLoc = GetActorLocation() + FVector(V.X * VoxelSize, V.Y * VoxelSize, (Hs.GroundZ + 1 - BaseZ) * VoxelSize + 92.f);
		}
		const FTransform T(FRotator::ZeroRotator, NPCLoc);
		if (ACMNPC* NPC = World->SpawnActorDeferred<ACMNPC>(ACMNPC::StaticClass(), T, this, nullptr, Params.SpawnCollisionHandlingOverride))
		{
			NPC->NPCRole = RoleName;
			NPC->Variant = RoleName == TEXT("Villager") ? VillagerIndex++ : (RoleName == TEXT("Fisher") ? FisherIndex++ : 0);
			// v0.8 pass 2: the new townsfolk wear villager bodies the four strollers don't use.
			if (RoleName == TEXT("Stablehand")) { NPC->Variant = 5; }
			else if (RoleName == TEXT("Dockmaster")) { NPC->Variant = 6; }
			else if (RoleName == TEXT("Trader")) { NPC->Variant = 11; }
			NPC->FinishSpawning(T);
		}
	}
	// The gate tunnel (v0.7), from its two floor corners.
	if (TunnelCorners.Num() >= 2)
	{
		FIntPoint A(FMath::Min(TunnelCorners[0].X, TunnelCorners[1].X), FMath::Min(TunnelCorners[0].Y, TunnelCorners[1].Y));
		FIntPoint B(FMath::Max(TunnelCorners[0].X, TunnelCorners[1].X), FMath::Max(TunnelCorners[0].Y, TunnelCorners[1].Y));
		const int32 TunnelMouth = A.X == 0 ? 1 : -1; // the map edge end ran on into the dark
		if (WorldData.IsValid())
		{
			// v0.7.9: the world carves the tunnel on through the rock; follow its floor to the open end.
			auto FloorAt = [&](int32 X) { for (int32 Y = A.Y; Y <= B.Y; ++Y) { if (Map.TerrainAt(X, Y) != 'N') return false; } return true; };
			for (int32 I = 0; I < 64; ++I)
			{
				if (TunnelMouth < 0) { if (!FloorAt(B.X + 1)) break; ++B.X; }
				else { if (!FloorAt(A.X - 1)) break; --A.X; }
			}
		}
		const FTransform T(FRotator::ZeroRotator, TileToWorld(A) - FVector(TileSize * 0.5f, TileSize * 0.5f, 0.f));
		if (ACMTunnel* Tn = World->SpawnActorDeferred<ACMTunnel>(ACMTunnel::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Tn->LenTiles = B.X - A.X + 1;
			Tn->WidthTiles = B.Y - A.Y + 1;
			Tn->MouthSide = TunnelMouth;
			Tn->bThrough = WorldData.IsValid();
			Tn->BoardText = FString(); // v0.7.1: no name boards
			Tn->SideOpenTiles = Map.Props.Num() > 0 ? 3 : 0; // v0.8 pass 2: Tidewell v2's gate tunnel shows its inside to the camera
			Tn->VoxelMat = VoxelMaterial;
			Tn->FadeMat = FadeMaterial;
			Tn->FinishSpawning(T);
		}
	}
	// Front doors that shut and lock at night.
	for (const FHouse& Hs : Houses)
	{
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 L = Hs.Door <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1, C = L / 2;
		// The doorway spans U = C-4 .. C+3 along its wall (centered on C); the wall is two voxels thick.
		FVector2D P; float Yaw;
		switch (Hs.Door)
		{
		case 0: P = FVector2D(X0 + C, Y1); Yaw = 90.f; break;     // south wall, outside is +Y
		case 1: P = FVector2D(X0 + C, Y0 + 1); Yaw = -90.f; break;
		case 2: P = FVector2D(X1, Y0 + C); Yaw = 0.f; break;      // east wall, outside is +X
		default: P = FVector2D(X0 + 1, Y0 + C); Yaw = 180.f; break;
		}
		const FVector Loc = GetActorLocation() + FVector(P.X * VoxelSize, P.Y * VoxelSize, (Hs.GroundZ - BaseZ) * VoxelSize);
		const FTransform T(FRotator(0, Yaw, 0), Loc);
		if (ACMHouseDoor* Door = World->SpawnActorDeferred<ACMHouseDoor>(ACMHouseDoor::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Door->bShop = Hs.Shop != 0;
			const FVector A = GetActorLocation() + FVector((X0 + 2) * VoxelSize, (Y0 + 2) * VoxelSize, 0);
			const FVector B = GetActorLocation() + FVector((X1 - 1) * VoxelSize, (Y1 - 1) * VoxelSize, 0);
			Door->Inside = FBox2D(FVector2D(A.X, A.Y), FVector2D(B.X, B.Y));
			Door->Width = 8.f * VoxelSize;
			Door->Height = 20.f * VoxelSize;
			Door->FinishSpawning(T);
		}
	}
	// v0.8 pass 2: smoke from the chimneys of the houses that have one.
	{
		TArray<FVector> Tops;
		for (const FHouse& Hs : Houses)
		{
			if (!Hs.bSmoke) continue;
			const FIntVector Ch = ChimneyAt(Hs);
			Tops.Add(GetActorLocation() + FVector((Ch.X + 2.f) * VoxelSize, (Ch.Y + 2.f) * VoxelSize, (Ch.Z + 1 - BaseZ) * VoxelSize));
		}
		if (Tops.Num() > 0)
		{
			const FTransform T(GetActorLocation());
			if (ACMChimneySmoke* Sm = World->SpawnActorDeferred<ACMChimneySmoke>(ACMChimneySmoke::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Sm->Tops = Tops;
				Sm->FinishSpawning(T);
			}
		}
	}
	// v0.7.1: the smith's forge on the weapon shop's north wall.
	for (const FHouse& Hs : Houses)
	{
		if (Hs.Shop != 2) continue;
		const int32 IX0 = Hs.Min.X * TileVoxels + 2, IX1 = (Hs.Max.X + 1) * TileVoxels - 3;
		const int32 KX = (IX0 + IX1) / 2;
		const FTransform T(FRotator::ZeroRotator, GetActorLocation() + FVector((KX + 0.5f) * VoxelSize, Hs.Min.Y * TileVoxels * VoxelSize, (Hs.GroundZ + 1 - BaseZ) * VoxelSize));
		if (ACMForge* Fg = World->SpawnActorDeferred<ACMForge>(ACMForge::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Fg->ChimneyTopZ = Hs.TopZ - (Hs.GroundZ + 1) + 3;
			Fg->FinishSpawning(T);
		}
	}
	// A lamp hangs from every ceiling over the middle of the room, lit in the evening.
	for (const FHouse& Hs : Houses)
	{
		const float CX = ((Hs.Min.X + Hs.Max.X + 1) * 0.5f) * TileSize, CY = ((Hs.Min.Y + Hs.Max.Y + 1) * 0.5f) * TileSize + (Hs.Shop ? 60.f : 25.f);
		// v0.7.1: hung higher (the lantern's base clears 2.25 m), and in shops over the customers' side, not the keeper.
		const FTransform T(FRotator::ZeroRotator, GetActorLocation() + FVector(CX, CY, (Hs.GroundZ + 18 - BaseZ) * VoxelSize));
		if (ACMHouseLamp* Lamp = World->SpawnActorDeferred<ACMHouseLamp>(ACMHouseLamp::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Lamp->bShop = Hs.Shop != 0;
			// The same windows the house builder cuts: two on the door's side, two on the south side.
			const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
			const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
			auto SideLen = [&](int32 Side) { return Side <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1; };
			auto AddWin = [&](int32 Side, int32 C)
			{
				FVector V; float Yaw;
				switch (Side)
				{
				case 0: V = FVector(X0 + C - 2, Y1, 0); Yaw = 0.f; break;
				case 1: V = FVector(X0 + C + 3, Y0 + 1, 0); Yaw = 180.f; break;
				case 2: V = FVector(X1, Y0 + C + 3, 0); Yaw = -90.f; break;
				default: V = FVector(X0 + 1, Y0 + C - 2, 0); Yaw = 90.f; break;
				}
				const FVector Loc = GetActorLocation() + FVector(V.X * VoxelSize, V.Y * VoxelSize, (Hs.GroundZ + 8 - BaseZ) * VoxelSize);
				Lamp->Windows.Add(FTransform(FRotator(0, Yaw, 0), Loc, FVector(1.f, 0.15f, 1.f)));
			};
			const int32 L = SideLen(Hs.Door);
			AddWin(Hs.Door, L / 4); AddWin(Hs.Door, L - 1 - L / 4);
			if (Hs.Door != 0) { const int32 LS = SideLen(0); AddWin(0, LS / 3); AddWin(0, LS - 1 - LS / 3); }
			Lamp->FinishSpawning(T);
		}
	}
	// Shop signs hang beside the door: a potion for the item shop, a sword and shield for the smith.
	for (const FHouse& Hs : Houses)
	{
		if (!Hs.Shop) continue;
		const int32 X0 = Hs.Min.X * TileVoxels, Y0 = Hs.Min.Y * TileVoxels;
		const int32 X1 = (Hs.Max.X + 1) * TileVoxels - 1, Y1 = (Hs.Max.Y + 1) * TileVoxels - 1;
		const int32 L = Hs.Door <= 1 ? X1 - X0 + 1 : Y1 - Y0 + 1, C = L / 2, U = C - 9;
		FVector2D P; float Yaw;
		switch (Hs.Door)
		{
		case 0: P = FVector2D(X0 + U, Y1 + 1); Yaw = 90.f; break;
		case 2: P = FVector2D(X1 + 1, Y0 + U); Yaw = 0.f; break;
		default: P = FVector2D(X0, Y0 + U); Yaw = 180.f; break;
		}
		const FVector Loc = GetActorLocation() + FVector(P.X * VoxelSize, P.Y * VoxelSize, (Hs.GroundZ + 18 - BaseZ) * VoxelSize);
		// The bracket sticks out along the wall's normal; turn it so the board faces along the wall.
		const FTransform T(FRotator(0, Yaw, 0), Loc);
		if (ACMShopSign* Sign = World->SpawnActorDeferred<ACMShopSign>(ACMShopSign::StaticClass(), T, this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Sign->Kind = Hs.Shop == 1 ? FName(TEXT("Item")) : FName(TEXT("Weapon"));
			Sign->FinishSpawning(T);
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

void ACMArea::ResetEnemies()
{
	int32 N = 0;
	for (FSpawnSlot& Slot : Slots)
	{
		if (Slot.Enemy.IsValid()) continue;
		Slot.Enemy = SpawnEnemy(Slot.Entry);
		N += Slot.Enemy.IsValid() ? 1 : 0;
	}
	if (N > 0) { UE_LOG(LogCrystal, Log, TEXT("ACMArea: %d enemies back in '%s'"), N, *MapName); }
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

void ACMArea::SpawnFoam()
{
	// Foam bits along every shore (water next to land, the dock posts included). The feet of
	// waterfalls have their own splash and foam (ACMWaterfalls).
	ACMFoam* Foam = GetWorld()->SpawnActor<ACMFoam>(ACMFoam::StaticClass(), FTransform::Identity);
	if (!Foam) return;
	const float Surface = -CMWorld::VoxelSize * 0.9f;
	for (int32 TY = 0; TY < Map.Height; ++TY)
		for (int32 TX = 0; TX < Map.Width; ++TX)
		{
			const TCHAR T = Map.TerrainAt(TX, TY);
			if (T != 'W' && T != 'w') continue;
			static const int32 N[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
			for (const auto& D : N)
			{
				const TCHAR O = Map.TerrainAt(TX + D[0], TY + D[1]);
				if (O == 'W' || O == 'w' || O == 0) continue;
				// On the water side of the edge between the two tiles.
				Foam->ShorePoints.Add(TileToWorld(FIntPoint(TX, TY)) + FVector(D[0] * 38.f, D[1] * 38.f, Surface));
				Foam->ShoreDirs.Add(FVector(D[0], D[1], 0.f));
				Foam->ShoreBeach.Add(O != 'K'); // waves break on the beach, not against the dock planks
			}
		}
	Foam->bOcean = MapName == TEXT("Tidewell");
	UE_LOG(LogCrystal, Log, TEXT("Foam: %d shore points, %d falls"), Foam->ShorePoints.Num(), Foam->FallPoints.Num());

}

bool ACMArea::IsHiddenSecretTile(int32 TX, int32 TY) const
{
	for (const FIntPoint& S : Secrets)
	{
		if (FMath::Abs(TX - S.X) <= 3 && FMath::Abs(TY - S.Y) <= 3)
		{
			const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
			return !(GI && GI->WorldFlags.Contains(SecretFlag(S)));
		}
	}
	return false;
}

FName ACMArea::SecretFlag(FIntPoint S) const { return FName(*FString::Printf(TEXT("Secret_%s_%d_%d"), *MapName, S.X, S.Y)); }

void ACMArea::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const UWorld* World = GetWorld();
	if (!World) return;
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	// v0.7.9: the terrain follows the hero.
	if (Player && Stream.IsValid() && !Stream->bAll)
	{
		const FVector At = Player->GetActorLocation();
		const FIntPoint C = ChunkOfTile(WorldToTile(At));
		if (ChunkInRange(C) && ChunkOwnership(C) != 0)
		{
			// He was moved far (a respawn, a test's jump): the ground must be there now.
			const FStreamState::FSlot* S = Stream->Slots.Find(C);
			if (!S || !S->bReady)
			{
				PrimeStreaming(At);
				const float Ground = TileToWorld(WorldToTile(At)).Z;
				if (At.Z < Ground - 60.f) { Player->SetActorLocation(FVector(At.X, At.Y, Ground + 100.f), false, nullptr, ETeleportType::TeleportPhysics); }
			}
		}
		UpdateStreaming(At);
	}
	SecretCheckTime -= DeltaSeconds;
	const bool bSecretCheck = SecretCheckTime <= 0.f;
	if (bSecretCheck) { SecretCheckTime = 1.f; }
	// Standing on a secret shelf puts it on the map.
	if (Player && Secrets.Num() > 0 && bSecretCheck)
	{
		const FIntPoint PT = WorldToTile(Player->GetActorLocation());
		for (const FIntPoint& S : Secrets)
		{
			if (FMath::Abs(PT.X - S.X) <= 2 && FMath::Abs(PT.Y - S.Y) <= 2)
			{
				if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
				{
					bool bAlready = true;
					GI->WorldFlags.Add(SecretFlag(S), &bAlready);
					if (!bAlready)
					{
						UE_LOG(LogCrystal, Log, TEXT("Found secret %s"), *SecretFlag(S).ToString());
						CMSfx::Play(this, TEXT("LevelChoice"), 0.7f, 1.2f, 0.f);
						if (ACMGameMode* GM = World->GetAuthGameMode<ACMGameMode>()) { GM->ShowMessage(NSLOCTEXT("CM", "SecretFound", "You found a secret place!"), 2.5f); }
					}
				}
			}
		}
	}
	// Defeated enemies stay down until the hero leaves the area and comes back (the area is rebuilt
	// on entry, which spawns every slot afresh).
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

void ACMArea::BuildUnderlay()
{
	if (Underlay) { Underlay->DestroyComponent(); Underlay = nullptr; }
	if (!CVarUnderlay.GetValueOnGameThread()) return;
	TArray<FVector> V; TArray<int32> Tri; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan;
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();
	const int32 Last = TileVoxels - 1;
	for (int32 TY = 0; TY < Map.Height; ++TY)
		for (int32 TX = 0; TX < Map.Width; ++TX)
		{
			const TCHAR T = Map.TerrainAt(TX, TY);
			if (T == 'W' || T == 'w' || T == 'K' || T == 'B') continue; // water shows its own bed
			if (T == 'R')
			{
				// Waterfalls hollow their cliffs and the ponds above them sink into the rock top,
				// below anything sampled here: no skin there.
				FFallPlan F;
				bool bFall = IsWaterfallSource(Map, TX, TY) || FallPlanAt(Map, TX, TY, F);
				for (int32 D = -1; D <= 1 && !bFall; ++D) { bFall = FallPlanAt(Map, TX + D, TY + 1, F); }
				if (bFall) continue;
			}
			// The lowest ground in the tile, one voxel under it. Sampled along all four borders (cliff
			// faces slope down there: their real top is CliffSlopeTop, under GroundTop) and on a grid
			// inside (ramps, banks and the uneven cliff tops). Corners and the middle alone missed the
			// sloped cliff faces, and the skin stuck out over them as flat grey slabs.
			int32 Lo = MAX_int32;
			auto Sample = [&](int32 LX, int32 LY)
			{
				const int32 Full = GroundTop(Map, TX, TY, LX, LY);
				Lo = FMath::Min(Lo, T == 'R' ? CliffSlopeTop(Map, TX, TY, LX, LY, Full) : Full);
			};
			for (int32 K = 0; K <= Last; ++K) { Sample(K, 0); Sample(K, Last); Sample(0, K); Sample(Last, K); }
			for (int32 LY = 2; LY < Last; LY += 3) { for (int32 LX = 2; LX < Last; LX += 3) { Sample(LX, LY); } }
			const float Z = (Lo - BaseZ - 1) * VoxelSize - 0.5f;
			const uint8 C = (T == 'G' || T == 'g' || T == 'E' || T == 'O' || T == 'T') ? CMPal::GrassDark1
				: (T == 'S') ? CMPal::Sand1 : (T == 'R' || T == 'M' || T == 'Q' || T == 'H') ? CMPal::Stone1 : CMPal::Dirt1;
			const int32 B = V.Num();
			// A hair larger than the tile so neighbouring skins overlap instead of leaving their own gaps.
			const float X0 = TX * TileSize - 1.f, Y0 = TY * TileSize - 1.f, X1 = (TX + 1) * TileSize + 1.f, Y1 = (TY + 1) * TileSize + 1.f;
			V.Add(FVector(X0, Y0, Z)); V.Add(FVector(X1, Y0, Z)); V.Add(FVector(X1, Y1, Z)); V.Add(FVector(X0, Y1, Z));
			for (int32 K = 0; K < 4; ++K) { N.Add(FVector::UpVector); Col.Add(Pal[C] * 0.8f); Tan.Add(FProcMeshTangent(1, 0, 0)); UV.Add(FVector2D(0, 0)); }
			Tri.Append({ B, B + 2, B + 1, B, B + 3, B + 2 });
		}
	if (!V.Num()) return;
	Underlay = NewObject<UProceduralMeshComponent>(this, TEXT("Underlay"), RF_Transient);
	Underlay->SetupAttachment(Root);
	Underlay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Underlay->SetCastShadow(false);
	Underlay->RegisterComponent();
	Underlay->CreateMeshSection_LinearColor(0, V, Tri, N, UV, Col, Tan, false);
	Underlay->SetMaterial(0, VoxelMaterial);
	UE_LOG(LogCrystal, Log, TEXT("Underlay: %d land tiles in %s"), V.Num() / 4, *MapName);
}

void ACMArea::BuildFarSea()
{
	if (FarSea) { FarSea->DestroyComponent(); FarSea = nullptr; }
	bool bSide[4];
	bool bAny = false;
	for (int32 I = 0; I < 4; ++I) { bSide[I] = IsWaterish(Map.MarginTerrain[I]); bAny |= bSide[I]; }
	if (!bAny) { return; }

	// The built chunks reach one chunk past the map on every side; the far sea starts there.
	const float X0 = -ChunkTiles * TileSize;
	const float Y0 = -ChunkTiles * TileSize;
	const float X1 = (FMath::DivideAndRoundUp(Map.Width, ChunkTiles) + 1) * ChunkTiles * TileSize;
	const float Y1 = (FMath::DivideAndRoundUp(Map.Height, ChunkTiles) + 1) * ChunkTiles * TileSize;
	const float R = 60000.f; // 600 m: well past the fog
	const float Z = -VoxelSize; // the top of the water voxels
	const float XS[4] = { X0 - R, X0, X1, X1 + R };
	const float YS[4] = { Y0 - R, Y0, Y1, Y1 + R };

	TArray<FVector> V; TArray<int32> Tri; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan;
	const FLinearColor Deep = CMPal::LinearColors()[CMPal::WaterAbyss];
	for (int32 IY = 0; IY < 3; ++IY)
		for (int32 IX = 0; IX < 3; ++IX)
		{
			if (IX == 1 && IY == 1) { continue; } // the area itself
			// Which sides this cell lies beyond: N = small Y, S = large Y, W = small X, E = large X.
			const bool bN = IY == 0, bS = IY == 2, bW = IX == 0, bE = IX == 2;
			const bool bWater = (bN && bSide[0]) || (bS && bSide[2]) || (bW && bSide[3]) || (bE && bSide[1]);
			if (!bWater) { continue; }
			const int32 B = V.Num();
			V.Add(FVector(XS[IX], YS[IY], Z)); V.Add(FVector(XS[IX + 1], YS[IY], Z));
			V.Add(FVector(XS[IX + 1], YS[IY + 1], Z)); V.Add(FVector(XS[IX], YS[IY + 1], Z));
			for (int32 K = 0; K < 4; ++K) { N.Add(FVector::UpVector); Col.Add(Deep); Tan.Add(FProcMeshTangent(1, 0, 0)); }
			UV.Add(FVector2D(0, 0)); UV.Add(FVector2D(1, 0)); UV.Add(FVector2D(1, 1)); UV.Add(FVector2D(0, 1));
			Tri.Append({ B, B + 2, B + 1, B, B + 3, B + 2 });
		}
	FarSea = NewObject<UProceduralMeshComponent>(this, TEXT("FarSea"), RF_Transient);
	FarSea->SetupAttachment(Root);
	FarSea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarSea->SetCastShadow(false);
	FarSea->RegisterComponent();
	// Section 0: the same translucent water as the near sea; section 1: a dark floor below it,
	// as deep as the deepest voxel sea bed, so both read alike.
	TArray<FLinearColor> SurfCol; SurfCol.Init(CMPal::LinearColors()[CMPal::WaterAbyss], Col.Num());
	FarSea->CreateMeshSection_LinearColor(0, V, Tri, N, UV, SurfCol, Tan, false);
	TArray<FVector> VB = V;
	for (FVector& P : VB) { P.Z = -18.f * VoxelSize; }
	FarSea->CreateMeshSection_LinearColor(1, VB, Tri, N, UV, Col, Tan, false);
	FarSea->SetMaterial(0, WaterMaterial ? WaterMaterial.Get() : VoxelMaterial.Get());
	if (VoxelMaterial) { FarSea->SetMaterial(1, VoxelMaterial); }
	UE_LOG(LogCrystal, Log, TEXT("Far sea: %d panels"), V.Num() / 4);
}

void ACMArea::BuildWaterfalls()
{
	if (Waterfalls) { Waterfalls->Destroy(); Waterfalls = nullptr; }
	UWorld* World = GetWorld();
	if (!World) return;
	// One fall per run of side-by-side waterfall tiles at the same height. Where the rock beside a
	// run is not a fall, the water stops a voxel short of it (the channel on top does too).
	TArray<ACMWaterfalls::FFall> Falls;
	WaterfallTiles.Reset();
	for (int32 TY = 0; TY < Map.Height; ++TY)
		for (int32 TX = 0; TX < Map.Width; ++TX)
		{
			if (!IsWaterfallSource(Map, TX, TY)) continue;
			const int32 H = Map.HeightAt(TX, TY);
			int32 TX1 = TX;
			while (IsWaterfallSource(Map, TX1 + 1, TY) && Map.HeightAt(TX1 + 1, TY) == H) { ++TX1; }
			ACMWaterfalls::FFall F;
			F.X0 = TX * TileSize + (IsWaterfallSource(Map, TX - 1, TY) ? 0.f : VoxelSize);
			F.X1 = (TX1 + 1) * TileSize - (IsWaterfallSource(Map, TX1 + 1, TY) ? 0.f : VoxelSize);
			F.FaceY = (TY + 1) * TileSize;
			F.TopZ = H * LevelHeight;
			F.PoolZ = Map.HeightAt(TX, TY + 1) * LevelHeight - VoxelSize * 0.9f;
			// v0.7.8: the water starts where its source is (see FFallPlan).
			FFallPlan Plan;
			if (FallPlanAt(Map, TX, TY, Plan))
			{
				if (Plan.Style == EFallStyle::Spring) { F.TopZ = (Plan.MouthR + 1) * VoxelSize; }
				if (Plan.Style == EFallStyle::Cascade)
				{
					// The upper drop, from the mouth in the set-back face into the ledge pool...
					ACMWaterfalls::FFall U = F;
					U.X0 += VoxelSize * 2.f; U.X1 -= VoxelSize * 2.f;
					U.FaceY = TY * TileSize + Plan.FaceLY * VoxelSize;
					U.TopZ = (Plan.MouthR + 1) * VoxelSize;
					U.PoolZ = Plan.LedgeR * VoxelSize - VoxelSize * 0.9f;
					Falls.Add(U);
					// ...then over the ledge's lip into the pool below.
					F.TopZ = Plan.LedgeR * VoxelSize;
				}
				UE_LOG(LogCrystal, Log, TEXT("Waterfall %d-%d,%d: %s source, drop %d levels"), TX, TX1, TY,
					Plan.Style == EFallStyle::Spring ? TEXT("spring mouth") : Plan.Style == EFallStyle::Pond ? TEXT("cliff-top pond") : TEXT("cascade with a ledge pool"), H - Map.HeightAt(TX, TY + 1));
			}
			Falls.Add(F);
			WaterfallTiles.Add(FIntPoint((TX + TX1) / 2, TY));
			TX = TX1;
		}
	if (Falls.Num() == 0) return;
	FActorSpawnParameters P; P.Owner = this; P.ObjectFlags |= RF_Transient;
	Waterfalls = World->SpawnActor<ACMWaterfalls>(ACMWaterfalls::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, P);
	if (!Waterfalls) return;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Waterfall.M_Waterfall"));
	Waterfalls->Build(Falls, Mat ? Mat : WaterMaterial.Get());
	UE_LOG(LogCrystal, Log, TEXT("Waterfalls: %d in '%s'"), Falls.Num(), *MapName);
}

void ACMArea::BuildSea()
{
	if (MapName != TEXT("Tidewell")) { return; }
	UWorld* World = GetWorld();
	if (!World) return;
	// The same extent the chunks cover: one chunk past the map on every side.
	const int32 TX0 = -ChunkTiles, TY0 = -ChunkTiles;
	const int32 TX1 = (FMath::DivideAndRoundUp(Map.Width, ChunkTiles) + 1) * ChunkTiles;
	const int32 TY1 = (FMath::DivideAndRoundUp(Map.Height, ChunkTiles) + 1) * ChunkTiles;
	const int32 DW = TX1 - TX0, DH = TY1 - TY0;
	auto IsSea = [&](int32 X, int32 Y) { if (!OwnsTile(FIntPoint(X, Y))) return false; /* v0.7.9: a neighbor region's rivers are not the sea */ const TCHAR T = Map.TerrainAt(X, Y); return T == 'W' || T == 'w' || T == 'K' || T == 'B'; }; // v0.8: water under the stream's bridges too
	auto IsShore = [&](int32 X, int32 Y) { const TCHAR T = Map.TerrainAt(X, Y); return T != 'W' && T != 'w' && T != 'K' && T != 'B'; };
	// Signed distance (tiles) from each tile center to the shoreline: + over the sea, - on land.
	TArray<float> Dist; Dist.SetNumUninitialized(DW * DH);
	constexpr int32 R = 14;
	for (int32 Y = 0; Y < DH; ++Y)
		for (int32 X = 0; X < DW; ++X)
		{
			const int32 MX = X + TX0, MY = Y + TY0;
			const bool bSea = IsSea(MX, MY);
			float Best = R;
			for (int32 DY = -R; DY <= R; ++DY)
				for (int32 DX = -R; DX <= R; ++DX)
				{
					const float D = FMath::Sqrt((float)(DX * DX + DY * DY));
					if (D >= Best) continue;
					if (bSea ? IsShore(MX + DX, MY + DY) : IsSea(MX + DX, MY + DY)) { Best = D; }
				}
			Dist[Y * DW + X] = bSea ? Best - 0.5f : -(Best - 0.5f);
		}
	auto DistTile = [&](int32 X, int32 Y) { return Dist[FMath::Clamp(Y - TY0, 0, DH - 1) * DW + FMath::Clamp(X - TX0, 0, DW - 1)]; };
	auto DistAt = [&](float FX, float FY) // in tiles, map coords
	{
		const float GX = FX - 0.5f, GY = FY - 0.5f;
		const int32 X0 = FMath::FloorToInt(GX), Y0 = FMath::FloorToInt(GY);
		const float AX = GX - X0, AY = GY - Y0;
		return FMath::Lerp(FMath::Lerp(DistTile(X0, Y0), DistTile(X0 + 1, Y0), AX), FMath::Lerp(DistTile(X0, Y0 + 1), DistTile(X0 + 1, Y0 + 1), AX), AY);
	};

	// The sheet: three vertices per tile, over sea tiles and the beach tiles next to them (where
	// it rests just under the sand, so only the wash shows).
	constexpr int32 Sub = 3;
	const int32 GW = DW * Sub + 1, GH = DH * Sub + 1;
	auto Included = [&](int32 MX, int32 MY) { return IsSea(MX, MY) || (DistTile(MX, MY) > -1.6f && Map.HeightAt(MX, MY) == 0 && Map.TerrainAt(MX, MY) != 'H'); };
	TArray<int32> Index; Index.Init(INDEX_NONE, GW * GH);
	TArray<FVector> V; TArray<int32> Tri; TArray<FVector> N; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan;
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();
	auto Vert = [&](int32 GX, int32 GY)
	{
		int32& I = Index[GY * GW + GX];
		if (I != INDEX_NONE) return I;
		const float FX = TX0 + GX / (float)Sub, FY = TY0 + GY / (float)Sub;
		const float D = DistAt(FX, FY);
		// Under a dock the swell is gentle (it mustn't poke through the planks).
		const int32 MX = FMath::FloorToInt(FMath::Clamp(FX, TX0 + 0.f, TX1 - 0.01f)), MY = FMath::FloorToInt(FMath::Clamp(FY, TY0 + 0.f, TY1 - 0.01f));
		const bool bDock = Map.TerrainAt(MX, MY) == 'K' || Map.TerrainAt(MX, MY) == 'B' || Map.TerrainAt(FMath::FloorToInt(FX - 0.01f), MY) == 'K' || Map.TerrainAt(MX, FMath::FloorToInt(FY - 0.01f)) == 'K';
		// Fade out toward the outer edge, where the flat far sea takes over.
		const float Edge = FMath::Min(FMath::Min(FX - TX0, TX1 - FX), FMath::Min(FY - TY0, TY1 - FY));
		const float Fade = FMath::Clamp(Edge / 3.f, 0.f, 1.f) * (bDock ? 0.25f : 1.f);
		const float Z = D >= 0.f ? -VoxelSize : -VoxelSize - 2.f;
		I = V.Num();
		V.Add(FVector(FX * TileSize, FY * TileSize, Z));
		N.Add(FVector::UpVector);
		UV.Add(FVector2D(D, Fade));
		Tan.Add(FProcMeshTangent(1, 0, 0));
		// Pale and clear by the shore, deepening out to sea.
		FLinearColor C;
		// (One translucent layer, where the voxel sea had a body: a band deeper and a little darker.)
		if (D < 1.f) C = FMath::Lerp(Pal[CMPal::WaterShallow], Pal[CMPal::Water1], FMath::Max(D, 0.f));
		else if (D < 3.f) C = FMath::Lerp(Pal[CMPal::Water1], Pal[CMPal::WaterMid], (D - 1.f) / 2.f);
		else if (D < 7.f) C = FMath::Lerp(Pal[CMPal::WaterMid], Pal[CMPal::WaterDeep], (D - 3.f) / 4.f);
		else C = FMath::Lerp(Pal[CMPal::WaterDeep], Pal[CMPal::WaterAbyss], FMath::Clamp((D - 7.f) / 5.f, 0.f, 1.f));
		C = C * 0.85f; C.A = 1.f;
		Col.Add(C);
		return I;
	};
	// v0.8.0: out at sea, six tiles or more from any shore, the swell is long and low (about seven
	// tiles from crest to crest), so one quad per tile shows it as well as nine. Those tiles take a
	// single polygon whose edges keep the in-between vertices wherever a finer tile meets them, so
	// the sheet has no cracks. This roughly halves Tidewell's sea.
	constexpr float CoarseFrom = 6.f;
	TArray<uint8> Kind; Kind.Init(0, DW * DH); // 0 left out, 1 fine, 2 coarse
	for (int32 Y = 0; Y < DH; ++Y)
		for (int32 X = 0; X < DW; ++X)
		{
			const int32 MX = TX0 + X, MY = TY0 + Y;
			if (!Included(MX, MY)) continue;
			const bool bFar = DistAt(MX, MY) >= CoarseFrom && DistAt(MX + 1, MY) >= CoarseFrom && DistAt(MX, MY + 1) >= CoarseFrom && DistAt(MX + 1, MY + 1) >= CoarseFrom
				&& X > 2 && Y > 2 && X < DW - 3 && Y < DH - 3; // the faded rim stays fine
			Kind[Y * DW + X] = bFar ? 2 : 1;
		}
	auto KindAt = [&](int32 X, int32 Y) -> uint8 { return (X >= 0 && Y >= 0 && X < DW && Y < DH) ? Kind[Y * DW + X] : 0; };
	TArray<int32> Ring;
	for (int32 Y = 0; Y < DH; ++Y)
		for (int32 X = 0; X < DW; ++X)
		{
			const uint8 K = Kind[Y * DW + X];
			if (K == 0) continue;
			const int32 GX0 = X * Sub, GY0 = Y * Sub;
			if (K == 1)
			{
				for (int32 SY = 0; SY < Sub; ++SY)
					for (int32 SX = 0; SX < Sub; ++SX)
					{
						const int32 GX = GX0 + SX, GY = GY0 + SY;
						const int32 A = Vert(GX, GY), B = Vert(GX + 1, GY), C = Vert(GX + 1, GY + 1), D = Vert(GX, GY + 1);
						Tri.Append({ A, C, B, A, D, C });
					}
				continue;
			}
			// Coarse: walk the tile's edge (as A, B, C, D go), adding the in-between vertices on a side
			// shared with a fine tile, then fan from the first corner (same winding as the quads).
			Ring.Reset();
			const bool bFine[4] = { KindAt(X, Y - 1) == 1, KindAt(X + 1, Y) == 1, KindAt(X, Y + 1) == 1, KindAt(X - 1, Y) == 1 };
			for (int32 I = 0; I < Sub; ++I) { if (I == 0 || bFine[0]) Ring.Add(Vert(GX0 + I, GY0)); }
			for (int32 I = 0; I < Sub; ++I) { if (I == 0 || bFine[1]) Ring.Add(Vert(GX0 + Sub, GY0 + I)); }
			for (int32 I = 0; I < Sub; ++I) { if (I == 0 || bFine[2]) Ring.Add(Vert(GX0 + Sub - I, GY0 + Sub)); }
			for (int32 I = 0; I < Sub; ++I) { if (I == 0 || bFine[3]) Ring.Add(Vert(GX0, GY0 + Sub - I)); }
			for (int32 I = 1; I + 1 < Ring.Num(); ++I) { Tri.Append({ Ring[0], Ring[I + 1], Ring[I] }); }
		}
	// v0.8.0: one sea only. The sea used to be saved into the level each time the editor (or
	// cm_setup.py) built the area, and was never taken away: L_Tidewell had piled up nine old sheets
	// under the live one, each drawn every frame. Clear any old ones, and keep this one out of the
	// saved level.
	for (TActorIterator<ACMSea> It(World); It; ++It) { It->Destroy(); }
	FActorSpawnParameters P; P.Owner = this; P.ObjectFlags |= RF_Transient;
	ACMSea* Sea = World->SpawnActor<ACMSea>(ACMSea::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, P);
	if (!Sea) return;
	Sea->Sheet->CreateMeshSection_LinearColor(0, V, Tri, N, UV, Col, Tan, false);
	if (UMaterialInterface* SeaMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_SeaSwell.M_SeaSwell"))) { Sea->Sheet->SetMaterial(0, SeaMat); }
	else { Sea->Sheet->SetMaterial(0, WaterMaterial ? WaterMaterial.Get() : VoxelMaterial.Get()); }
	// The swell grows the sheet's bounds (world position offset moves it up to ~40 cm).
	Sea->Sheet->SetBoundsScale(1.2f);
	Sea->SetDistances(MoveTemp(Dist), FIntPoint(TX0, TY0), DW, DH, TileSize);

	// The boats, each its own mesh so it can bob and rock on the swell.
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		if (!E.Type.ToString().StartsWith(TEXT("Boat"))) continue;
		const int32 CX = E.Tile.X * TileVoxels + TileVoxels / 2, CY = E.Tile.Y * TileVoxels + TileVoxels / 2;
		FCMVoxelGrid G(28, 28, BaseZ + 20);
		BuildBoat(FWorldGrid{ G, CX - 14, CY - 14 }, CX, CY, E.Type == TEXT("BoatEW"));
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Sea);
		M->SetupAttachment(Sea->GetRootComponent());
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->RegisterComponent();
		M->SetRelativeLocation(FVector(CX * VoxelSize, CY * VoxelSize, 0.f));
		CMVoxelMesher::BuildSection(M, 0, G, VoxelSize, FVector(-14.f * VoxelSize, -14.f * VoxelSize, -BaseZ * VoxelSize), false, VoxelMaterial);
		// A blocker so the hero can't walk through it from the dock.
		UBoxComponent* Bx = NewObject<UBoxComponent>(Sea);
		Bx->SetupAttachment(Sea->GetRootComponent());
		Bx->SetRelativeLocation(FVector(CX * VoxelSize, CY * VoxelSize, 60.f));
		Bx->SetBoxExtent(E.Type == TEXT("BoatEW") ? FVector(150.f, 65.f, 80.f) : FVector(65.f, 150.f, 80.f));
		Bx->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Bx->RegisterComponent();
		Sea->AddRider(M, 1.f);
	}
	// v0.8: the cargo ship at anchor ([props] Ship), its own mesh rocking gently, with a blocker.
	for (const FCMPropEntry& Pr : Map.Props)
	{
		if (Pr.Type != TEXT("Ship")) continue;
		const int32 LenV = (Pr.Max.X - Pr.Min.X + 1) * TileVoxels, WidV = (Pr.Max.Y - Pr.Min.Y + 1) * TileVoxels;
		const int32 CX = (Pr.Min.X + Pr.Max.X + 1) * TileVoxels / 2, CY = (Pr.Min.Y + Pr.Max.Y + 1) * TileVoxels / 2;
		FCMVoxelGrid G(LenV + 24, WidV + 8, BaseZ + 96);
		CMTownProps::BuildShip(G, BaseZ - 1, FCString::Atoi(*Pr.Get(TEXT("masts"), TEXT("3"))));
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Sea);
		M->SetupAttachment(Sea->GetRootComponent());
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->RegisterComponent();
		M->SetRelativeLocation(FVector(CX * VoxelSize, CY * VoxelSize, 0.f));
		CMVoxelMesher::BuildSection(M, 0, G, VoxelSize, FVector(-G.SX * 0.5f * VoxelSize, -G.SY * 0.5f * VoxelSize, -BaseZ * VoxelSize), false, VoxelMaterial);
		UBoxComponent* Bx = NewObject<UBoxComponent>(Sea);
		Bx->SetupAttachment(Sea->GetRootComponent());
		Bx->SetRelativeLocation(FVector(CX * VoxelSize, CY * VoxelSize, 100.f));
		Bx->SetBoxExtent(FVector(LenV * VoxelSize * 0.5f, WidV * VoxelSize * 0.45f, 150.f));
		Bx->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Bx->RegisterComponent();
		Sea->AddRider(M, 0.35f);
	}
	UE_LOG(LogCrystal, Log, TEXT("Sea: %d vertices, %d triangles"), V.Num(), Tri.Num() / 3);
}

void ACMArea::SpawnShardClusters()
{
	// v0.7.1: the map data places the (few, tucked-away) clusters: "Crystal" spawns.
	int32 N = 0;
	for (const FCMSpawnEntry& E : Map.Spawns)
	{
		if (E.Type != FName(TEXT("Crystal"))) continue;
		const int32 TX = E.Tile.X, TY = E.Tile.Y;
		const int32 SX = TX * TileVoxels + 2 + (int32)(CMHash(TX, TY, 1, 127) % 4);
		const int32 SY = TY * TileVoxels + 2 + (int32)(CMHash(TX, TY, 2, 131) % 4);
		const FVector Loc = GetActorLocation() + FVector((SX + 0.5f) * VoxelSize, (SY + 0.5f) * VoxelSize, Map.HeightAt(TX, TY) * LevelHeight);
		const FTransform Tr(FRotator(0, (CMHash(TX, TY, 6, 151) % 4) * 90.f, 0), Loc);
		if (ACMShardCluster* SC = GetWorld()->SpawnActorDeferred<ACMShardCluster>(ACMShardCluster::StaticClass(), Tr, this))
		{
			SC->Seed = CMHash(TX, TY, 3, 137);
			SC->FinishSpawning(Tr);
			++N;
		}
	}
	UE_LOG(LogCrystal, Log, TEXT("Crystal clusters: %d"), N);
}

void ACMArea::SpawnSwayTrees()
{
	UWorld* World = GetWorld();
	if (!World) return;
	FActorSpawnParameters P; P.Owner = this;
	ACMTreeSway* Sway = World->SpawnActor<ACMTreeSway>(ACMTreeSway::StaticClass(), GetActorLocation(), FRotator::ZeroRotator, P);
	if (!Sway) return;
	for (int32 TY = 0; TY < Map.Height; ++TY)
		for (int32 TX = 0; TX < Map.Width; ++TX)
		{
			if (Map.TerrainAt(TX, TY) != 'E') continue;
			const uint32 Seed = CMHash(TX, TY, 0, 53);
			const int32 JX = (int32)(Seed % 3) - 1, JY = (int32)((Seed >> 4) % 3) - 1;
			const int32 Z0 = BaseZ + Map.HeightAt(TX, TY) * LevelVoxels;
			if ((Seed >> 8) % 5 < 2 && CVarTreeCrowns.GetValueOnAnyThread() == 0) continue;
			if ((Seed >> 8) % 5 < 2)
			{
				// v0.7.8: a broadleaf's crown, pivoting where the branches leave the trunk.
				const int32 TrunkH = 7 + (Seed % 3);
				FCMVoxelGrid G(26, 26, 18);
				// Built with its crown centre (Z0 + TrunkH + 2 in the tree's own frame) at grid z 7, so the
				// whole crown (about 6 below to 7 above it) fits; it pivots at grid z 4, among the branches.
				BuildBroadleaf(G, 13, 13, 5 - TrunkH, Seed, false, true);
				const FVector Loc = GetActorLocation() + FVector((TX * TileVoxels + TileVoxels / 2 + JX) * VoxelSize, (TY * TileVoxels + TileVoxels / 2 + JY) * VoxelSize, (Z0 + TrunkH - 1 - BaseZ) * VoxelSize);
				Sway->AddTree(G, FVector(13.f, 13.f, 4.f), Loc, VoxelSize, VoxelMaterial, true);
				continue;
			}
			FCMVoxelGrid G(14, 14, 26);
			BuildTree(G, 7, 7, 0, Seed);
			for (int32 Z = 0; Z < 3; ++Z) for (int32 Y = 0; Y < 14; ++Y) for (int32 X = 0; X < 14; ++X) { G.Set(X, Y, Z, CMPal::Empty); }
			const FVector Loc = GetActorLocation() + FVector((TX * TileVoxels + TileVoxels / 2 + JX) * VoxelSize, (TY * TileVoxels + TileVoxels / 2 + JY) * VoxelSize, (Z0 + 3 - BaseZ) * VoxelSize);
			Sway->AddTree(G, FVector(7.f, 7.f, 3.f), Loc, VoxelSize, VoxelMaterial);
		}
	UE_LOG(LogCrystal, Log, TEXT("Swaying trees: %d (%d broadleaf crowns)"), Sway->Num(), Sway->NumBroadleaf());
}
