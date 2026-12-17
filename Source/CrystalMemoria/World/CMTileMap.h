#pragma once

#include "CoreMinimal.h"

/** One spawn entry from a map file, e.g. "Capling 12 34". */
struct FCMSpawnEntry
{
	FName Type;
	FIntPoint Tile;
	/** v0.7.8: extra turn in degrees, clockwise from above (only the Town Layout Editor sets it). */
	float Turn = 0.f;
	/** v0.8 (Map Painter): optional "r=<tiles>" after the tile: an enemy's wander radius (-1 = its own default). */
	float Wander = -1.f;
};

/**
 * v0.8: one line of a map's [props] section, "Type x0 y0 x1 y1 key=value key="quoted text" ...".
 * Rectangles are inclusive tile corners; the generator names buildings, scenery and sign texts here.
 */
struct FCMPropEntry
{
	FName Type;
	FIntPoint Min, Max;
	TMap<FName, FString> Values;

	FString Get(const TCHAR* Key, const TCHAR* Default = TEXT("")) const
	{
		const FString* V = Values.Find(FName(Key));
		return V ? *V : FString(Default);
	}
	bool Has(const TCHAR* Key) const { return Values.Contains(FName(Key)); }
	bool Contains(FIntPoint T) const { return T.X >= Min.X && T.X <= Max.X && T.Y >= Min.Y && T.Y <= Max.Y; }
	bool Overlaps(const FIntRect& R) const { return Min.X < R.Max.X && Max.X >= R.Min.X && Min.Y < R.Max.Y && Max.Y >= R.Min.Y; }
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
	/** v0.8: [props] lines (buildings, scenery props, sign texts). Older maps have none. */
	TArray<FCMPropEntry> Props;

	/**
	 * v0.8 (Map Painter): [paint <layer>] grids, one character per tile like [height]: '0'..'9' is a
	 * painted density (0 none, 9 lots), '.' leaves the game's own rule. Layers the game reads:
	 * flowers, grass, bushes, ferns, rocks, reeds, lilies (densities) and treekind (1 broadleaf,
	 * 2 pine, '.' mixed as before). Maps without these sections build exactly as before.
	 */
	TMap<FName, TArray<uint8>> Paint;
	static constexpr uint8 PaintDefault = 255;

	/** Painted value of a layer at a tile, or PaintDefault (unpainted, outside the map, or no such layer). */
	uint8 PaintAt(FName Layer, int32 X, int32 Y) const
	{
		if (!InBounds(X, Y)) return PaintDefault;
		const TArray<uint8>* L = Paint.Find(Layer);
		return L ? (*L)[Y * Width + X] : PaintDefault;
	}

	/** First prop of a type whose rectangle contains the tile, if any. */
	const FCMPropEntry* FindPropAt(FName Type, FIntPoint Tile) const
	{
		return Props.FindByPredicate([Type, Tile](const FCMPropEntry& P) { return P.Type == Type && P.Contains(Tile); });
	}

	/** Terrain and height used outside the map, per side (index: 0 north, 1 east, 2 south, 3 west). */
	TCHAR MarginTerrain[4] = { TEXT('R'), TEXT('R'), TEXT('R'), TEXT('R') };
	uint8 MarginHeight[4] = { 6, 6, 6, 6 };

	bool LoadFromFile(const FString& Path, FString& OutError);
	bool LoadFromString(const FString& Text, FString& OutError);

	/**
	 * v0.7.9 (open world): the stitched map of every region. A tile outside this map reads from it
	 * (at this map's tile + OuterShift), so a region sees its neighbors' ground past its own edge.
	 * Null for a map on its own; outside Outer too, the margin below applies as before.
	 */
	const FCMTileMap* Outer = nullptr;
	FIntPoint OuterShift = FIntPoint::ZeroValue;

	bool InBounds(int32 X, int32 Y) const { return X >= 0 && Y >= 0 && X < Width && Y < Height; }
	TCHAR TerrainAt(int32 X, int32 Y) const
	{
		if (InBounds(X, Y)) return Terrain[Y * Width + X];
		if (Outer && Outer->InBounds(X + OuterShift.X, Y + OuterShift.Y)) return Outer->Terrain[(Y + OuterShift.Y) * Outer->Width + X + OuterShift.X];
		return MarginTerrain[MarginSide(X, Y)];
	}
	int32 HeightAt(int32 X, int32 Y) const
	{
		if (InBounds(X, Y)) return Heights[Y * Width + X];
		if (Outer && Outer->InBounds(X + OuterShift.X, Y + OuterShift.Y)) return Outer->Heights[(Y + OuterShift.Y) * Outer->Width + X + OuterShift.X];
		return MarginMountain(X, Y);
	}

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
