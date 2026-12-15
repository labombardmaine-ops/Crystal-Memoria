#include "World/CMWorldMap.h"
#include "CrystalMemoria.h"
#include "Misc/FileHelper.h"

TSharedPtr<FCMWorldData> FCMWorldData::Load()
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FCMTileMap::MapDataPath(TEXT("World"))))
	{
		UE_LOG(LogCrystal, Warning, TEXT("World: World.txt not found; each area stands alone."));
		return nullptr;
	}
	TSharedPtr<FCMWorldData> D = MakeShared<FCMWorldData>();
	struct FCarve { FIntPoint Min, Max; TCHAR Terrain; int32 Height; };
	TArray<FCarve> Carves;
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	FString Section;
	for (FString L : Lines)
	{
		L.TrimStartAndEndInline();
		if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
		if (L.StartsWith(TEXT("["))) { Section = L.ToLower(); continue; }
		TArray<FString> P;
		L.ParseIntoArrayWS(P);
		if (Section == TEXT("[regions]") && P.Num() >= 5)
		{
			FCMRegion R;
			R.Name = P[0];
			R.Offset = FIntPoint(FCString::Atoi(*P[1]), FCString::Atoi(*P[2]));
			TArray<FString> Words;
			for (int32 I = 4; I < P.Num(); ++I) { Words.Add(P[I]); }
			R.Label = FString::Join(Words, TEXT(" "));
			FString Err;
			if (!R.Map.LoadFromFile(FCMTileMap::MapDataPath(R.Name), Err))
			{
				UE_LOG(LogCrystal, Warning, TEXT("World: region %s: %s"), *R.Name, *Err);
				continue;
			}
			// The Town Layout Editor's edits (dev and test builds), before anything is built.
			CMLayout::Apply(R.Map, R.Name, &R.Suggestions, true);
			R.Size = FIntPoint(R.Map.Width, R.Map.Height);
			D->Regions.Add(MoveTemp(R));
		}
		else if (Section == TEXT("[carve]") && P.Num() >= 6 && P[4].Len() == 1)
		{
			// "x0 y0 x1 y1 <terrain char> <height>": world tiles, inclusive corners.
			Carves.Add({ FIntPoint(FCString::Atoi(*P[0]), FCString::Atoi(*P[1])), FIntPoint(FCString::Atoi(*P[2]), FCString::Atoi(*P[3])), P[4][0], FCString::Atoi(*P[5]) });
		}
	}
	if (D->Regions.Num() == 0)
	{
		UE_LOG(LogCrystal, Warning, TEXT("World: World.txt lists no readable region; each area stands alone."));
		return nullptr;
	}
	// Carves inside a region change that region's own map.
	for (const FCarve& C : Carves)
	{
		for (FCMRegion& R : D->Regions)
		{
			for (int32 Y = C.Min.Y; Y <= C.Max.Y; ++Y)
				for (int32 X = C.Min.X; X <= C.Max.X; ++X)
				{
					if (!R.Contains(FIntPoint(X, Y))) continue;
					const int32 K = (Y - R.Offset.Y) * R.Map.Width + (X - R.Offset.X);
					R.Map.Terrain[K] = C.Terrain;
					R.Map.Heights[K] = (uint8)FMath::Clamp(C.Height, 0, 255);
				}
		}
	}
	// The stitched grid: every region plus a wide band around them all.
	constexpr int32 Band = 40;
	FIntPoint Min(MAX_int32, MAX_int32), Max(MIN_int32, MIN_int32);
	for (const FCMRegion& R : D->Regions)
	{
		Min = Min.ComponentMin(R.Offset);
		Max = Max.ComponentMax(R.Offset + R.Size);
	}
	D->StitchOrigin = Min - FIntPoint(Band, Band);
	FCMTileMap& S = D->Stitched;
	S.Width = Max.X - Min.X + 2 * Band;
	S.Height = Max.Y - Min.Y + 2 * Band;
	S.Terrain.SetNumUninitialized(S.Width * S.Height);
	S.Heights.SetNumUninitialized(S.Width * S.Height);
	for (int32 Y = 0; Y < S.Height; ++Y)
		for (int32 X = 0; X < S.Width; ++X)
		{
			const FIntPoint WT = D->StitchOrigin + FIntPoint(X, Y);
			const FCMRegion& R = D->Regions[D->Owner(WT)];
			S.Terrain[Y * S.Width + X] = R.Map.TerrainAt(WT.X - R.Offset.X, WT.Y - R.Offset.Y);
			S.Heights[Y * S.Width + X] = (uint8)FMath::Clamp(R.Map.HeightAt(WT.X - R.Offset.X, WT.Y - R.Offset.Y), 0, 255);
		}
	// Carves between regions.
	for (const FCarve& C : Carves)
	{
		for (int32 Y = C.Min.Y; Y <= C.Max.Y; ++Y)
			for (int32 X = C.Min.X; X <= C.Max.X; ++X)
			{
				const FIntPoint T = FIntPoint(X, Y) - D->StitchOrigin;
				if (!S.InBounds(T.X, T.Y)) continue;
				S.Terrain[T.Y * S.Width + T.X] = C.Terrain;
				S.Heights[T.Y * S.Width + T.X] = (uint8)FMath::Clamp(C.Height, 0, 255);
			}
	}
	// From here on each region reads the stitched grid past its own edge. (D is on the heap and the
	// arrays are no longer resized, so the pointers stay good for as long as D lives.)
	for (FCMRegion& R : D->Regions)
	{
		R.Map.Outer = &D->Stitched;
		R.Map.OuterShift = R.Offset - D->StitchOrigin;
	}
	UE_LOG(LogCrystal, Log, TEXT("World: %d regions on one grid (%d x %d tiles stitched, %d carves)"), D->Regions.Num(), S.Width, S.Height, Carves.Num());
	return D;
}
