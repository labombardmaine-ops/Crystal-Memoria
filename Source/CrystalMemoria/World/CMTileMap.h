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
	int32 HeightAt(int32 X, int32 Y) const { return InBounds(X, Y) ? Heights[Y * Width + X] : MarginMountain(X, Y); }

	/**
	 * v0.7.1: rock margins (except the south one, on the camera's side) rise into tall mountains
	 * past the map edge, so even the closest camera never sees over them.
	 */
	int32 MarginMountain(int32 X, int32 Y) const
	{
		const int32 Side = MarginSide(X, Y);
		const int32 Base = MarginHeight[Side];
		if (MarginTerrain[Side] != TEXT('R') || Side == 2) return Base;
		const int32 D = FMath::Max(FMath::Max(-X, X - Width + 1), FMath::Max(-Y, Y - Height + 1)); // tiles outside
		if (Y >= Height) return Base; // the south-east / south-west corners stay low too
		// Ridges along the edge: a smooth bumpy profile, so the skyline isn't a flat wall.
		const float U = (Side == 0 ? X : Y) * 0.21f;
		const float Ridge = 0.5f + 0.3f * FMath::Sin(U) + 0.2f * FMath::Sin(U * 2.3f + 1.7f);
		const int32 Rise = FMath::Min(D, 9) * 4 + FMath::RoundToInt(Ridge * FMath::Min(D, 9) * 2.f);
		return FMath::Min(Base + Rise, 60);
	}

	/** Which side's margin an out-of-bounds tile belongs to (north/south win at corners). */
	int32 MarginSide(int32 X, int32 Y) const { return Y < 0 ? 0 : Y >= Height ? 2 : X >= Width ? 1 : 3; }

	/** First spawn entry with this type, if any. */
	const FCMSpawnEntry* FindSpawn(FName Type) const { return Spawns.FindByPredicate([Type](const FCMSpawnEntry& E) { return E.Type == Type; }); }

	/** Absolute path of a map data file by name, e.g. "Meadow". */
	static FString MapDataPath(const FString& Name);
};
