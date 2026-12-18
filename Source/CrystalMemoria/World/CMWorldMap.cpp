#include "World/CMWorldMap.h"
#include "CrystalMemoria.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/IConsoleManager.h"

FString FCMWorldLayout::BlockPath(int32 Col, int32 Row)
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("MapData"), TEXT("Blocks"), FString::Printf(TEXT("B_%d_%d.txt"), Col, Row));
}

FName FCMWorldLayout::LevelFor(const FString& Area)
{
	static const IConsoleVariable* OpenWorld = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.OpenWorld"));
	FString Text;
	const bool bBlocks = (!OpenWorld || OpenWorld->GetInt() != 0)
		&& FFileHelper::LoadFileToString(Text, *FCMTileMap::MapDataPath(TEXT("World")))
		&& Text.Contains(TEXT("[grid]"), ESearchCase::IgnoreCase);
	return FName(*(bBlocks ? FString(TEXT("L_Tidewell")) : FString::Printf(TEXT("L_%s"), *Area)));
}

bool FCMWorldLayout::Read(FCMWorldLayout& Out, const TCHAR* Who)
{
	Out = FCMWorldLayout();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FCMTileMap::MapDataPath(TEXT("World"))))
	{
		UE_LOG(LogCrystal, Warning, TEXT("%s: World.txt not found."), Who);
		return false;
	}
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	FString Section;
	TSet<FString> Revealed;
	for (FString L : Lines)
	{
		L.TrimStartAndEndInline();
		if (L.IsEmpty() || L.StartsWith(TEXT("#"))) continue;
		if (L.StartsWith(TEXT("["))) { Section = L.ToLower(); continue; }
		TArray<FString> P;
		L.ParseIntoArrayWS(P);
		if (Section == TEXT("[world]") && P.Num() >= 2)
		{
			Out.WorldSize = FIntPoint(FCString::Atoi(*P[0]), FCString::Atoi(*P[1]));
		}
		else if (Section == TEXT("[grid]") && P.Num() >= 3)
		{
			Out.BlockTiles = FMath::Max(16, FCString::Atoi(*P[0]));
			Out.BlockCols = FMath::Clamp(FCString::Atoi(*P[1]), 1, 64);
			Out.BlockRows = FMath::Clamp(FCString::Atoi(*P[2]), 1, 64);
		}
		else if (Section == TEXT("[revealed]"))
		{
			for (const FString& W : P) { Revealed.Add(W); }
		}
		else if (Section == TEXT("[regions]") && P.Num() >= 5)
		{
			FEntry E;
			E.Name = P[0];
			E.Offset = FIntPoint(FCString::Atoi(*P[1]), FCString::Atoi(*P[2]));
			E.bStartRevealed = P[3] == TEXT("1");
			TArray<FString> Words;
			for (int32 I = 4; I < P.Num(); ++I) { Words.Add(P[I]); }
			E.Label = FString::Join(Words, TEXT(" "));
			FString Err;
			if (!E.Map.LoadFromFile(FCMTileMap::MapDataPath(E.Name), Err))
			{
				UE_LOG(LogCrystal, Warning, TEXT("%s: region %s: %s"), Who, *E.Name, *Err);
				continue;
			}
			Out.Entries.Add(MoveTemp(E));
		}
		else if (Section == TEXT("[carve]") && P.Num() >= 6 && P[4].Len() == 1)
		{
			// "x0 y0 x1 y1 <terrain char> <height>": world tiles, inclusive corners.
			Out.Carves.Add({ FIntPoint(FCString::Atoi(*P[0]), FCString::Atoi(*P[1])), FIntPoint(FCString::Atoi(*P[2]), FCString::Atoi(*P[3])), P[4][0], FCString::Atoi(*P[5]) });
		}
	}
	if (Out.IsBlockWorld())
	{
		// The block files replace any [regions] list.
		Out.Entries.Reset();
		Out.WorldSize = FIntPoint(Out.BlockTiles * Out.BlockCols, Out.BlockTiles * Out.BlockRows);
		for (int32 Row = 0; Row < Out.BlockRows; ++Row)
			for (int32 Col = 0; Col < Out.BlockCols; ++Col)
			{
				const FString Path = BlockPath(Col, Row);
				if (!FPaths::FileExists(Path)) continue; // open sea until painted
				FEntry E;
				FString Err;
				if (!E.Map.LoadFromFile(Path, Err))
				{
					UE_LOG(LogCrystal, Warning, TEXT("%s: block %d,%d: %s"), Who, Col, Row, *Err);
					continue;
				}
				if (E.Map.Width > Out.BlockTiles || E.Map.Height > Out.BlockTiles)
				{
					UE_LOG(LogCrystal, Warning, TEXT("%s: block %d,%d is %dx%d tiles, bigger than a block (%d); the overlap is cut off."), Who, Col, Row, E.Map.Width, E.Map.Height, Out.BlockTiles);
				}
				E.Block = FIntPoint(Col, Row);
				E.Offset = Out.BlockOrigin(Col, Row);
				E.Name = E.Map.Name.IsEmpty() ? FString::Printf(TEXT("B_%d_%d"), Col, Row) : E.Map.Name;
				E.Label = E.Map.Label.IsEmpty() ? E.Name : E.Map.Label;
				if (Out.Entries.ContainsByPredicate([&E](const FEntry& O) { return O.Name == E.Name; }))
				{
					UE_LOG(LogCrystal, Warning, TEXT("%s: block %d,%d is named %s like another block; renamed B_%d_%d."), Who, Col, Row, *E.Name, Col, Row);
					E.Name = FString::Printf(TEXT("B_%d_%d"), Col, Row);
				}
				E.bStartRevealed = Revealed.Contains(E.Name);
				Out.Entries.Add(MoveTemp(E));
			}
	}
	if (Out.Entries.Num() == 0)
	{
		UE_LOG(LogCrystal, Warning, TEXT("%s: World.txt gives no readable region."), Who);
		return false;
	}
	return true;
}

