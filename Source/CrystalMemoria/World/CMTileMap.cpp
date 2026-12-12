#include "World/CMTileMap.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

FString FCMTileMap::MapDataPath(const FString& Name)
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("MapData"), Name + TEXT(".txt"));
}

bool FCMTileMap::LoadFromFile(const FString& Path, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		OutError = FString::Printf(TEXT("Could not read map file %s"), *Path);
		return false;
	}
	return LoadFromString(Text, OutError);
}

bool FCMTileMap::LoadFromString(const FString& Text, FString& OutError)
{
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, false);

	FString Section;
	TArray<FString> TerrainRows, HeightRows;
	for (FString Line : Lines)
	{
		Line.TrimEndInline();
		if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
		if (Line.StartsWith(TEXT("[")))
		{
			Section = Line.Mid(1, Line.Len() - 2).ToLower();
			continue;
		}
		if (Section == TEXT("size"))
		{
			TArray<FString> Parts;
			Line.ParseIntoArrayWS(Parts);
			if (Parts.Num() >= 2)
			{
				Width = FCString::Atoi(*Parts[0]);
				Height = FCString::Atoi(*Parts[1]);
			}
		}
		else if (Section == TEXT("terrain")) { TerrainRows.Add(Line); }
		else if (Section == TEXT("height")) { HeightRows.Add(Line); }
		else if (Section == TEXT("spawns"))
		{
			TArray<FString> Parts;
			Line.ParseIntoArrayWS(Parts);
			if (Parts.Num() >= 3)
			{
				Spawns.Add({ FName(*Parts[0]), FIntPoint(FCString::Atoi(*Parts[1]), FCString::Atoi(*Parts[2])) });
			}
		}
		else if (Section == TEXT("margin"))
		{
			// "<side N|E|S|W> <terrain char> <height>", e.g. "S W 0" for open sea south of the map.
			TArray<FString> Parts;
			Line.ParseIntoArrayWS(Parts);
			if (Parts.Num() >= 3 && Parts[0].Len() == 1 && Parts[1].Len() == 1)
			{
				int32 Side = INDEX_NONE;
				FString("NESW").FindChar(FChar::ToUpper(Parts[0][0]), Side);
				if (Side != INDEX_NONE)
				{
					MarginTerrain[Side] = Parts[1][0];
					MarginHeight[Side] = (uint8)FMath::Clamp(FCString::Atoi(*Parts[2]), 0, 9);
				}
			}
		}
		else if (Section == TEXT("exits"))
		{
			TArray<FString> Parts;
			Line.ParseIntoArrayWS(Parts);
			if (Parts.Num() >= 2 && Parts[0].Len() == 1)
			{
				Exits.Add(Parts[0][0], FName(*Parts[1]));
			}
		}
	}

	if (Width <= 0 || Height <= 0 || TerrainRows.Num() != Height)
	{
		OutError = FString::Printf(TEXT("Map size %dx%d does not match %d terrain rows"), Width, Height, TerrainRows.Num());
		return false;
	}

	Terrain.SetNum(Width * Height);
	Heights.SetNumZeroed(Width * Height);
	for (int32 Y = 0; Y < Height; ++Y)
	{
		for (int32 X = 0; X < Width; ++X)
		{
			Terrain[Y * Width + X] = X < TerrainRows[Y].Len() ? TerrainRows[Y][X] : TEXT('R');
			if (HeightRows.IsValidIndex(Y) && X < HeightRows[Y].Len())
			{
				const TCHAR C = HeightRows[Y][X];
				Heights[Y * Width + X] = (C >= TEXT('0') && C <= TEXT('9')) ? (uint8)(C - TEXT('0')) : 0;
			}
		}
	}
	return true;
}
