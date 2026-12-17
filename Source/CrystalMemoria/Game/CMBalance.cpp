#include "Game/CMBalance.h"
#include "Characters/CMEnemy.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

namespace
{
	TMap<FString, TMap<FString, float>> GRows;
	FDateTime GStamp = FDateTime::MinValue();
	bool GBalanceLoaded = false;

	// Splits one CSV line (quotes allowed around a cell; "" is a quote inside one).
	TArray<FString> SplitCsv(const FString& Line)
	{
		TArray<FString> Out; FString Cur; bool bQ = false;
		for (int32 i = 0; i < Line.Len(); ++i)
		{
			const TCHAR C = Line[i];
			if (bQ) { if (C == '"') { if (i + 1 < Line.Len() && Line[i + 1] == '"') { Cur += '"'; ++i; } else bQ = false; } else Cur += C; }
			else if (C == '"') bQ = true;
			else if (C == ',') { Out.Add(Cur.TrimStartAndEnd()); Cur.Reset(); }
			else Cur += C;
		}
		Out.Add(Cur.TrimStartAndEnd());
		return Out;
	}

	void Load()
	{
		GRows.Reset(); GBalanceLoaded = true;
		const FString P = FCMBalance::Path();
		GStamp = IFileManager::Get().GetTimeStamp(*P);
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *P)) { UE_LOG(LogTemp, Log, TEXT("Balance: no %s, using the numbers in code"), *P); return; }
		TArray<FString> Lines; Text.ParseIntoArrayLines(Lines);
		TArray<FString> Head;
		for (const FString& L : Lines)
		{
			if (L.TrimStart().StartsWith(TEXT("#")) || L.TrimStartAndEnd().IsEmpty()) continue;
			TArray<FString> Cells = SplitCsv(L);
			if (!Head.Num()) { Head = Cells; continue; }
			if (!Cells.Num() || Cells[0].IsEmpty()) continue;
			TMap<FString, float>& Row = GRows.FindOrAdd(Cells[0]);
			for (int32 c = 1; c < Cells.Num() && c < Head.Num(); ++c)
			{
				if (Cells[c].IsEmpty() || !Cells[c].IsNumeric()) continue;
				Row.Add(Head[c], FCString::Atof(*Cells[c]));
			}
		}
		UE_LOG(LogTemp, Log, TEXT("Balance: %d enemy rows from %s"), GRows.Num(), *P);
	}
}

FString FCMBalance::Path() { return FPaths::ProjectContentDir() / TEXT("Data") / TEXT("EnemyBalance.csv"); }

void FCMBalance::RefreshIfChanged()
{
	if (!GBalanceLoaded) { Load(); return; }
	const FDateTime T = IFileManager::Get().GetTimeStamp(*Path());
	if (T != GStamp) Load();
}

float FCMBalance::Get(const FString& Enemy, const TCHAR* Column, float Default)
{
	if (!GBalanceLoaded) Load();
	if (const TMap<FString, float>* Row = GRows.Find(Enemy)) { if (const float* V = Row->Find(Column)) return *V; }
	return Default;
}

FString FCMBalance::RowOf(const UObject* Enemy)
{
	FString N = Enemy ? Enemy->GetClass()->GetName() : FString();
	N.RemoveFromEnd(TEXT("_C"));
	N.RemoveFromStart(TEXT("CM"));
	return N;
}

void FCMBalance::ApplyEnemy(ACMEnemy* E)
{
	if (!E) return;
	RefreshIfChanged();
	const FString R = RowOf(E);
	E->MaxHealth = Get(R, TEXT("MaxHealth"), E->MaxHealth);
	E->ContactDamage = Get(R, TEXT("ContactDamage"), E->ContactDamage);
	E->ContactRadius = Get(R, TEXT("ContactRadius"), E->ContactRadius);
	E->MoveSpeed = Get(R, TEXT("MoveSpeed"), E->MoveSpeed);
	E->AggroRadius = Get(R, TEXT("AggroRadius"), E->AggroRadius);
	E->WanderRadius = Get(R, TEXT("WanderRadius"), E->WanderRadius);
	E->XPReward = FMath::RoundToInt(Get(R, TEXT("XPReward"), (float)E->XPReward));
	E->GoldMin = FMath::RoundToInt(Get(R, TEXT("GoldMin"), (float)E->GoldMin));
	E->GoldMax = FMath::Max(E->GoldMin, FMath::RoundToInt(Get(R, TEXT("GoldMax"), (float)E->GoldMax)));
	E->HeartChance = Get(R, TEXT("HeartChance"), E->HeartChance);
	E->PotionChance = Get(R, TEXT("PotionChance"), E->PotionChance);
}