TSharedPtr<FCMWorldData> FCMWorldData::Load()
{
	FCMWorldLayout Layout;
	if (!FCMWorldLayout::Read(Layout, TEXT("World")))
	{
		UE_LOG(LogCrystal, Warning, TEXT("World: no usable world; each area stands alone."));
		return nullptr;
	}
	TSharedPtr<FCMWorldData> D = MakeShared<FCMWorldData>();
	const TArray<FCMWorldLayout::FCarve>& Carves = Layout.Carves;
	for (FCMWorldLayout::FEntry& E : Layout.Entries)
	{
		FCMRegion R;
		R.Name = E.Name;
		R.Label = E.Label;
		R.Offset = E.Offset;
		R.Map = MoveTemp(E.Map);
		// The Town Layout Editor's edits (dev and test builds), before anything is built.
		CMLayout::Apply(R.Map, R.Name, &R.Suggestions, true);
		R.Size = FIntPoint(R.Map.Width, R.Map.Height);
		if (Layout.IsBlockWorld()) { R.Size = R.Size.ComponentMin(FIntPoint(Layout.BlockTiles, Layout.BlockTiles)); }
		D->Regions.Add(MoveTemp(R));
	}
	if (Layout.IsBlockWorld())
	{
		D->BlockTiles = Layout.BlockTiles;
		D->BlockCols = Layout.BlockCols;
		D->BlockRows = Layout.BlockRows;
		D->BlockRegion.Init(INDEX_NONE, D->BlockCols * D->BlockRows);
		for (int32 I = 0; I < Layout.Entries.Num(); ++I)
		{
			// Block (col, row) sits on grid row (Rows - 1 - row) counted from the north, like the tiles.
			const FIntPoint B = Layout.Entries[I].Block;
			D->BlockRegion[(D->BlockRows - 1 - B.Y) * D->BlockCols + B.X] = I;
		}
	}
	// Carves inside a region change that region's own map.
	for (const FCMWorldLayout::FCarve& C : Carves)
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
	const bool bBlocks = D->BlockTiles > 0;
	if (bBlocks) { Min = FIntPoint::ZeroValue; Max = FIntPoint(D->BlockTiles * D->BlockCols, D->BlockTiles * D->BlockRows); }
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
			if (bBlocks)
			{
				// v0.8: blocks not painted yet, and everything past the grid, are open sea.
				const bool bIn = WT.X >= 0 && WT.Y >= 0 && WT.X < Max.X && WT.Y < Max.Y;
				const int32 BR = bIn ? D->BlockRegion[(WT.Y / D->BlockTiles) * D->BlockCols + WT.X / D->BlockTiles] : INDEX_NONE;
				if (BR == INDEX_NONE || !D->Regions[BR].Contains(WT))
				{
					S.Terrain[Y * S.Width + X] = TEXT('W');
					S.Heights[Y * S.Width + X] = 0;
					continue;
				}
			}
			const FCMRegion& R = D->Regions[D->Owner(WT)];
			S.Terrain[Y * S.Width + X] = R.Map.TerrainAt(WT.X - R.Offset.X, WT.Y - R.Offset.Y);
			S.Heights[Y * S.Width + X] = (uint8)FMath::Clamp(R.Map.HeightAt(WT.X - R.Offset.X, WT.Y - R.Offset.Y), 0, 255);
		}
	// Carves between regions.
	for (const FCMWorldLayout::FCarve& C : Carves)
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
	UE_LOG(LogCrystal, Log, TEXT("World: %d regions on one grid (%d x %d tiles stitched, %d carves%s)"), D->Regions.Num(), S.Width, S.Height, Carves.Num(),
		bBlocks ? *FString::Printf(TEXT(", %d x %d blocks of %d tiles"), D->BlockCols, D->BlockRows, D->BlockTiles) : TEXT(""));
	return D;
}
