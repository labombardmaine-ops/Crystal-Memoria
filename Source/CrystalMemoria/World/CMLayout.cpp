#include "World/CMLayout.h"
#include "World/CMTileMap.h"
#include "CrystalMemoria.h"
#include "Components/TextRenderComponent.h"
#include "DrawDebugHelpers.h"
#include "Dom/JsonObject.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

static TAutoConsoleVariable<FString> CVarLayoutDir(
	TEXT("cm.Layout.ExchangeDir"), TEXT("F:/Crystal Memoria Claude/layout"),
	TEXT("Folder the Town Layout Editor writes <Region>.cmlayout.json to (dev and test builds; empty = off)."));
static TAutoConsoleVariable<int32> CVarLayoutBoxes(
	TEXT("cm.Layout.ShowSuggestions"), 1, TEXT("Draw the layout editor's suggestion boxes (0 hides them)."));

namespace
{
	TArray<FString> GReport;

	// Tiles that belong to an object and move with it; everything else is ground.
	bool IsStructure(TCHAR C) { return C == 'H' || C == 'M' || C == 'Q' || C == 'Z'; }
	bool IsGround(TCHAR C) { return C == 'G' || C == 'g' || C == 'T' || C == 'S' || C == 'D' || C == 'P' || C == 'V'; }

	/** A map object found by a change's ref: a spawn line or a props line. */
	struct FObj { bool bProp = false; int32 Index = INDEX_NONE; };

	FIntPoint ToTile(const TArray<TSharedPtr<FJsonValue>>& A) { return A.Num() >= 2 ? FIntPoint(FMath::FloorToInt(A[0]->AsNumber()), FMath::FloorToInt(A[1]->AsNumber())) : FIntPoint(-1, -1); }

	/** Clockwise quarter turns (seen from above: x east, y south) of an offset inside a W x H rect. */
	FIntPoint TurnInRect(FIntPoint D, int32 W, int32 H, int32 Q)
	{
		switch (Q & 3)
		{
		case 1: return FIntPoint(H - 1 - D.Y, D.X);
		case 2: return FIntPoint(W - 1 - D.X, H - 1 - D.Y);
		case 3: return FIntPoint(D.Y, W - 1 - D.X);
		default: return D;
		}
	}

	FLinearColor ParseColor(FString S)
	{
		S.RemoveFromStart(TEXT("#"));
		if (S.Len() == 6 || S.Len() == 8) { return FLinearColor(FColor::FromHex(S)); }
		return FLinearColor(1.f, 0.8f, 0.2f);
	}
}

FString CMLayout::ExchangeDir() { return CVarLayoutDir.GetValueOnGameThread(); }
const TArray<FString>& CMLayout::LastReport() { return GReport; }

FString CMLayout::Fingerprint(const FString& FileText)
{
	FTCHARToUTF8 Utf8(*FileText.Replace(TEXT("\r"), TEXT("")));
	uint32 H = 2166136261u;
	for (int32 I = 0; I < Utf8.Length(); ++I) { H ^= (uint8)Utf8.Get()[I]; H *= 16777619u; }
	return FString::Printf(TEXT("%08x"), H);
}

