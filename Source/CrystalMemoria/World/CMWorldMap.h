#pragma once

#include "CoreMinimal.h"
#include "World/CMTileMap.h"
#include "World/CMLayout.h"

/** v0.7.9: one region (a map file) placed on the world grid by Content/MapData/World.txt. */
struct FCMRegion
{
	FString Name;                            // the map file, e.g. "Tidewell"
	FString Label;                           // shown on the banner and in saves
	FIntPoint Offset = FIntPoint::ZeroValue; // world tile of the region's tile (0, 0)
	FIntPoint Size = FIntPoint::ZeroValue;   // tiles
	FCMTileMap Map;                          // the region's own map (layout edits and world carves applied)
	TArray<CMLayout::FSuggestion> Suggestions; // the Town Layout Editor's boxes, in the region's frame

	bool Contains(FIntPoint WorldTile) const
	{
		return WorldTile.X >= Offset.X && WorldTile.Y >= Offset.Y && WorldTile.X < Offset.X + Size.X && WorldTile.Y < Offset.Y + Size.Y;
	}
	/** Tiles from a world tile to the region's rectangle (0 inside). */
	int32 Distance(FIntPoint T) const
	{
		const int32 DX = FMath::Max3(Offset.X - T.X, T.X - (Offset.X + Size.X - 1), 0);
		const int32 DY = FMath::Max3(Offset.Y - T.Y, T.Y - (Offset.Y + Size.Y - 1), 0);
		return FMath::Max(DX, DY);
	}
};

/**
 * v0.8: what World.txt and the map files say, read without building anything (the game's world and the
 * pause menu's map both start from it).
 *
 * Block world (World.txt has a [grid] line "<block tiles> <columns> <rows>"): every painted block is a
 * file Content/MapData/Blocks/B_<col>_<row>.txt, col 0 in the west and row 0 in the SOUTH, so block
 * (c, r) starts at world tile (c * BlockTiles, (Rows - 1 - r) * BlockTiles) and world +Y is still south.
 * The block's [name] is its region id (saves, chests, music and signs key on it; B_<col>_<row> if it has
 * none) and its [label] is shown. A block with no file is open sea, as is everything past the grid.
 *
 * Older worlds list "[regions]" lines instead ("map x y revealed label"), each map at any offset.
 */
struct CRYSTALMEMORIA_API FCMWorldLayout
{
	struct FEntry
	{
		FString Name, Label;
		FIntPoint Offset = FIntPoint::ZeroValue;   // world tile of the map's tile (0, 0)
		FIntPoint Block = FIntPoint(-1, -1);       // block world: its column and row (row 0 = south)
		bool bStartRevealed = false;
		FCMTileMap Map;                            // as read (no layout edits or carves)
	};
	struct FCarve { FIntPoint Min, Max; TCHAR Terrain = TEXT('D'); int32 Height = 0; };

	FIntPoint WorldSize = FIntPoint(260, 180);
	int32 BlockTiles = 0, BlockCols = 0, BlockRows = 0;
	TArray<FEntry> Entries;
	TArray<FCarve> Carves;

	bool IsBlockWorld() const { return BlockTiles > 0; }
	/** World tile of a block's tile (0, 0); row 0 is the southmost row. */
	FIntPoint BlockOrigin(int32 Col, int32 Row) const { return FIntPoint(Col * BlockTiles, (BlockRows - 1 - Row) * BlockTiles); }
	static FString BlockPath(int32 Col, int32 Row);
	/**
	 * The level to open for a region (a save's area, a dev reload). Regions of a block world have no
	 * levels of their own: any world level holds them all, so they open L_Tidewell and the hero is put
	 * in his region by position. Otherwise (no [grid], or cm.OpenWorld 0) it is L_<Area> as before.
	 */
	static FName LevelFor(const FString& Area);
	/** Reads World.txt and the maps it names (or the block files). False, with a logged reason, if there is none. */
	static bool Read(FCMWorldLayout& Out, const TCHAR* Who);
};

/**
 * v0.7.9: the open world. Every region of World.txt keeps its own map and tile frame (so each looks
 * exactly as it did on its own), placed at its offset on one world grid. Stitched holds all of them
 * on that grid, with the ground between regions continuing the nearest region's margin; regions read
 * it past their own edge. [carve] lines of World.txt open the ways between regions.
 */
struct FCMWorldData
{
	TArray<FCMRegion> Regions;
	FCMTileMap Stitched;
	FIntPoint StitchOrigin = FIntPoint::ZeroValue; // world tile of Stitched's tile (0, 0)

	/** v0.8 block world: World.txt's [grid] (0 BlockTiles: the v0.7.9 [regions] list) and each block's region (-1: open sea). */
	int32 BlockTiles = 0, BlockCols = 0, BlockRows = 0;
	TArray<int32> BlockRegion;

	/** The region a world tile belongs to: the one it lies in (or whose block it lies in), else the nearest. */
	int32 Owner(FIntPoint WorldTile) const
	{
		if (BlockTiles > 0 && WorldTile.X >= 0 && WorldTile.Y >= 0)
		{
			const int32 BX = WorldTile.X / BlockTiles, BY = WorldTile.Y / BlockTiles;
			if (BX < BlockCols && BY < BlockRows)
			{
				const int32 R = BlockRegion[BY * BlockCols + BX];
				if (R != INDEX_NONE) return R;
			}
		}
		int32 Best = 0, BestD = MAX_int32;
		for (int32 I = 0; I < Regions.Num(); ++I)
		{
			const int32 D = Regions[I].Distance(WorldTile);
			if (D < BestD) { BestD = D; Best = I; }
		}
		return Best;
	}
	int32 Find(const FString& Name) const { return Regions.IndexOfByPredicate([&Name](const FCMRegion& R) { return R.Name == Name; }); }

	/** Reads World.txt and every region; null (with a logged reason) if there is no usable world. */
	static TSharedPtr<FCMWorldData> Load();
};
