#pragma once

#include "CoreMinimal.h"

/** One spawn entry from a map file, e.g. "Capling 12 34". */
struct FCMSpawnEntry
{
	FName Type;
	FIntPoint Tile;
};

/**
 * A tile map loaded from Content/MapData/<Name>.txt.
 * Tile (X, Y): X = column (world +X, screen right), Y = row (world +Y, screen down).
 */
struct CRYSTALMEMORIA_API FCMTileMap
{
	int32 Width = 0;
	int32 Height = 0;
	TArray<TCHAR> Terrain;
	TArray<uint8> Heights;
	TArray<FCMSpawnEntry> Spawns;
	TMap<TCHAR, FName> Exits;

	bool LoadFromFile(const FString& Path, FString& OutError);
	bool LoadFromString(const FString& Text, FString& OutError);

	bool InBounds(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < Width && Y < Height; }
	TCHAR TerrainAt(int32 X, int32 Y) const { return InBounds(X, Y) ? Terrain[Y * Width + X] : TEXT('R'); }
	int32 HeightAt(int32 X, int32 Y) const { return InBounds(X, Y) ? Heights[Y * Width + X] : 6; }

	/** Absolute path of a map data file by name, e.g. "Meadow". */
	static FString MapDataPath(const FString& Name);
};