bool CMLayout::Apply(FCMTileMap& Map, const FString& Region, TArray<FSuggestion>* OutSuggestions, bool bLog)
{
#if UE_BUILD_SHIPPING
	return false;
#else
	auto Log = [bLog](const FString& Line)
	{
		if (!bLog) return;
		UE_LOG(LogCrystal, Log, TEXT("Layout: %s"), *Line);
		GReport.Add(Line);
	};
	if (bLog) { GReport.Reset(); }
	const FString Dir = ExchangeDir();
	if (Dir.IsEmpty()) return false;
	const FString Path = FPaths::Combine(Dir, Region + TEXT(".cmlayout.json"));
	FString Json;
	if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Json, *Path)) return false;
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		Log(FString::Printf(TEXT("%s is not valid JSON, nothing applied"), *Path));
		return false;
	}
	if (Root->GetStringField(TEXT("format")) != TEXT("cm-layout") || Root->GetIntegerField(TEXT("version")) != 1)
	{
		Log(FString::Printf(TEXT("%s is not cm-layout v1, nothing applied"), *Path));
		return false;
	}
	Log(FString::Printf(TEXT("%s (saved %s by %s)"), *Path, *Root->GetStringField(TEXT("savedAt")), *Root->GetStringField(TEXT("tool"))));

	// The map file it was made against.
	if (const TSharedPtr<FJsonObject>* Base; Root->TryGetObjectField(TEXT("baseMap"), Base))
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *FCMTileMap::MapDataPath(Region));
		const FString Want = (*Base)->GetStringField(TEXT("fingerprint")).ToLower().Replace(TEXT("0x"), TEXT(""));
		const FString Have = Fingerprint(Text);
		if (!Want.IsEmpty() && Want != Have)
		{
			if (bLog) { UE_LOG(LogCrystal, Warning, TEXT("Layout: made against a different %s.txt (fingerprint %s, the file is %s); applying anyway"), *Region, *Want, *Have); }
			GReport.Add(FString::Printf(TEXT("WARNING: map file changed since the layout was made (%s vs %s)"), *Want, *Have));
		}
	}

	// Every ref is looked up by its ORIGINAL position, so keep the lines as the map file had them.
	const TArray<FCMSpawnEntry> Spawns0 = Map.Spawns;
	const TArray<FCMPropEntry> Props0 = Map.Props;
	TSet<int32> UsedSpawns, UsedProps, DeadSpawns, DeadProps;
	auto Find = [&](const TSharedPtr<FJsonObject>& Ref, FObj& Out) -> bool
	{
		const FString Section = Ref->GetStringField(TEXT("section"));
		const FName Type(*Ref->GetStringField(TEXT("type")));
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (Section == TEXT("spawns") && Ref->TryGetArrayField(TEXT("tile"), A))
		{
			const FIntPoint T = ToTile(*A);
			for (int32 I = 0; I < Spawns0.Num(); ++I)
			{
				if (Spawns0[I].Type == Type && Spawns0[I].Tile == T && !UsedSpawns.Contains(I)) { UsedSpawns.Add(I); Out = { false, I }; return true; }
			}
		}
		else if (Section == TEXT("props") && Ref->TryGetArrayField(TEXT("rect"), A) && A->Num() >= 4)
		{
			const FIntPoint Mn((*A)[0]->AsNumber(), (*A)[1]->AsNumber()), Mx((*A)[2]->AsNumber(), (*A)[3]->AsNumber());
			for (int32 I = 0; I < Props0.Num(); ++I)
			{
				if (Props0[I].Type == Type && Props0[I].Min == Mn && Props0[I].Max == Mx && !UsedProps.Contains(I)) { UsedProps.Add(I); Out = { true, I }; return true; }
			}
		}
		return false;
	};
	auto Describe = [](const TSharedPtr<FJsonObject>& Ref)
	{
		FString S = Ref->GetStringField(TEXT("type"));
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (Ref->TryGetArrayField(TEXT("rect"), A) || Ref->TryGetArrayField(TEXT("tile"), A)) { for (const TSharedPtr<FJsonValue>& V : *A) { S += FString::Printf(TEXT(" %g"), V->AsNumber()); } }
		return S;
	};

	// Footprint tiles: the old one is filled with the ground round it, the new one stamped.
	auto Idx = [&Map](FIntPoint T) { return T.Y * Map.Width + T.X; };
	auto Refill = [&](const TArray<FIntPoint>& Tiles)
	{
		TSet<FIntPoint> Hole(Tiles);
		for (int32 Pass = 0; Pass < 64 && Hole.Num(); ++Pass)
		{
			TArray<TPair<FIntPoint, TPair<TCHAR, uint8>>> Fill;
			for (const FIntPoint& T : Hole)
			{
				TMap<TCHAR, int32> Count; TMap<uint8, int32> HCount;
				for (const FIntPoint& D : { FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1), FIntPoint(1, 1), FIntPoint(-1, -1), FIntPoint(1, -1), FIntPoint(-1, 1) })
				{
					const FIntPoint N = T + D;
					if (!Map.InBounds(N.X, N.Y) || Hole.Contains(N)) continue;
					const TCHAR C = Map.Terrain[Idx(N)];
					if (!IsGround(C)) continue;
					Count.FindOrAdd(C) += (D.X == 0 || D.Y == 0) ? 2 : 1; // edge neighbours count double
					HCount.FindOrAdd(Map.Heights[Idx(N)]) += 1;
				}
				if (Count.Num() == 0) continue;
				TCHAR Best = 'G'; int32 BestN = -1;
				for (const TPair<TCHAR, int32>& P : Count) { if (P.Value > BestN) { Best = P.Key; BestN = P.Value; } }
				uint8 BestH = Map.Heights[Idx(T)]; int32 BestHN = -1;
				for (const TPair<uint8, int32>& P : HCount) { if (P.Value > BestHN) { BestH = P.Key; BestHN = P.Value; } }
				Fill.Add(TPair<FIntPoint, TPair<TCHAR, uint8>>(T, TPair<TCHAR, uint8>(Best, BestH)));
			}
			if (Fill.Num() == 0) break;
			for (const auto& F : Fill) { Map.Terrain[Idx(F.Key)] = F.Value.Key; Map.Heights[Idx(F.Key)] = F.Value.Value; Hole.Remove(F.Key); }
		}
		for (const FIntPoint& T : Hole) { Map.Terrain[Idx(T)] = 'G'; } // shut in by other objects
	};

	int32 Applied = 0, Skipped = 0;
	const TArray<TSharedPtr<FJsonValue>>* Changes = nullptr;
	if (Root->TryGetArrayField(TEXT("changes"), Changes))
	{
		for (const TSharedPtr<FJsonValue>& CV : *Changes)
		{
			const TSharedPtr<FJsonObject> C = CV->AsObject();
			if (!C.IsValid()) continue;
			const FString Op = C->GetStringField(TEXT("op"));
			const TSharedPtr<FJsonObject>* RefP = nullptr;
			if (!C->TryGetObjectField(TEXT("ref"), RefP)) { ++Skipped; Log(TEXT("skipped a change with no ref")); continue; }
			const FString Name = C->HasField(TEXT("name")) ? C->GetStringField(TEXT("name")) : Describe(*RefP);
			FObj Main;
			if (!Find(*RefP, Main)) { ++Skipped; Log(FString::Printf(TEXT("skipped '%s': %s is not in the map file (any more)"), *Name, *Describe(*RefP))); continue; }
			TArray<FObj> Also;
			if (const TArray<TSharedPtr<FJsonValue>>* AlsoA; C->TryGetArrayField(TEXT("also"), AlsoA))
			{
				for (const TSharedPtr<FJsonValue>& AV : *AlsoA)
				{
					FObj O;
					if (AV->AsObject().IsValid() && Find(AV->AsObject(), O)) { Also.Add(O); }
					else if (AV->AsObject().IsValid()) { Log(FString::Printf(TEXT("  '%s': also-line %s not found, left as is"), *Name, *Describe(AV->AsObject()))); }
				}
			}

			// The old place: a rect for props, one tile for spawns.
			const FIntPoint OldMin = Main.bProp ? Props0[Main.Index].Min : Spawns0[Main.Index].Tile;
			const FIntPoint OldMax = Main.bProp ? Props0[Main.Index].Max : Spawns0[Main.Index].Tile;
			const int32 W0 = OldMax.X - OldMin.X + 1, H0 = OldMax.Y - OldMin.Y + 1;
			// Its footprint tiles (structure terrain inside the rect) and the spawns standing inside a building.
			TArray<TPair<FIntPoint, TCHAR>> Foot;
			TArray<int32> Inside;
			if (Main.bProp)
			{
				for (int32 Y = OldMin.Y; Y <= OldMax.Y; ++Y)
					for (int32 X = OldMin.X; X <= OldMax.X; ++X)
					{
						if (Map.InBounds(X, Y) && IsStructure(Map.Terrain[Idx({ X, Y })])) { Foot.Add({ FIntPoint(X, Y) - OldMin, Map.Terrain[Idx({ X, Y })] }); }
					}
				for (int32 I = 0; I < Spawns0.Num(); ++I)
				{
					const FIntPoint T = Spawns0[I].Tile;
					if (!UsedSpawns.Contains(I) && T.X >= OldMin.X && T.X <= OldMax.X && T.Y >= OldMin.Y && T.Y <= OldMax.Y && !Foot.IsEmpty()) { Inside.Add(I); }
				}
			}
			TArray<FIntPoint> OldTiles;
			for (const auto& F : Foot) { OldTiles.Add(F.Key + OldMin); }

			if (Op == TEXT("delete"))
			{
				(Main.bProp ? DeadProps : DeadSpawns).Add(Main.Index);
				for (const FObj& O : Also) { (O.bProp ? DeadProps : DeadSpawns).Add(O.Index); }
				// Whoever stood inside goes too, except the places the game needs (a new game's start).
				for (int32 I : Inside)
				{
					const FString T = Spawns0[I].Type.ToString();
					if (T == TEXT("Start") || T.StartsWith(TEXT("Entry_")) || T == TEXT("Tunnel")) continue;
					DeadSpawns.Add(I); UsedSpawns.Add(I);
				}
				Refill(OldTiles);
				++Applied;
				Log(FString::Printf(TEXT("deleted '%s' (%s)%s"), *Name, *Describe(*RefP), Inside.Num() ? *FString::Printf(TEXT(", with %d inside"), Inside.Num()) : TEXT("")));
				continue;
			}
			if (Op != TEXT("move")) { ++Skipped; Log(FString::Printf(TEXT("skipped '%s': unknown op '%s'"), *Name, *Op)); continue; }
			const TSharedPtr<FJsonObject>* ToP = nullptr;
			if (!C->TryGetObjectField(TEXT("to"), ToP)) { ++Skipped; Log(FString::Printf(TEXT("skipped '%s': a move with no 'to'"), *Name)); continue; }
			const float Turn = (*ToP)->HasField(TEXT("turn")) ? (float)(*ToP)->GetNumberField(TEXT("turn")) : 0.f;
			FIntPoint NewMin = OldMin, NewMax = OldMax;
			const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
			if ((*ToP)->TryGetArrayField(TEXT("rect"), A) && A->Num() >= 4) { NewMin = FIntPoint((*A)[0]->AsNumber(), (*A)[1]->AsNumber()); NewMax = FIntPoint((*A)[2]->AsNumber(), (*A)[3]->AsNumber()); }
			else if ((*ToP)->TryGetArrayField(TEXT("tile"), A)) { NewMin = ToTile(*A); NewMax = NewMin + (OldMax - OldMin); }
			else { ++Skipped; Log(FString::Printf(TEXT("skipped '%s': 'to' has no tile or rect"), *Name)); continue; }
			if (!Map.InBounds(NewMin.X, NewMin.Y) || !Map.InBounds(NewMax.X, NewMax.Y)) { ++Skipped; Log(FString::Printf(TEXT("skipped '%s': the new place is off the map"), *Name)); continue; }

			// Rect objects turn in quarter turns about the rect; spawns keep a free turn of their own.
			const int32 Q = Main.bProp ? (FMath::RoundToInt(Turn / 90.f) % 4 + 4) % 4 : 0;
			auto Place = [&](FIntPoint T) -> FIntPoint { return NewMin + TurnInRect(T - OldMin, W0, H0, Q); };
			if (Main.bProp)
			{
				FCMPropEntry& P = Map.Props[Main.Index];
				P.Min = NewMin; P.Max = NewMax;
				if (Q) { P.Values.Add(TEXT("turn"), FString::FromInt(Q * 90)); }
			}
			else
			{
				FCMSpawnEntry& S = Map.Spawns[Main.Index];
				S.Tile = NewMin;
				S.Turn = Turn;
			}
			// The lines that go along keep their place relative to the object.
			auto MoveAlong = [&](const FObj& O)
			{
				if (O.bProp)
				{
					FCMPropEntry& P = Map.Props[O.Index];
					const FIntPoint A2 = Main.bProp ? Place(Props0[O.Index].Min) : Props0[O.Index].Min + (NewMin - OldMin);
					const FIntPoint B2 = Main.bProp ? Place(Props0[O.Index].Max) : Props0[O.Index].Max + (NewMin - OldMin);
					P.Min = FIntPoint(FMath::Min(A2.X, B2.X), FMath::Min(A2.Y, B2.Y)); P.Max = FIntPoint(FMath::Max(A2.X, B2.X), FMath::Max(A2.Y, B2.Y));
					if (!Main.bProp && Turn != 0.f && P.Type == TEXT("SignText"))
					{
						// A sign's text line carries the sign's own facing.
						P.Values.Add(TEXT("yaw"), FString::SanitizeFloat(FCString::Atof(*P.Get(TEXT("yaw"), TEXT("0"))) + Turn));
					}
				}
				else
				{
					Map.Spawns[O.Index].Tile = Main.bProp ? Place(Spawns0[O.Index].Tile) : Spawns0[O.Index].Tile + (NewMin - OldMin);
					if (!Main.bProp) { Map.Spawns[O.Index].Turn = Turn; }
				}
			};
			for (const FObj& O : Also) { MoveAlong(O); }
			for (int32 I : Inside) { MoveAlong({ false, I }); UsedSpawns.Add(I); }
			// Terrain: lift the footprint out, then set it down at the new place, level.
			if (Foot.Num())
			{
				TArray<FIntPoint> NewTiles;
				for (const auto& F : Foot) { NewTiles.Add(Place(F.Key + OldMin)); }
				TMap<uint8, int32> HCount;
				for (const FIntPoint& T : NewTiles) { if (!OldTiles.Contains(T)) { HCount.FindOrAdd(Map.Heights[Idx(T)]) += 1; } }
				uint8 Level = Map.Heights[Idx(OldTiles[0])]; int32 BestN = -1;
				for (const TPair<uint8, int32>& P : HCount) { if (P.Value > BestN) { Level = P.Key; BestN = P.Value; } }
				TArray<FIntPoint> Freed;
				for (const FIntPoint& T : OldTiles) { if (!NewTiles.Contains(T)) { Freed.Add(T); } }
				Refill(Freed);
				for (int32 K = 0; K < Foot.Num(); ++K) { Map.Terrain[Idx(NewTiles[K])] = Foot[K].Value; Map.Heights[Idx(NewTiles[K])] = Level; }
			}
			++Applied;
			Log(FString::Printf(TEXT("moved '%s' (%s) to %d %d%s%s%s"), *Name, *Describe(*RefP), NewMin.X, NewMin.Y,
				Main.bProp ? *FString::Printf(TEXT(" %d %d"), NewMax.X, NewMax.Y) : TEXT(""),
				Turn != 0.f ? *FString::Printf(TEXT(", turned %g"), Turn) : TEXT(""),
				Inside.Num() ? *FString::Printf(TEXT(", with %d inside"), Inside.Num()) : TEXT("")));
		}
	}
	// Deleted lines go last, so the indexes above stay put.
	TArray<int32> DS = DeadSpawns.Array(), DP = DeadProps.Array();
	DS.Sort(TGreater<int32>()); DP.Sort(TGreater<int32>());
	for (int32 I : DS) { Map.Spawns.RemoveAt(I); }
	for (int32 I : DP) { Map.Props.RemoveAt(I); }

	if (OutSuggestions)
	{
		OutSuggestions->Reset();
		if (const TArray<TSharedPtr<FJsonValue>>* SA; Root->TryGetArrayField(TEXT("suggestions"), SA))
		{
			for (const TSharedPtr<FJsonValue>& SV : *SA)
			{
				const TSharedPtr<FJsonObject> O = SV->AsObject();
				if (!O.IsValid()) continue;
				FSuggestion S;
				S.Id = O->GetStringField(TEXT("id"));
				S.Label = O->GetStringField(TEXT("label"));
				S.Note = O->GetStringField(TEXT("note"));
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (O->TryGetArrayField(TEXT("center"), A) && A->Num() >= 2) { S.Center = FVector2D((*A)[0]->AsNumber(), (*A)[1]->AsNumber()); }
				if (O->TryGetArrayField(TEXT("size"), A) && A->Num() >= 2) { S.Size = FVector2D(FMath::Max(0.1, (*A)[0]->AsNumber()), FMath::Max(0.1, (*A)[1]->AsNumber())); }
				S.Turn = O->HasField(TEXT("turn")) ? (float)O->GetNumberField(TEXT("turn")) : 0.f;
				S.Color = ParseColor(O->GetStringField(TEXT("color")));
				OutSuggestions->Add(S);
				Log(FString::Printf(TEXT("suggestion '%s' at %.1f %.1f, %g x %g tiles"), *S.Label, S.Center.X, S.Center.Y, S.Size.X, S.Size.Y));
			}
		}
	}
	Log(FString::Printf(TEXT("%s: %d changes applied, %d skipped, %d suggestions"), *Region, Applied, Skipped, OutSuggestions ? OutSuggestions->Num() : 0));
	return true;
