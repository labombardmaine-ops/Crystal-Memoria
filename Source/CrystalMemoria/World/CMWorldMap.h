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

	/** The region a world tile belongs to: the one it lies in, else the nearest. */
	int32 Owner(FIntPoint WorldTile) const
	{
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
