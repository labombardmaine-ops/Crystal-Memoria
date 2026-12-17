#pragma once

#include "CoreMinimal.h"

/** One spawn entry from a map file, e.g. "Capling 12 34". */
struct FCMSpawnEntry
{
	FName Type;
	FIntPoint Tile;
	/** v0.7.8: extra turn in degrees, clockwise from above (only the Town Layout Editor sets it). */
	float Turn = 0.f;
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
	 * Height of a margin tile past the map edge. v0.7.1 raised rock margins into mountains up to 60
	 * levels (30 m) high; v0.8.0 (Matt) takes them out, since the rest of the world will be built
	 * out there. A rock margin (except the south one, on the camera's side) now stands only a low
	 * ledge, 3 levels (1.5 m) above the map tile next to it, so the hero still can't walk off the
	 * map; everything else keeps the height the map file gives it.
	 */
	int32 MarginMountain(int32 X, int32 Y) const
	{
		const int32 Side = MarginSide(X, Y);
		const int32 Base = MarginHeight[Side];
		if (MarginTerrain[Side] != TEXT('R') || Side == 2 || Y >= Height) return Base;
		const int32 EX = FMath::Clamp(X, 0, Width - 1), EY = FMath::Clamp(Y, 0, Height - 1); // the nearest map tile
		const int32 Edge = Heights.IsValidIndex(EY * Width + EX) ? Heights[EY * Width + EX] : 0;
		return FMath::Max(Base, Edge + 3);
	}

	/** Which side's margin an out-of-bounds tile belongs to (north/south win at corners). */
	int32 MarginSide(int32 X, int32 Y) const { return Y < 0 ? 0 : Y >= Height ? 2 : X >= Width ? 1 : 3; }

	/** First spawn entry with this type, if any. */
	const FCMSpawnEntry* FindSpawn(FName Type) const { return Spawns.FindByPredicate([Type](const FCMSpawnEntry& E) { return E.Type == Type; }); }

	/** Absolute path of a map data file by name, e.g. "Meadow". */
	static FString MapDataPath(const FString& Name);
};