#endif
}

ACMLayoutBox::ACMLayoutBox()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(RootComponent);
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextBottom);
	Label->SetWorldSize(60.f);
	Label->SetCastShadow(false);
}

void ACMLayoutBox::Setup(const CMLayout::FSuggestion& S, const FVector& GroundCenter)
{
	Extent = FVector(S.Size.X * 50.f, S.Size.Y * 50.f, 150.f);
	Rot = FRotator(0.f, S.Turn, 0.f).Quaternion();
	SetActorLocation(GroundCenter + FVector(0, 0, 150.f));
	FLinearColor C = S.Color; C.A = 1.f;
	Fill = C.ToFColor(true); Fill.A = 70;
	Edge = C.ToFColor(true);
	Label->SetText(FText::FromString(S.Label.IsEmpty() ? S.Id : S.Label));
	Label->SetTextRenderColor(Edge);
	Label->SetRelativeLocation(FVector(0, 0, 170.f));
}

void ACMLayoutBox::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const bool bShow = CVarLayoutBoxes.GetValueOnGameThread() != 0;
	Label->SetVisibility(bShow);
	if (!bShow) return;
#if ENABLE_DRAW_DEBUG
	DrawDebugSolidBox(GetWorld(), GetActorLocation(), Extent, Rot, Fill, false, -1.f, 0);
	DrawDebugBox(GetWorld(), GetActorLocation(), Extent, Rot, Edge, false, -1.f, 0, 3.f);
#endif
	// The label turns to face the camera.
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector To = Cam->GetCameraLocation() - Label->GetComponentLocation();
		Label->SetWorldRotation(FRotator(FMath::Clamp(To.Rotation().Pitch, -60.f, 60.f), To.Rotation().Yaw, 0.f));
	}
}
