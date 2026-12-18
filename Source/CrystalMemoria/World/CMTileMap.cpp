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
	TMap<FName, TArray<FString>> PaintRows;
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
		else if (Section.StartsWith(TEXT("paint ")))
		{
			// v0.8 (Map Painter): "[paint flowers]" then one row of '0'..'9' / '.' per map row.
			PaintRows.FindOrAdd(FName(*Section.Mid(6).TrimStartAndEnd())).Add(Line.TrimStart());
		}
		else if (Section == TEXT("spawns"))
		{
			TArray<FString> Parts;
			Line.ParseIntoArrayWS(Parts);
			if (Parts.Num() >= 3)
			{
				FCMSpawnEntry& E = Spawns.Add_GetRef({ FName(*Parts[0]), FIntPoint(FCString::Atoi(*Parts[1]), FCString::Atoi(*Parts[2])) });
				for (int32 I = 3; I < Parts.Num(); ++I)
				{
					if (Parts[I].StartsWith(TEXT("r="))) { E.Wander = FCString::Atof(*Parts[I].Mid(2)); }
				}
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
		else if (Section == TEXT("props"))
		{
			// Tokens split on spaces, except inside double quotes: Type x0 y0 x1 y1 key=value key="a b".
			TArray<FString> Tok;
			FString Cur;
			bool bQuote = false, bAny = false;
			for (const TCHAR Ch : Line)
			{
				if (Ch == TEXT('"')) { bQuote = !bQuote; bAny = true; continue; }
				if (!bQuote && FChar::IsWhitespace(Ch))
				{
					if (bAny) { Tok.Add(Cur); Cur.Reset(); bAny = false; }
					continue;
				}
				Cur.AppendChar(Ch);
				bAny = true;
			}
			if (bAny) { Tok.Add(Cur); }
			if (Tok.Num() >= 5)
			{
				FCMPropEntry P;
				P.Type = FName(*Tok[0]);
				P.Min = FIntPoint(FCString::Atoi(*Tok[1]), FCString::Atoi(*Tok[2]));
				P.Max = FIntPoint(FCString::Atoi(*Tok[3]), FCString::Atoi(*Tok[4]));
				for (int32 I = 5; I < Tok.Num(); ++I)
				{
					FString K, V;
					if (Tok[I].Split(TEXT("="), &K, &V)) { P.Values.Add(FName(*K), V); }
				}
				Props.Add(MoveTemp(P));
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
	for (const TPair<FName, TArray<FString>>& L : PaintRows)
	{
		TArray<uint8>& Grid = Paint.Add(L.Key);
		Grid.Init(PaintDefault, Width * Height);
		for (int32 Y = 0; Y < Height && Y < L.Value.Num(); ++Y)
		{
			const FString& Row = L.Value[Y];
			for (int32 X = 0; X < Width && X < Row.Len(); ++X)
			{
				const TCHAR C = Row[X];
				if (C >= TEXT('0') && C <= TEXT('9')) { Grid[Y * Width + X] = (uint8)(C - TEXT('0')); }
			}
		}
	}
	return true;
}
