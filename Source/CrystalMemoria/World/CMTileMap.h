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

	/** Terrain and height used outside the map, per side (index: 0 north, 1 east, 2 south, 3 west). */
	TCHAR MarginTerrain[4] = { TEXT('R'), TEXT('R'), TEXT('R'), TEXT('R') };
	uint8 MarginHeight[4] = { 6, 6, 6, 6 };

	bool LoadFromFile(const FString& Path, FString& OutError);
	bool LoadFromString(const FString& Text, FString& OutError);

	bool InBounds(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < Width && Y < Height; }
	TCHAR TerrainAt(int32 X, int32 Y) const { return InBounds(X, Y) ? Terrain[Y * Width + X] : MarginTerrain[MarginSide(X, Y)]; }
	int32 HeightAt(int32 X, int32 Y) const { return InBounds(X, Y) ? Heights[Y * Width + X] : MarginHeight[MarginSide(X, Y)]; }

	/** Which side's margin an out-of-bounds tile belongs to (north/south win at corners). */
	int32 MarginSide(int32 X, int32 Y) const { return Y < 0 ? 0 : Y >= Height ? 2 : X >= Width ? 1 : 3; }

	/** First spawn entry with this type, if any. */
	const FCMSpawnEntry* FindSpawn(FName Type) const { return Spawns.FindByPredicate([Type](const FCMSpawnEntry& E) { return E.Type == Type; }); }

	/** Absolute path of a map data file by name, e.g. "Meadow". */
	static FString MapDataPath(const FString& Name);
};
